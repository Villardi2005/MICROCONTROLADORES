// Maquininha Segura - Arduino Uno / LCD 20x4 I2C / RFID RC522 / teclado 4x4
// Mantem o protocolo serial do ProjetoMicro.ino original com central.py:
// C = compra de demonstracao, V = violacao, R = renovacao autorizada pela central.
// O envio real de compra gera MSG criptografada. Nao envia JSON ao Flask diretamente.
// ATENCAO: RC522 precisa de alimentacao 3.3 V e conversao 5 V -> 3.3 V nos sinais.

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

const byte PINO_TAMPA = 2; // Chave normalmente fechada (NC) ligando D2 ao GND
const byte PINO_BUZZER = 8; // Apenas buzzer pequeno compativel com pino
const byte PINO_RFID_SS = 7;  // NSS do RC522 (via conversor de nivel)
const byte PINO_RFID_RST = 6; // RST do RC522 (via conversor de nivel)

// Teclado 4x4: linhas D3,D4,D5,D9; colunas A0,A1,A2,A3
const byte LINHAS = 4;
const byte COLUNAS = 4;
char mapaTeclas[LINHAS][COLUNAS] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};
byte pinosLinhas[LINHAS] = {3, 4, 5, 9};
byte pinosColunas[COLUNAS] = {A0, A1, A2, A3};
Keypad teclado = Keypad(makeKeymap(mapaTeclas), pinosLinhas, pinosColunas, LINHAS, COLUNAS);

LiquidCrystal_I2C lcd(0x27, 20, 4); // Troque para 0x3F se seu modulo usar outro endereco
MFRC522 rfid(PINO_RFID_SS, PINO_RFID_RST);

const unsigned int MAX_SESSOES = 3000;
const unsigned char RAIZ[16] = {
  0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF,
  0xFE, 0xDC, 0xBA, 0x98, 0x76, 0x54, 0x32, 0x10
}; // CHAVE DE DEMONSTRACAO: nunca usar em producao

unsigned char chave[16];
unsigned int sessao = 0;
unsigned int contador = 0;
volatile bool violado = false;
GCM<AES128> gcm;

// UID: ate 10 bytes de cartao = 20 digitos hexadecimais
char idCartao[21] = "";
char valor[6] = ""; // Ate 99999 centavos
char pin[5] = "";   // PIN de 4 digitos
byte tamanhoValor = 0;
byte tamanhoPin = 0;
byte etapa = 0; // 0: aproximar cartao, 1: valor, 2: PIN

void ao_abrir_tampa() {
  violado = true;
}

void avisoSonoro(unsigned int frequencia, unsigned int duracao) {
  tone(PINO_BUZZER, frequencia, duracao);
}

void telaInicial() {
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("MAQUININHA SEGURA");
  lcd.setCursor(0, 1);
  if (sessao == 0 || violado) {
    lcd.print("BLOQUEADA");
    lcd.setCursor(0, 2); lcd.print("Renove pela central");
  } else {
    lcd.print("Sessao: "); lcd.print(sessao);
    lcd.setCursor(0, 2); lcd.print("Aproxime seu cartao");
  }
}

void limparCompra() {
  etapa = 0;
  tamanhoValor = 0;
  tamanhoPin = 0;
  idCartao[0] = 0;
  valor[0] = 0;
  for (byte i = 0; i < sizeof(pin); i++) pin[i] = 0;
  telaInicial();
}

void montar_nonce(unsigned char n[12], unsigned int s, unsigned int c) {
  for (byte i = 0; i < 12; i++) n[i] = 0;
  n[0] = s / 256;
  n[1] = s % 256;
  n[10] = c / 256;
  n[11] = c % 256;
}

void apagar(bool avisar) {
  for (byte i = 0; i < 16; i++) chave[i] = 0;
  gcm.clear();
  sessao = 0;
  contador = 0;
  limparCompra();
  if (avisar) {
    Serial.println("VIOLACAO");
    avisoSonoro(1000, 650);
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
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

void proteger(const char *txt) {
  if (violado || sessao == 0) {
    Serial.println("BLOQUEADO");
    telaInicial();
    return;
  }

  int tam = strlen(txt);
  if (tam < 1 || tam > 32 || contador == 65535) {
    Serial.println("ERRO_MSG");
    return;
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
}

// Renovacao: a central Python autentica o operador e envia
// nova chave encapsulada com AES-GCM sob a raiz de demonstracao.
void rearmar() {
  if (digitalRead(PINO_TAMPA) == HIGH) {
    Serial.println("TAMPA_ABERTA");
    return;
  }

  unsigned int prox = 0;
  EEPROM.get(0, prox);
  if (prox == 65535) prox = 0;
  if (prox >= MAX_SESSOES) {
    Serial.println("SEM_SESSOES");
    return;
  }

  prox++;
  EEPROM.put(0, prox);
  Serial.print("PEDIDO ");
  Serial.println(prox);

  // O central.py envia 32 bytes hexadecimais: 16 cifrados + 16 tag.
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
    for (byte i = 0; i < 16; i++) nova[i] = 0;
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
  avisoSonoro(1800, 120);
}

void lerCartao() {
  if (etapa != 0 || sessao == 0 || violado) return;
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) return;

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
  lcd.setCursor(0, 0); lcd.print("Cartao identificado");
  lcd.setCursor(0, 1); lcd.print("Valor em centavos:");
  lcd.setCursor(0, 2); lcd.print("# confirma, * apaga");
  avisoSonoro(1800, 100);
}

void desenharEntrada() {
  lcd.setCursor(0, 3);
  lcd.print("                    ");
  lcd.setCursor(0, 3);
  if (etapa == 1) lcd.print(valor);
  if (etapa == 2) {
    for (byte i = 0; i < tamanhoPin; i++) lcd.print('*');
  }
}

void processarTecla(char tecla) {
  if (tecla == 'A') { // Cancelar em qualquer etapa
    limparCompra();
    return;
  }
  if (etapa == 0) return;

  if (tecla == '*') { // Apagar ultimo digito
    if (etapa == 1 && tamanhoValor > 0) valor[--tamanhoValor] = 0;
    if (etapa == 2 && tamanhoPin > 0) pin[--tamanhoPin] = 0;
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

  if (tecla != '#') return;
  if (etapa == 1) {
    if (tamanhoValor == 0 || atol(valor) == 0) return;
    etapa = 2;
    lcd.clear();
    lcd.setCursor(0, 0); lcd.print("Digite PIN (4 dig.)");
    lcd.setCursor(0, 1); lcd.print("# confirma, * apaga");
    desenharEntrada();
  } else if (etapa == 2) {
    if (tamanhoPin != 4) return;
    // Maximo de 32 caracteres inclusive UID de 10 bytes.
    char msg[33];
    int n = snprintf(msg, sizeof(msg), "P|%s|%s|%s", idCartao, valor, pin);
    if (n > 0 && n < (int)sizeof(msg)) {
      proteger(msg);
      lcd.clear();
      lcd.setCursor(0, 0); lcd.print("Enviado a central");
      lcd.setCursor(0, 1); lcd.print("Aguardando sistema");
      avisoSonoro(1300, 130);
      delay(900);
    }
    limparCompra();
  }
}

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(5000);
  pinMode(PINO_BUZZER, OUTPUT);
  pinMode(PINO_TAMPA, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PINO_TAMPA), ao_abrir_tampa, RISING);

  // No Uno, D10 deve ser OUTPUT para manter SPI em modo mestre.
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
    if (comando == 'C') {
      proteger("COMPRA"); // Mantem o teste existente de central.py
    } else if (comando == 'V') {
      violado = true;
      apagar(true);
    } else if (comando == 'R') {
      rearmar(); // A autorizacao ocorre no central.py antes de enviar R
    }
  }

  if (sessao != 0 && !violado) {
    lerCartao();
    char tecla = teclado.getKey();
    if (tecla) processarTecla(tecla);
  }
}