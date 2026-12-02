/*
  Control y monitoreo de un motor DC de 12 V con Arduino Uno, INA219 y OLED
  VARIANTE DE DIAGNOSTICO: BUSES I2C SEPARADOS - OLED OPCIONAL - INA219 CONTINUO
  --------------------------------------------------------------------------
  Se uso para aislar fallas durante la puesta en marcha:
  - OLED SSD1306 (0x3C)  -> I2C por hardware:  A4 = SDA, A5 = SCL  (opcional)
  - INA219 (0x40)        -> I2C por software:  A2 = SDA, A3 = SCL  (obligatorio)
  - Comprueba el estado de reposo de SDA/SCL, intenta destrabar el bus y
    verifica la comunicacion escribiendo y leyendo el registro de configuracion.
  - Potenciometro (A0) -> PWM en D9 (ENA del L298N). CSV por serie a 115200.
  - Ventana de 30 s: enviar 'v' por el monitor serie.
*/

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ----------------------------- Configuracion ------------------------------
const byte SENSOR = 0x40, OLED_ADDR = 0x3C;
const byte INA_SDA = A2, INA_SCL = A3;
const byte ENA = 9, IN1 = 7, IN2 = 8, POT = A0;
const float RSHUNT = 0.10f;
const unsigned long VENTANA_MS = 30000UL;
const uint16_t CONFIG_INA = 0x1E67;   // 16 V, +-320 mV, 16 muestras, continuo

Adafruit_SSD1306 oled(128, 64, &Wire, -1);

bool pantalla = false, armado = false, previo = false;
unsigned long tAnterior = 0, tPantalla = 0, tReintentoOled = 0;
float pAnterior = 0, energia = 0;

bool enVentana = false;
unsigned long tVentanaIni = 0;
float eVentanaIni = 0, sumaPwm = 0;
unsigned long nPwm = 0;
float ultimaVentanaWh = -1, ultimaVentanaPwm = 0;

// ------------------------------- Fallo ------------------------------------
void fallo(const __FlashStringHelper *motivo) {
  analogWrite(ENA, 0);
  Serial.print(F("FALLO: PWM desactivado - "));
  Serial.println(motivo);
  if (pantalla) {
    oled.clearDisplay(); oled.setTextSize(1); oled.setCursor(0, 0);
    oled.println(F("FALLO - PWM = 0"));
    oled.println();
    oled.println(motivo);
    oled.println();
    oled.println(F("Revise y reinicie"));
    oled.display();
  }
  while (true) { delay(100); }
}

// ------------------ I2C por software para el INA219 -----------------------
const byte T = 5;
void lineaBaja(byte p) { digitalWrite(p, LOW); pinMode(p, OUTPUT); }
void lineaAlta(byte p) { pinMode(p, INPUT_PULLUP); }

void i2cStart() {
  lineaAlta(INA_SDA); lineaAlta(INA_SCL); delayMicroseconds(T);
  lineaBaja(INA_SDA); delayMicroseconds(T);
  lineaBaja(INA_SCL);
}
void i2cStop() {
  lineaBaja(INA_SDA); delayMicroseconds(T);
  lineaAlta(INA_SCL); delayMicroseconds(T);
  lineaAlta(INA_SDA); delayMicroseconds(T);
}
bool i2cWrite(byte b) {
  for (byte k = 0; k < 8; k++) {
    if (b & 0x80) lineaAlta(INA_SDA); else lineaBaja(INA_SDA);
    b <<= 1;
    delayMicroseconds(T); lineaAlta(INA_SCL); delayMicroseconds(T); lineaBaja(INA_SCL);
  }
  lineaAlta(INA_SDA); delayMicroseconds(T);
  lineaAlta(INA_SCL); delayMicroseconds(T);
  bool ack = (digitalRead(INA_SDA) == LOW);
  lineaBaja(INA_SCL);
  return ack;
}
byte i2cRead(bool ack) {
  byte b = 0;
  lineaAlta(INA_SDA);
  for (byte k = 0; k < 8; k++) {
    delayMicroseconds(T); lineaAlta(INA_SCL); delayMicroseconds(T);
    b = (b << 1) | (digitalRead(INA_SDA) ? 1 : 0);
    lineaBaja(INA_SCL);
  }
  if (ack) lineaBaja(INA_SDA); else lineaAlta(INA_SDA);
  delayMicroseconds(T); lineaAlta(INA_SCL); delayMicroseconds(T); lineaBaja(INA_SCL);
  lineaAlta(INA_SDA);
  return b;
}

bool inaPresente() {
  i2cStart();
  bool ok = i2cWrite(SENSOR << 1);
  i2cStop();
  return ok;
}

uint16_t registro(byte reg) {
  i2cStart();
  if (!i2cWrite(SENSOR << 1) || !i2cWrite(reg)) { i2cStop(); fallo(F("INA219 no responde")); }
  i2cStart();
  if (!i2cWrite((SENSOR << 1) | 1)) { i2cStop(); fallo(F("INA219 no responde")); }
  uint16_t alto = i2cRead(true);
  uint16_t bajo = i2cRead(false);
  i2cStop();
  return (alto << 8) | bajo;
}

void diagnosticoLineas() {
  lineaAlta(INA_SDA); lineaAlta(INA_SCL);
  delay(50);
  Serial.print(F("# Lineas INA en reposo: SDA(A2)="));
  Serial.print(digitalRead(INA_SDA));
  Serial.print(F("  SCL(A3)="));
  Serial.println(digitalRead(INA_SCL));

  if (digitalRead(INA_SDA) == LOW) {          // intentar destrabar el bus
    for (byte k = 0; k < 9; k++) {
      lineaBaja(INA_SCL); delayMicroseconds(10);
      lineaAlta(INA_SCL); delayMicroseconds(10);
    }
    i2cStop();
    delay(5);
    Serial.print(F("# Tras destrabar: SDA(A2)="));
    Serial.println(digitalRead(INA_SDA));
  }
  if (digitalRead(INA_SDA) == LOW) fallo(F("SDA INA219 en bajo"));
  if (digitalRead(INA_SCL) == LOW) fallo(F("SCL INA219 en bajo"));
}

void configurarINA() {
  i2cStart();
  bool ok = i2cWrite(SENSOR << 1) && i2cWrite(0x00)
         && i2cWrite(CONFIG_INA >> 8) && i2cWrite(CONFIG_INA & 0xFF);
  i2cStop();
  if (!ok) fallo(F("INA219 no acepta config"));
  delay(5);
  uint16_t leido = registro(0);
  Serial.print(F("# Config INA219 escrita 0x")); Serial.print(CONFIG_INA, HEX);
  Serial.print(F(" / leida 0x"));                 Serial.println(leido, HEX);
  if (leido != CONFIG_INA) fallo(F("INA219 lectura incorrecta"));
  delay(40);
}

// ------------------------------ Pantalla (opcional) -----------------------
bool oledResponde() {
  Wire.beginTransmission(OLED_ADDR);
  return Wire.endTransmission() == 0;
}

void intentarOled() {
  if (oledResponde() && oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    pantalla = true;
    oled.clearDisplay(); oled.setTextColor(SSD1306_WHITE);
    oled.setTextSize(1); oled.setCursor(0, 0);
    oled.println(F("OLED OK"));
    oled.display();
    Serial.println(F("# OLED conectada (A4/A5)"));
  }
}

void dibujarPantalla(float pct, float v, float i, float p) {
  if (!oledResponde()) {
    pantalla = false;
    Serial.println(F("# AVISO: OLED perdida, sigo sin pantalla"));
    return;
  }
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  if (!armado)        oled.print(F("BAJAR MANDO A CERO"));
  else if (enVentana) {
    unsigned long resta = (VENTANA_MS - (millis() - tVentanaIni)) / 1000UL;
    oled.print(F("ENSAYO 30s  ")); oled.print(resta); oled.print(F(" s"));
  } else              oled.print(F("LECTURA OK"));

  oled.setCursor(0, 11); oled.setTextSize(2);
  oled.print(F("PWM ")); oled.print(pct, 0); oled.print('%');
  oled.setTextSize(1);
  oled.drawRect(0, 28, 128, 6, SSD1306_WHITE);
  oled.fillRect(1, 29, (int)(126.0f * pct / 100.0f), 4, SSD1306_WHITE);

  oled.setCursor(0, 37);  oled.print(F("V ")); oled.print(v, 2); oled.print(F(" V"));
  oled.setCursor(66, 37); oled.print(F("I ")); oled.print(i, 3); oled.print(F(" A"));
  oled.setCursor(0, 47);  oled.print(F("P ")); oled.print(p, 2); oled.print(F(" W"));
  oled.setCursor(66, 47); oled.print(F("E ")); oled.print(energia, 4); oled.print(F("Wh"));

  oled.setCursor(0, 57);
  if (ultimaVentanaWh >= 0) {
    oled.print(F("30s@")); oled.print(ultimaVentanaPwm, 0); oled.print(F("%: "));
    oled.print(ultimaVentanaWh * 1000.0f, 2); oled.print(F(" mWh"));
  } else oled.print(F("Envie 'v': ensayo 30s"));
  oled.display();
}

// --------------------------------- Setup ----------------------------------
void setup() {
  pinMode(ENA, OUTPUT); analogWrite(ENA, 0);
  pinMode(IN1, OUTPUT); pinMode(IN2, OUTPUT);
  digitalWrite(IN1, HIGH); digitalWrite(IN2, LOW);

  Serial.begin(115200);
  delay(200);
  Serial.println(F("# VERSION 4 - Revisando modulos..."));

  Wire.begin();
  Wire.setWireTimeout(25000, true);
  intentarOled();
  if (!pantalla) Serial.println(F("# AVISO: OLED no encontrada (A4/A5), sigo sin pantalla"));

  diagnosticoLineas();
  if (!inaPresente()) fallo(F("no se encuentra INA219 (A2/A3)"));
  configurarINA();
  Serial.println(F("# INA219 OK (A2/A3)"));
  if (pantalla) { oled.println(F("INA219 OK")); oled.display(); delay(800); }

  Serial.println(F("# Baja el potenciometro a cero para habilitar el motor"));
  Serial.println(F("t_ms,pwm_pct,V_bus,I_A,P_W,E_Wh"));
}

// ---------------------------------- Loop ----------------------------------
void loop() {
  int mando = analogRead(POT);
  if (mando <= 5 && !armado) { armado = true; Serial.println(F("# Motor habilitado")); }
  int pwm = (armado && mando > 5) ? map(mando, 6, 1023, 1, 255) : 0;
  analogWrite(ENA, pwm);

  uint16_t bus = registro(2);
  if (bus & 1) fallo(F("INA219 desbordamiento"));
  unsigned long ahora = millis();

  float v = (bus >> 3) * 0.004f;
  int16_t crudo = (int16_t)registro(1);
  float i = crudo * 0.000010f / RSHUNT;
  float potencia = v * i;

  if (previo) {
    energia += (pAnterior + potencia) * 0.5f * (ahora - tAnterior) / 3600000.0f;
  }
  previo = true; pAnterior = potencia; tAnterior = ahora;

  float porcentaje = 100.0f * pwm / 255.0f;

  while (Serial.available()) {
    char c = Serial.read();
    if ((c == 'v' || c == 'V') && !enVentana) {
      enVentana = true; tVentanaIni = ahora; eVentanaIni = energia;
      sumaPwm = 0; nPwm = 0;
      Serial.println(F("# INICIO VENTANA 30 s"));
    }
  }
  if (enVentana) {
    sumaPwm += porcentaje; nPwm++;
    if (ahora - tVentanaIni >= VENTANA_MS) {
      enVentana = false;
      float dt = (ahora - tVentanaIni) / 1000.0f;
      float dE = energia - eVentanaIni;
      ultimaVentanaWh = dE; ultimaVentanaPwm = sumaPwm / nPwm;
      Serial.print(F("# VENTANA dt_s=")); Serial.print(dt, 3);
      Serial.print(F(" pwm_medio=")); Serial.print(ultimaVentanaPwm, 1);
      Serial.print(F(" dE_Wh=")); Serial.print(dE, 6);
      Serial.print(F(" P_media_W=")); Serial.println(3600.0f * dE / dt, 3);
    }
  }

  Serial.print(ahora); Serial.print(',');
  Serial.print(porcentaje, 1); Serial.print(',');
  Serial.print(v, 3); Serial.print(',');
  Serial.print(i, 4); Serial.print(',');
  Serial.print(potencia, 4); Serial.print(',');
  Serial.println(energia, 7);

  if (!pantalla && ahora - tReintentoOled >= 3000) {
    tReintentoOled = ahora;
    intentarOled();
  }
  if (pantalla && ahora - tPantalla >= 250) {
    tPantalla = ahora;
    dibujarPantalla(porcentaje, v, i, potencia);
  }
  delay(20);
}
