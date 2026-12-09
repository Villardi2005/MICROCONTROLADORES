
import time
import serial
import requests

PORTA = "COM3"  # Altere conforme a porta do Arduino
VELOCIDADE = 9600

API = "http://127.0.0.1:5000/api/transacoes"
TERMINAL = "TERMINAL001"

arduino = serial.Serial(PORTA, VELOCIDADE, timeout=1)

# O Arduino Uno reinicia ao abrir a porta serial.
time.sleep(2)

print("Ponte Arduino/Python iniciada!")

while True:
    try:
        linha = arduino.readline().decode(
            "utf-8", errors="ignore"
        ).strip()

        if not linha.startswith("COMPRA|"):
            continue

        partes = linha.split("|")

        if len(partes) != 4:
            print("Mensagem invalida:", linha)
            arduino.write(b"RECUSADA\n")
            continue

        _, uid, pin, valor = partes

        print("Cartao:", uid)
        print("Valor em centavos:", valor)

        dados = {
            "id_terminal": TERMINAL,
            "id_cartao": uid,
            "pin": pin,
            "valor": int(valor)
        }

        try:
            resposta = requests.post(
                API,
                json=dados,
                timeout=8
            )

            resultado = resposta.json()

            print("Resposta da API:", resultado)

            if (
                resposta.ok
                and resultado.get("status") == "aprovada"
            ):
                arduino.write(b"APROVADA\n")
            else:
                arduino.write(b"RECUSADA\n")

        except (requests.RequestException, ValueError) as erro:
            print("Erro na comunicacao com Flask:", erro)
            arduino.write(b"RECUSADA\n")

    except (ValueError, serial.SerialException) as erro:
        print("Erro:", erro)
        break
