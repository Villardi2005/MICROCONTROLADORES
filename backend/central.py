import os
import time
import sqlite3
import serial
from serial.tools import list_ports
import requests
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

BAUD = 115200
DB = "estado.db"

API_URL = "http://127.0.0.1:5000"
ID_TERMINAL = "TERMINAL001"

RAIZ = bytes.fromhex("0123456789ABCDEFFEDCBA9876543210")
SENHA_OP = "1234"
SENHA_SUP = "SUPERVISOR99"
MAX_ERROS = 5


def encontrar_porta():
    portas = list_ports.comports()
    for p in portas:
        desc = p.description.upper()
        if "ARDUINO" in desc or "CH340" in desc or "USB-SERIAL" in desc or "USB SERIAL" in desc:
            return p.device

    if len(portas) == 1:
        return portas[0].device

    raise RuntimeError("Arduino nao encontrado. Verifique o cabo USB.")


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


def registrar_violacao(con):
    con.execute("UPDATE estado SET bloqueado = 1, chave = NULL WHERE id = 1")
    con.commit()
    print("[ALERTA] Violacao fisica detectada! Chave descartada.")

    try:
        requests.post(
            f"{API_URL}/api/alertas",
            json={"id_terminal": ID_TERMINAL, "tipo": "violacao_fisica"},
            timeout=3
        )
        requests.put(f"{API_URL}/api/terminais/{ID_TERMINAL}/bloquear", timeout=3)
    except Exception:
        print("[AVISO] Flask offline: violacao registrada apenas no banco local.")


def ler_pendentes(ser, con):
    while ser.in_waiting > 0:
        msg = ser.readline().decode(errors="ignore").strip()
        if msg == "VIOLACAO":
            registrar_violacao(con)


def autenticar(con):
    erros = con.execute("SELECT tentativas FROM estado WHERE id = 1").fetchone()[0]

    if erros >= MAX_ERROS:
        print("[ALERTA GRAVE] 5 erros atingidos! Digite a senha de supervisor.")
        senha = input("Senha supervisor: ").strip()
        if senha == SENHA_SUP:
            con.execute("UPDATE estado SET tentativas = 0 WHERE id = 1")
            con.commit()
            return True
        print("Senha de supervisor incorreta.")
        return False

    senha = input("Senha operador: ").strip()
    if senha == SENHA_OP:
        con.execute("UPDATE estado SET tentativas = 0 WHERE id = 1")
        con.commit()
        return True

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


def enviar_para_flask(uid, valor_centavos, pin):
    dados = {
        "id_terminal": ID_TERMINAL,
        "id_cartao": uid,
        "pin": pin,
        "valor": round(int(valor_centavos) / 100, 2)
    }

    try:
        r = requests.post(f"{API_URL}/api/transacoes", json=dados, timeout=5)
        res = r.json()
        print("Resposta Flask:", res)

        if r.ok and res.get("status") == "aprovada":
            return "APROVADA"
        return res.get("motivo_recusa", "RECUSADA")
    except Exception as erro:
        print("Erro ao comunicar com Flask:", erro)
        return "ERRO_SERVIDOR"


def verificar(linha, con, ser=None):
    partes = linha.split()
    if len(partes) != 4 or partes[0] != "MSG":
        print("Arduino:", linha)
        return None

    sessao = int(partes[1])
    contador = int(partes[2])
    pacote = bytes.fromhex(partes[3])

    dados = con.execute("SELECT ultimo, bloqueado, chave FROM estado WHERE id = 1").fetchone()
    ultimo = dados[0]
    bloqueado = dados[1]
    chave = dados[2]

    ordem = sessao * 65536 + contador
    if bloqueado == 1 or chave is None or ordem <= ultimo:
        print("[REJEITADO] Terminal bloqueado ou ataque de REPLAY detectado.")
        return None

    try:
        txt = AESGCM(chave).decrypt(montar_nonce(sessao, contador), pacote, None).decode()
    except Exception:
        print("[REJEITADO] Tag GCM invalida (mensagem adulterada!).")
        return None

    con.execute("UPDATE estado SET ultimo = ? WHERE id = 1", (ordem,))
    con.commit()
    print(f"[OK] Sessao {sessao}, Cont {contador}: {txt}")

    if txt.startswith("P|"):
        _, uid, valor_centavos, pin = txt.split("|")
        resultado = enviar_para_flask(uid, valor_centavos, pin)
        if ser is not None:
            ser.write((resultado + "\n").encode())

    return linha


def escutar_maquininha(ser, con, ultima_msg):
    print("\n--- MODO MAQUININHA ATIVO ---")
    print("Aproxime o cartao e digite valor/PIN no Arduino (Ctrl+C para voltar ao menu).")
    try:
        while True:
            linha = ser.readline().decode(errors="ignore").strip()
            if linha == "":
                continue
            if linha == "VIOLACAO":
                registrar_violacao(con)
            else:
                valida = verificar(linha, con, ser)
                if valida is not None:
                    ultima_msg = valida
    except KeyboardInterrupt:
        print("\nVoltando ao menu...")
    return ultima_msg


def simular_ataques(con, ultima_msg):
    if ultima_msg is None:
        print("Faca pelo menos uma compra valida antes de simular ataques.")
        return

    print("\n1) Testando ATAQUE DE REPLAY (reenviando a ultima mensagem valida):")
    verificar(ultima_msg, con)

    print("\n2) Testando ATAQUE DE ADULTERACAO (alterando 1 caractere do texto cifrado):")
    partes = ultima_msg.split()
    hex_original = partes[3]
    troca = "0" if hex_original[0] != "0" else "1"
    msg_adulterada = f"MSG {partes[1]} {int(partes[2]) + 1} {troca + hex_original[1:]}"
    verificar(msg_adulterada, con)


def main():
    con = abrir_banco()
    porta = encontrar_porta()
    print("Arduino encontrado em:", porta)
    ultima_msg = None

    with serial.Serial(porta, BAUD, timeout=2) as ser:
        time.sleep(2)
        print("[E] Escutar Maquininha | [R] Renovar | [V] Violacao | [A] Ataques | [S] Sair")

        while True:
            cmd = input("> ").strip().upper()
            ler_pendentes(ser, con)

            if cmd == "S":
                break
            elif cmd == "R":
                renovar(ser, con)
            elif cmd == "E":
                ultima_msg = escutar_maquininha(ser, con, ultima_msg)
            elif cmd == "A":
                simular_ataques(con, ultima_msg)
            elif cmd == "V":
                ser.reset_input_buffer()
                ser.write(b"V")
                resp = ser.readline().decode(errors="ignore").strip()
                if resp == "VIOLACAO":
                    registrar_violacao(con)


if __name__ == "__main__":
    main()