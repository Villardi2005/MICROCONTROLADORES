#include <Arduino.h>
#include <EEPROM.h>
#include <AES.h>
#include <GCM.h>
#include <Crypto.h>

const unsigned char RAIZ[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
const int BASE_EEPROM = 256;
const int PINO_TAMPA = -1;
unsigned char sessao = 0;
unsigned char chave[16];
unsigned int contador = 0;
GCM<AES128> cifra;

void iniciar() {
    if (EEPROM.read(BASE_EEPROM) != 255) return;
    for (int i = 1; i <= 255; ++i) {
        int endereco = BASE_EEPROM + i;
        if (EEPROM.read(endereco) != 255) continue;
        EEPROM.update(endereco, 0);
        if (EEPROM.read(endereco) != 0) return;
        sessao = i;
        break;
    }
    if (sessao == 0) return;
    unsigned char bloco[16] = {'M', 'I', 'C', 'R', 'O', '2', sessao};
    AES128 aes;
    aes.setKey(RAIZ, 16);
    aes.encryptBlock(chave, bloco);
    aes.clear();
}

void apagar() {
    clean(chave, sizeof(chave));
    cifra.clear();
    sessao = 0;
    EEPROM.update(BASE_EEPROM, 0);
    if (EEPROM.read(BASE_EEPROM) != 0) Serial.println("FALHA EEPROM");
}

void hex(const unsigned char dados[], int tamanho) {
    const char *digitos = "0123456789abcdef";
    for (int i = 0; i < tamanho; ++i) {
        Serial.write(digitos[dados[i] / 16]);
        Serial.write(digitos[dados[i] % 16]);
    }
}

void proteger(char pin[5], unsigned int centavos) {
    bool violacao = centavos == 0;
    unsigned int valor_alto = centavos / 256;
    if (sessao == 0 || valor_alto > 255 || (!violacao && contador == 65534)) {
        clean(pin, 4);
        if (violacao) apagar();
        Serial.println("BLOQUEADO");
        return;
    }
    ++contador;
    unsigned char nonce[12] = {sessao};
    nonce[10] = contador / 256;
    nonce[11] = contador % 256;
    unsigned char valor[2];
    valor[0] = valor_alto;
    valor[1] = centavos % 256;
    unsigned char cifrado[4];
    unsigned char tag[16];

    cifra.setKey(chave, 16);
    cifra.setIV(nonce, 12);
    cifra.addAuthData(valor, 2);
    cifra.encrypt(cifrado, (const unsigned char *)pin, 4);
    clean(pin, 4);
    cifra.computeTag(tag, 16);
    cifra.clear();

    if (violacao) apagar();
    hex(nonce, 12);
    hex(valor, 2);
    hex(cifrado, 4);
    hex(tag, 16);
    Serial.println();
}

void violar() {
    char aviso[5] = "0000";
    proteger(aviso, 0);
}

void setup() {
    Serial.begin(115200);
    if (PINO_TAMPA >= 0) {
        pinMode(PINO_TAMPA, INPUT_PULLUP);
        if (digitalRead(PINO_TAMPA) == HIGH) {
            apagar();
            return;
        }
    }
    iniciar();
}

void loop() {
    if (sessao != 0 && PINO_TAMPA >= 0 && digitalRead(PINO_TAMPA) == HIGH) violar();
    if (Serial.available() == 0) return;
    int comando = Serial.read();
    if (comando == 'P') {
        char pin[5] = "1234";
        proteger(pin, 15090);
    }
    if (comando == 'V') violar();
}
