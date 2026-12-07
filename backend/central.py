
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
    cifrador = Cipher(algorithms.AES(RAIZ), modes.ECB()).encryptor()
    return cifrador.update(bloco)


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

    nonce = pacote[:12]
    valor_bytes = pacote[12:14]
    protegido = pacote[14:]
    sessao = nonce[0]
    contador = nonce[10] * 256 + nonce[11]

    if sessao == 0 or contador == 0 or nonce[1:10] != bytes(9):
        raise ValueError("Nonce invalido")

    chave = AESGCM(chave_da_sessao(sessao))
    pin = chave.decrypt(nonce, protegido, valor_bytes)

    if not pin.isdigit():
        raise ValueError("PIN invalido")

    centavos = valor_bytes[0] * 256 + valor_bytes[1]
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

def recuperar_sessao(banco, nova_sessao):
    ultimo = banco.execute(
        "SELECT ultimo FROM estado WHERE id = 1"
    ).fetchone()[0]

    sessao_anterior = ultimo // 65536

    if nova_sessao <= sessao_anterior:
        return False

    banco.execute("""
        UPDATE estado
        SET bloqueado = 0
        WHERE id = 1
    """)
    banco.execute("""
        UPDATE estado
        SET ultimo = :ordem
        WHERE id = 1
    """, {
        "ordem": nova_sessao * 65536
    })
    banco.commit()

    return True

def demonstrar(id_terminal):
    banco = abrir_banco(":memory:")

    sessao = 1
    contador = 1
    inicio_nonce = bytes([sessao]) + bytes(9)
    nonce = inicio_nonce + contador.to_bytes(2, "big")
    chave = AESGCM(chave_da_sessao(sessao))
    valor_bytes = (15090).to_bytes(2, "big")
    pin = b"1234"
    protegido = chave.encrypt(nonce, pin, valor_bytes)
    pacote = nonce + valor_bytes + protegido

    valor_alterado = (10000).to_bytes(2, "big")
    pacote_alterado = nonce + valor_alterado + protegido
    rejeitar(banco, pacote_alterado, InvalidTag)
    print("Adulteracao rejeitada")

    print("Mensagem valida:", verificar(banco, pacote.hex()), "centavos")

    rejeitar(banco, pacote, ValueError)
    print("Reenvio rejeitado")

    contador += 1
    nonce = inicio_nonce + contador.to_bytes(2, "big")
    valor_bytes = bytes(2)
    protegido = chave.encrypt(nonce, b"0000", valor_bytes)
    aviso = nonce + valor_bytes + protegido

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
