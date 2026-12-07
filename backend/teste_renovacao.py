from central import abrir_banco, verificar, recuperar_sessao, chave_da_sessao
from cryptography.hazmat.primitives.ciphers.aead import AESGCM


def criar_mensagem(sessao, contador):
    nonce = bytes([sessao]) + bytes(9) + contador.to_bytes(2, "big")
    valor = (1000).to_bytes(2, "big")

    chave = AESGCM(chave_da_sessao(sessao))
    protegido = chave.encrypt(nonce, b"1234", valor)

    return (nonce + valor + protegido).hex()


banco = abrir_banco(":memory:")

# Primeira sessao
mensagem_antiga = criar_mensagem(1, 1)
print("Sessao 1:", verificar(banco, mensagem_antiga))

# Simular bloqueio
banco.execute("UPDATE estado SET bloqueado = 1 WHERE id = 1")
banco.commit()

# Recuperar para a segunda sessao
print("Recuperacao:", recuperar_sessao(banco, 2))

# Testar nova sessao
mensagem_nova = criar_mensagem(2, 1)
print("Sessao 2:", verificar(banco, mensagem_nova))

# Tentar reutilizar mensagem antiga
try:
    verificar(banco, mensagem_antiga)
    print("ERRO: mensagem antiga foi aceita")
except ValueError:
    print("Mensagem antiga rejeitada corretamente")
mensagem_atrasada = criar_mensagem(1, 2)

try:
    verificar(banco, mensagem_atrasada)
    print("ERRO: sessao antiga aceita")
except ValueError:
    print("Sessao antiga bloqueada corretamente")
banco.close()