import os
import time
import sqlite3
import serial
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

PORTA = "COM14"
BAUD = 115200
DB = "estado.db"

RAIZ = bytes.fromhex("0123456789ABCDEFFEDCBA9876543210")
SENHA_OP = "1234"
SENHA_SUP = "SUPERVISOR99"
MAX_ERROS = 5


def montar_nonce(sessao, contador):
    return sessao.to_bytes(2, "big") + bytes(8) + contador.to_bytes(2, "big")


def abrir_banco():
    con = sqlite3.connect(DB)
    con.execute("""
        CREATE TABLE IF NOT EXISTS estado (
            id INTEGER PRIMARY KEY,
            ultimo INT,
            bloqueado INT,
            tentativas INT,
            chave BLOB
        )
    """)
    con.execute("INSERT OR IGNORE INTO estado VALUES (1, 0, 1, 0, NULL)")
    con.commit()
    return con


def ler_pendentes(ser, con):
    while ser.in_waiting > 0:
        msg = ser.readline().decode(errors="ignore").strip()
        if msg == "VIOLACAO":
            con.execute("UPDATE estado SET bloqueado = 1, chave = NULL WHERE id = 1")
            con.commit()
            print("[ALERTA] Violacao fisica detectada! Chave descartada.")


def autenticar(con):
    erros = con.execute("SELECT tentativas FROM estado WHERE id = 1").fetchone()[0]

    if erros >= MAX_ERROS:
        print("[ALERTA GRAVE] 5 erros atingidos! Digite a senha de supervisor.")
        senha = input("Senha supervisor: ").strip()
        if senha == SENHA_SUP:
            con.execute("UPDATE estado SET tentativas = 0 WHERE id = 1")
            con.commit()
            return True
        else:
            print("Senha de supervisor incorreta.")
            return False

    senha = input("Senha operador: ").strip()
    if senha == SENHA_OP:
        con.execute("UPDATE estado SET tentativas = 0 WHERE id = 1")
        con.commit()
        return True
    else:
        erros = erros + 1
        con.execute("UPDATE estado SET tentativas = ? WHERE id = 1", (erros,))
        con.commit()
        print(f"Senha incorreta ({erros}/{MAX_ERROS}).")
        return False


def renovar(ser, con):
    if not autenticar(con):
        return

    ler_pendentes(ser, con)
    ser.reset_input_buffer()
    ser.write(b"R")

    resp = ser.readline().decode(errors="ignore").strip()
    if not resp.startswith("PEDIDO "):
        print("Recusado:", resp)
        return

    prox = int(resp.split()[1])
    nova = os.urandom(16)
    pacote = AESGCM(RAIZ).encrypt(montar_nonce(prox, 0), nova, None)
    ser.write((pacote.hex() + "\n").encode())

    conf = ser.readline().decode(errors="ignore").strip()
    if conf == "OK":
        con.execute("UPDATE estado SET bloqueado = 0, chave = ? WHERE id = 1", (nova,))
        con.commit()
        print(f"Sessao {prox} ativa.")
    else:
        print("Falha:", conf)


def verificar(linha, con):
    partes = linha.split()
    if len(partes) != 4 or partes[0] != "MSG":
        print("Arduino:", linha)
        return

    sessao = int(partes[1])
    contador = int(partes[2])
    pacote = bytes.fromhex(partes[3])

    dados = con.execute("SELECT ultimo, bloqueado, chave FROM estado WHERE id = 1").fetchone()
    ultimo = dados[0]
    bloqueado = dados[1]
    chave = dados[2]

    ordem = sessao * 65536 + contador
    if bloqueado == 1 or chave is None or ordem <= ultimo:
        print("Rejeitado (bloqueado ou replay).")
        return

    try:
        txt = AESGCM(chave).decrypt(montar_nonce(sessao, contador), pacote, None).decode()
    except Exception:
        print("Tag GCM invalida.")
        return

    con.execute("UPDATE estado SET ultimo = ? WHERE id = 1", (ordem,))
    con.commit()
    print(f"[OK] Sessao {sessao}, Cont {contador}: {txt}")


con = abrir_banco()
with serial.Serial(PORTA, BAUD, timeout=3) as ser:
    time.sleep(2)
    print("[C] Compra | [V] Violacao | [R] Renovar | [S] Sair")

    while True:
        cmd = input("> ").strip().upper()
        ler_pendentes(ser, con)

        if cmd == "S":
            break
        elif cmd == "R":
            renovar(ser, con)
        elif cmd == "C" or cmd == "V":
            ser.reset_input_buffer()
            ser.write(cmd.encode())
            resp = ser.readline().decode(errors="ignore").strip()
            if resp == "VIOLACAO":
                con.execute("UPDATE estado SET bloqueado = 1, chave = NULL WHERE id = 1")
                con.commit()
                print("[ALERTA] Violacao! Chave descartada.")
            elif resp != "":
                verificar(resp, con) 