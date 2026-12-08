#include <Arduino.h>
#include <EEPROM.h>
#include <Crypto.h>
#include <AES.h>
#include <GCM.h>

const int PINO_TAMPA = 2;
const unsigned int MAX_SESSOES = 3000;
const unsigned char RAIZ[16] = {
    0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
    0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10
};

unsigned char chave[16];
unsigned int sessao = 0;
unsigned int contador = 0;
volatile bool violado = false;
GCM<AES128> gcm;

void ao_abrir_tampa() {
    violado = true;
}

void montar_nonce(unsigned char n[12], unsigned int s, unsigned int c) {
    for (int i = 0; i < 12; i++) {
        n[i] = 0;
    }
    n[0] = s / 256;
    n[1] = s % 256;
    n[10] = c / 256;
    n[11] = c % 256;
}

void apagar(bool avisar) {
    for (int i = 0; i < 16; i++) {
        chave[i] = 0;
    }
    sessao = 0;
    contador = 0;
    if (avisar) {
        Serial.println("VIOLACAO");
    }
}

void enviar_hex(const unsigned char dados[], int tam) {
    const char *digitos = "0123456789ABCDEF";
    for (int i = 0; i < tam; i++) {
        Serial.write(digitos[dados[i] / 16]);
        Serial.write(digitos[dados[i] % 16]);
    }
}

unsigned char letra_para_valor(char c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return 0;
}

void proteger(const char *txt) {
    if (violado || sessao == 0) {
        Serial.println("BLOQUEADO");
        return;
    }

    contador = contador + 1;
    int tam = strlen(txt);
    unsigned char nonce[12];
    unsigned char cif[32];
    unsigned char tag[16];

    montar_nonce(nonce, sessao, contador);
    gcm.clear();
    gcm.setKey(chave, 16);
    gcm.setIV(nonce, 12);
    gcm.encrypt(cif, (const unsigned char *)txt, tam);
    gcm.computeTag(tag, 16);

    Serial.print("MSG ");
    Serial.print(sessao);
    Serial.print(' ');
    Serial.print(contador);
    Serial.print(' ');
    enviar_hex(cif, tam);
    enviar_hex(tag, 16);
    Serial.println();
}

void rearmar() {
    if (digitalRead(PINO_TAMPA) == HIGH) {
        Serial.println("TAMPA_ABERTA");
        return;
    }

    unsigned int prox = 0;
    EEPROM.get(0, prox);
    if (prox == 65535) {
        prox = 0;
    }
    if (prox >= MAX_SESSOES) {
        Serial.println("SEM_SESSOES");
        return;
    }

    prox = prox + 1;
    EEPROM.put(0, prox);
    Serial.print("PEDIDO ");
    Serial.println(prox);

    String hex = Serial.readStringUntil('\n');
    hex.trim();
    if (hex.length() != 64) {
        Serial.println("ERRO");
        return;
    }

    unsigned char pac[32];
    for (int i = 0; i < 32; i++) {
        unsigned char alto = letra_para_valor(hex[i * 2]);
        unsigned char baixo = letra_para_valor(hex[i * 2 + 1]);
        pac[i] = alto * 16 + baixo;
    }

    unsigned char nonce[12];
    unsigned char nova[16];
    montar_nonce(nonce, prox, 0);

    gcm.clear();
    gcm.setKey(RAIZ, 16);
    gcm.setIV(nonce, 12);
    gcm.decrypt(nova, pac, 16);

    if (!gcm.checkTag(pac + 16, 16)) {
        Serial.println("ERRO_AUTH");
        return;
    }

    for (int i = 0; i < 16; i++) {
        chave[i] = nova[i];
    }
    sessao = prox;
    contador = 0;
    violado = false;
    Serial.println("OK");
}

void setup() {
    Serial.begin(115200);
    Serial.setTimeout(5000);
    pinMode(PINO_TAMPA, INPUT_PULLUP);
    attachInterrupt(digitalPinToInterrupt(PINO_TAMPA), ao_abrir_tampa, RISING);
    delay(50);
    violado = false;
    apagar(false);
}

void loop() {
    if (violado && sessao != 0) {
        apagar(true);
    }

    if (Serial.available() == 0) {
        return;
    }

    char c = Serial.read();
    if (c == 'C') {
        proteger("COMPRA");
    } else if (c == 'V') {
        violado = true;
        apagar(true);
    } else if (c == 'R') {
        rearmar();
    }
}