
import sqlite3
import sys

from cryptography.exceptions import InvalidTag
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from banco import conectar as conectar_banco
from datetime import datetime, timezone

RAIZ = bytes(range(16))


def chave_da_sessao(sessao):
    bloco = b"MICRO2" + bytes([sessao]) + bytes(9)
    return Cipher(algorithms.AES(RAIZ), modes.ECB()).encryptor().update(bloco)


def abrir_banco(caminho):
    banco = sqlite3.connect(caminho)
    with banco:
        banco.execute("CREATE TABLE IF NOT EXISTS estado (id INTEGER PRIMARY KEY, ultimo INTEGER, bloqueado INTEGER)")
        banco.execute("INSERT OR IGNORE INTO estado VALUES (1, 0, 0)")
    return banco


def verificar(banco, linha):
    pacote = bytes.fromhex(linha)

    if len(pacote) != 34:
        raise ValueError("Tamanho da mensagem invalido")

    nonce, valor = pacote[:12], pacote[12:14]
    sessao = nonce[0]
    contador = int.from_bytes(nonce[10:], "big")

    if sessao == 0 or contador == 0 or any(nonce[1:10]):
        raise ValueError("Nonce invalido")

    pin = AESGCM(chave_da_sessao(sessao)).decrypt(nonce, pacote[14:], valor)

    if not pin.isdigit():
        raise ValueError("PIN invalido")

    centavos = int.from_bytes(valor, "big")
    ordem = sessao * 65536 + contador

    with banco:
        mudou = banco.execute("""
            UPDATE estado
            SET ultimo = :ordem, bloqueado = :bloqueado
            WHERE id = 1 AND bloqueado = 0 AND ultimo < :ordem
        """, {
            "ordem": ordem,
            "bloqueado": centavos == 0
        }).rowcount

        if mudou != 1:
            raise ValueError("Mensagem repetida, atrasada ou terminal bloqueado")

    return centavos


def rejeitar(banco, pacote, erro):
    try:
        verificar(banco, pacote.hex())
    except erro:
        return

    raise AssertionError("O teste aceitou uma mensagem indevida")


def registrar_violacao(id_terminal):
    conexao = conectar_banco()

    terminal = conexao.execute("""
        SELECT id_terminal FROM terminais
        WHERE id_terminal = :terminal
    """, {"terminal": id_terminal}).fetchone()

    if terminal is None:
        conexao.close()
        print("Terminal nao encontrado")
        return

    conexao.execute("""
        INSERT INTO alertas (id_terminal, tipo, data_hora)
        VALUES (:terminal, :tipo, :data)
    """, {
        "terminal": id_terminal,
        "tipo": "violacao_fisica",
        "data": datetime.now(timezone.utc).isoformat()
    })

    conexao.execute("""
        UPDATE terminais
        SET ativo = 0
        WHERE id_terminal = :terminal
    """, {"terminal": id_terminal})

    conexao.commit()
    conexao.close()

    print("Violacao registrada e terminal bloqueado")


def demonstrar(id_terminal):
    banco = abrir_banco(":memory:")

    chave = AESGCM(chave_da_sessao(1))
    nonce = bytes([1] + [0] * 10 + [1])
    valor = (15090).to_bytes(2, "big")

    pacote = nonce + valor + chave.encrypt(nonce, b"1234", valor)

    rejeitar(banco, nonce + bytes([valor[0] ^ 1]) + pacote[13:], InvalidTag)
    print("Adulteracao rejeitada")

    print("Mensagem valida:", verificar(banco, pacote.hex()), "centavos")

    rejeitar(banco, pacote, ValueError)
    print("Reenvio rejeitado")

    nonce = nonce[:-1] + b"\x02"
    valor = bytes(2)
    aviso = nonce + valor + chave.encrypt(nonce, b"0000", valor)

    resultado = verificar(banco, aviso.hex())

    if resultado == 0:
        registrar_violacao(id_terminal)

    banco.close()


def conectar(porta, id_terminal):
    from serial import Serial
    from time import sleep

    banco = abrir_banco("estado.db")

    try:
        with Serial(porta, 115200, timeout=2) as arduino:
            sleep(2)

            while True:
                comando = input("P compra de teste | V violacao | Enter ouvir | S sair: ").upper()

                if comando == "S":
                    return

                if comando in ("P", "V"):
                    arduino.write(comando.encode("ascii"))

                linha = arduino.readline(80).decode("ascii", errors="replace").strip()

                if linha in ("", "BLOQUEADO", "FALHA EEPROM"):
                    print(linha or "Sem mensagem")
                    continue

                try:
                    valor = verificar(banco, linha)

                    if valor == 0:
                        registrar_violacao(id_terminal)
                    else:
                        print(f"Mensagem aceita: {valor} centavos")

                except (InvalidTag, ValueError):
                    print("Mensagem rejeitada")

    finally:
        banco.close()


if __name__ == "__main__":
    if len(sys.argv) == 2:
        demonstrar(sys.argv[1])

    elif len(sys.argv) == 3:
        conectar(sys.argv[1], sys.argv[2])

    else:
        print("Uso: python central.py TERMINAL001")
        print("Ou: python central.py PORTA TERMINAL001")
