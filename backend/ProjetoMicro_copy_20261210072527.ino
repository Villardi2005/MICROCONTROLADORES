// Maquininha Segura - Arduino Uno / LCD 20x4 I2C / RFID RC522 / Teclado 4x4
// Protocolo serial com central.py:
// R = renovacao autorizada pela central, V = violacao.
// Compra real (RFID + Teclado) envia MSG cifrada (AES-128-GCM) e exibe a resposta no LCD.

#include <Arduino.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Keypad.h>
#include <EEPROM.h>
#include <Crypto.h>
#include <AES.h>
#include <GCM.h>

const byte PINO_TAMPA = 2;    // Microswitch ligando D2 ao GND quando fechado
const byte PINO_RFID_SS = 7;  // NSS do RC522 (via conversor 5V -> 3.3V)
const byte PINO_RFID_RST = 6; // RST do RC522 (via conversor 5V -> 3.3V)

// Teclado 4x4: linhas D3, D4, D5, D9; colunas A0, A1, A2, A3
const byte LINHAS = 4;
const byte COLUNAS = 4;
char mapaTeclas[LINHAS][COLUNAS] = {
  {'D', 'C', 'B', 'A'},
  {'#', '9', '6', '3'},
  {'0', '8', '5', '2'},
  {'*', '7', '4', '1'}
};
byte pinosLinhas[LINHAS] = {3, 4, 5, 9};
byte pinosColunas[COLUNAS] = {A0, A1, A2, A3};
Keypad teclado = Keypad(makeKeymap(mapaTeclas), pinosLinhas, pinosColunas, LINHAS, COLUNAS);

LiquidCrystal_I2C lcd(0x27, 20, 4); // Troque para 0x3F se o seu LCD usar outro endereco
MFRC522 rfid(PINO_RFID_SS, PINO_RFID_RST);

const unsigned int MAX_SESSOES = 3000;
const unsigned char RAIZ[16] = {
  0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
  0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10
}; // Chave raiz de demonstracao

unsigned char chave[16];
unsigned int sessao = 0;
unsigned int contador = 0;
volatile bool violado = false;
GCM<AES128> gcm;

// Dados da transacao atual (apenas na RAM)
char idCartao[21] = ""; // UID de ate 10 bytes = 20 caracteres hex
char valor[6] = "";     // Valor em centavos (ate 99999)
char pin[5] = "";       // PIN de 4 digitos
byte tamanhoValor = 0;
byte tamanhoPin = 0;
byte etapa = 0;         // 0: aproximar cartao, 1: digitar valor, 2: digitar PIN

// Interrupcao disparada ao abrir a tampa (borda de subida no D2)
void ao_abrir_tampa() {
  violado = true;
}

void telaInicial() {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("MAQUININHA SEGURA");
  lcd.setCursor(0, 1);

  if (sessao == 0 || violado) {
    lcd.print("BLOQUEADA");
    lcd.setCursor(0, 2);
    lcd.print("Renove pela central");
  } else {
    lcd.print("Sessao: ");
    lcd.print(sessao);
    lcd.setCursor(0, 2);
    lcd.print("Aproxime seu cartao");
  }
}

void limparCompra() {
  etapa = 0;
  tamanhoValor = 0;
  tamanhoPin = 0;
  idCartao[0] = 0;
  valor[0] = 0;
  for (byte i = 0; i < sizeof(pin); i++) {
    pin[i] = 0;
  }
  telaInicial();
}

// Monta nonce de 12 bytes: 2 bytes da sessao + 8 zeros + 2 bytes do contador
void montar_nonce(unsigned char n[12], unsigned int s, unsigned int c) {
  for (byte i = 0; i < 12; i++) {
    n[i] = 0;
  }
  n[0] = s / 256;
  n[1] = s % 256;
  n[10] = c / 256;
  n[11] = c % 256;
}

// Zera a chave de sessao na RAM e bloqueia a maquininha
void apagar(bool avisar) {
  for (byte i = 0; i < 16; i++) {
    chave[i] = 0;
  }
  gcm.clear();
  sessao = 0;
  contador = 0;
  limparCompra();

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

int letra_para_valor(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  return -1;
}

// Cifra o texto com AES-128-GCM e envia na serial; retorna true se enviou
bool proteger(const char *txt) {
  if (violado || sessao == 0) {
    Serial.println("BLOQUEADO");
    telaInicial();
    return false;
  }

  int tam = strlen(txt);
  if (tam < 1 || tam > 32 || contador == 65535) {
    Serial.println("ERRO_MSG");
    return false;
  }

  contador++;
  unsigned char nonce[12];
  unsigned char cif[32];
  unsigned char tag[16];
  montar_nonce(nonce, sessao, contador);

  gcm.clear();
  gcm.setKey(chave, 16);
  gcm.setIV(nonce, 12);
  gcm.encrypt(cif, (const unsigned char *)txt, tam);
  gcm.computeTag(tag, 16);
  gcm.clear();

  Serial.print("MSG ");
  Serial.print(sessao);
  Serial.print(' ');
  Serial.print(contador);
  Serial.print(' ');
  enviar_hex(cif, tam);
  enviar_hex(tag, 16);
  Serial.println();

  return true;
}

// Renovacao de sessao: recebe nova chave cifrada com a RAIZ via central.py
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

  prox++;
  EEPROM.put(0, prox);
  Serial.print("PEDIDO ");
  Serial.println(prox);

  // Recebe 64 caracteres hex: 16 bytes da chave cifrada + 16 bytes da tag GCM
  char hex[65];
  size_t lidos = Serial.readBytesUntil('\n', hex, 64);
  hex[lidos] = 0;
  if (lidos != 64) {
    Serial.println("ERRO");
    return;
  }

  unsigned char pac[32];
  for (byte i = 0; i < 32; i++) {
    int alto = letra_para_valor(hex[i * 2]);
    int baixo = letra_para_valor(hex[i * 2 + 1]);
    if (alto < 0 || baixo < 0) {
      Serial.println("ERRO_HEX");
      return;
    }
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
    for (byte i = 0; i < 16; i++) {
      nova[i] = 0;
    }
    gcm.clear();
    Serial.println("ERRO_AUTH");
    return;
  }
  gcm.clear();

  for (byte i = 0; i < 16; i++) {
    chave[i] = nova[i];
    nova[i] = 0;
  }

  sessao = prox;
  contador = 0;
  violado = false;
  limparCompra();
  Serial.println("OK");
}

void lerCartao() {
  if (etapa != 0 || sessao == 0 || violado) {
    return;
  }
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) {
    return;
  }

  const char *digitos = "0123456789ABCDEF";
  byte pos = 0;
  for (byte i = 0; i < rfid.uid.size && i < 10; i++) {
    byte n = rfid.uid.uidByte[i];
    idCartao[pos++] = digitos[n >> 4];
    idCartao[pos++] = digitos[n & 15];
  }
  idCartao[pos] = 0;

  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();

  etapa = 1;
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Cartao identificado");
  lcd.setCursor(0, 1);
  lcd.print("Valor em centavos:");
  lcd.setCursor(0, 2);
  lcd.print("# confirma, * apaga");
}

void desenharEntrada() {
  lcd.setCursor(0, 3);
  lcd.print("                    ");
  lcd.setCursor(0, 3);

  if (etapa == 1) {
    lcd.print(valor);
  }
  if (etapa == 2) {
    for (byte i = 0; i < tamanhoPin; i++) {
      lcd.print('*');
    }
  }
}

void processarTecla(char tecla) {
  if (tecla == 'A') { // Cancelar em qualquer etapa
    limparCompra();
    return;
  }
  if (etapa == 0) {
    return;
  }

  if (tecla == '*') { // Apagar ultimo digito
    if (etapa == 1 && tamanhoValor > 0) {
      valor[--tamanhoValor] = 0;
    }
    if (etapa == 2 && tamanhoPin > 0) {
      pin[--tamanhoPin] = 0;
    }
    desenharEntrada();
    return;
  }

  if (tecla >= '0' && tecla <= '9') {
    if (etapa == 1 && tamanhoValor < 5) {
      valor[tamanhoValor++] = tecla;
      valor[tamanhoValor] = 0;
    } else if (etapa == 2 && tamanhoPin < 4) {
      pin[tamanhoPin++] = tecla;
      pin[tamanhoPin] = 0;
    }
    desenharEntrada();
    return;
  }

  if (tecla != '#') {
    return;
  }

  if (etapa == 1) {
    if (tamanhoValor == 0 || atol(valor) == 0) {
      return;
    }
    etapa = 2;
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Digite PIN (4 dig.)");
    lcd.setCursor(0, 1);
    lcd.print("# confirma, * apaga");
    desenharEntrada();
  } else if (etapa == 2) {
    if (tamanhoPin != 4) {
      return;
    }

    char msg[33];
    int n = snprintf(msg, sizeof(msg), "P|%s|%s|%s", idCartao, valor, pin);

    if (n > 0 && n < (int)sizeof(msg)) {
      bool enviou = proteger(msg);

      // Limpa o buffer com o PIN da RAM imediatamente apos cifrar
      for (byte i = 0; i < sizeof(msg); i++) {
        msg[i] = 0;
      }

      if (enviou) {
        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print("Enviado a central");
        lcd.setCursor(0, 1);
        lcd.print("Aguardando...");

        String resp = Serial.readStringUntil('\n');
        resp.trim();

        lcd.clear();
        lcd.setCursor(0, 0);
        if (resp == "APROVADA") {
          lcd.print("COMPRA APROVADA!");
        } else {
          lcd.print("COMPRA RECUSADA");
          lcd.setCursor(0, 1);
          if (resp.length() > 0) {
            lcd.print(resp.substring(0, 20));
          } else {
            lcd.print("Sem resposta");
          }
        }
        delay(2000);
      }
    }

    limparCompra();
  }
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(5000);

  pinMode(PINO_TAMPA, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PINO_TAMPA), ao_abrir_tampa, RISING);

  // No Arduino Uno, D10 precisa ser OUTPUT para manter o SPI em modo mestre
  pinMode(10, OUTPUT);
  digitalWrite(10, HIGH);
  SPI.begin();
  rfid.PCD_Init();

  lcd.init();
  lcd.backlight();

  violado = false;
  apagar(false);
}

void loop() {
  if (violado && sessao != 0) {
    apagar(true);
  }

  if (Serial.available() > 0) {
    char comando = Serial.read();
    if (comando == 'V') {
      violado = true;
      apagar(true);
    } else if (comando == 'R') {
      rearmar();
    }
  }

  if (sessao != 0 && !violado) {
    lerCartao();
    char tecla = teclado.getKey();
    if (tecla) {
      processarTecla(tecla);
    }
  }
}