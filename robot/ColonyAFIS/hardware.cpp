#include "hardware.h"
#include "config.h"
#include "src/makeblock/MeMegaPi.h"
#include <Wire.h>

// ---------------------------------------------------------------------------
// Codificadores: una rutina de interrupción por motor (como el firmware oficial)
// ---------------------------------------------------------------------------
static MeEncoderOnBoard encIzq, encDer, encPinza, encBrazo;

static void isrIzq()   { if (digitalRead(encIzq.getPortB()) == 0) encIzq.pulsePosMinus(); else encIzq.pulsePosPlus(); }
static void isrDer()   { if (digitalRead(encDer.getPortB()) == 0) encDer.pulsePosMinus(); else encDer.pulsePosPlus(); }
static void isrPinza() { if (digitalRead(encPinza.getPortB()) == 0) encPinza.pulsePosMinus(); else encPinza.pulsePosPlus(); }
static void isrBrazo() { if (digitalRead(encBrazo.getPortB()) == 0) encBrazo.pulsePosMinus(); else encBrazo.pulsePosPlus(); }

static long leerPulsos(MeEncoderOnBoard& e) {
  noInterrupts();
  long p = e.getPulsePos();
  interrupts();
  return p;
}

static bool encPreparados = false;

static void prepararEncoder(MeEncoderOnBoard& e, uint8_t slot, void (*isr)()) {
  e.reset(slot);
  attachInterrupt(e.getIntNum(), isr, RISING);
  e.setPulse(8);
  e.setRatio(46.67);
  e.setMotionMode(DIRECT_MODE);
  e.setMotorPwm(0);
}

// ---------------------------------------------------------------------------
#if USAR_GIROSCOPIO
static MeGyro giro(0, DIRECCION_GIROSCOPIO);
#endif
static bool giroOk = false;
static float giroPrevio = 0, giroAcum = 0;
static uint32_t tGiro = 0;

#if USAR_ULTRASONIDO
static MeUltrasonicSensor us(PUERTO_ULTRASONIDO);
#endif
static float distUS = 999;
static uint32_t tUS = 0;

#if USAR_SIGUELINEAS
static MeLineFollower lineas(PUERTO_SIGUELINEAS);
#endif
static uint8_t estadoLinea = 0;

// ---------------------------------------------------------------------------
// Sensor de color
// ---------------------------------------------------------------------------
#if TIPO_SENSOR_COLOR == 1
static MeColorSensor sensorColor(PUERTO_COLOR);
#endif
static bool colorOk = false;
static uint32_t tColor = 0;

#if TIPO_SENSOR_COLOR == 2
// TCS34725 por I2C directo (sin librería adicional)
static const uint8_t TCS_DIR = 0x29;
static void tcsEscribir(uint8_t reg, uint8_t v) {
  Wire.beginTransmission(TCS_DIR); Wire.write(0x80 | reg); Wire.write(v); Wire.endTransmission();
}
static bool tcsLeer(uint8_t reg, uint8_t* buf, uint8_t n) {
  Wire.beginTransmission(TCS_DIR); Wire.write(0xA0 | reg);
  if (Wire.endTransmission() != 0) return false;
  if (Wire.requestFrom(TCS_DIR, n) != n) return false;
  for (uint8_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}
#endif

// ---------------------------------------------------------------------------
bool hwRanurasValidas() {
  const int8_t s[4] = {SLOT_MOTOR_IZQ, SLOT_MOTOR_DER, SLOT_PINZA, SLOT_BRAZO};
  for (uint8_t i = 0; i < 4; i++) {
    if (s[i] < 1 || s[i] > 4) return false;
    for (uint8_t j = 0; j < i; j++) if (s[i] == s[j]) return false;
  }
  return true;
}

// (Re)asigna cada motor a su ranura (1B..4B). Se puede llamar en caliente.
bool hwConfigurarRanuras() {
  if (!hwRanurasValidas()) return false;
  if (encPreparados) {
    hwParar(); hwPinzaPwm(0); hwBrazoPwm(0);
    detachInterrupt(encIzq.getIntNum());
    detachInterrupt(encDer.getIntNum());
    detachInterrupt(encPinza.getIntNum());
    detachInterrupt(encBrazo.getIntNum());
  }
  prepararEncoder(encIzq, SLOT_MOTOR_IZQ, isrIzq);
  prepararEncoder(encDer, SLOT_MOTOR_DER, isrDer);
  prepararEncoder(encPinza, SLOT_PINZA, isrPinza);
  prepararEncoder(encBrazo, SLOT_BRAZO, isrBrazo);
  encPreparados = true;
  return true;
}

void hwIniciar() {
  if (!hwConfigurarRanuras()) {   // parámetros incoherentes: valores por defecto
    CFG.slotIzq = DEF_SLOT_MOTOR_IZQ; CFG.slotDer = DEF_SLOT_MOTOR_DER;
    CFG.slotPinza = DEF_SLOT_PINZA; CFG.slotBrazo = DEF_SLOT_BRAZO;
    hwConfigurarRanuras();
  }

  // PWM a ~970 Hz como el firmware MegaPi de Makeblock
  TCCR1A = _BV(WGM10);
  TCCR1B = _BV(CS11) | _BV(CS10) | _BV(WGM12);
  TCCR2A = _BV(WGM21) | _BV(WGM20);
  TCCR2B = _BV(CS22);
  TCCR3A = _BV(WGM30);
  TCCR3B = _BV(CS31) | _BV(CS30) | _BV(WGM32);
  TCCR4A = _BV(WGM40);
  TCCR4B = _BV(CS41) | _BV(CS40) | _BV(WGM42);

  Wire.begin();
#if USAR_GIROSCOPIO
  hwGiroCalibrar();
#endif

#if TIPO_SENSOR_COLOR == 1
  sensorColor.SensorInit();   // BH1745: una medida nueva cada 160 ms
  colorOk = true;
#elif TIPO_SENSOR_COLOR == 2
  uint8_t id = 0;
  colorOk = tcsLeer(0x12, &id, 1) && (id == 0x44 || id == 0x4D || id == 0x10);
  tcsEscribir(0x01, 0xF6);  // ATIME 24 ms
  tcsEscribir(0x0F, 0x01);  // ganancia x4
  tcsEscribir(0x00, 0x01);  // PON
  delay(3);
  tcsEscribir(0x00, 0x03);  // PON | AEN
#endif
}

void hwGiroCalibrar() {
#if USAR_GIROSCOPIO
  if (!TIENE_GIROSCOPIO) { giroOk = false; return; }
  hwParar();
  giro.begin();   // incluye la calibración del cero
  giro.update();
  giroOk = (giro.getAccZ() != 0 || giro.getAccX() != 0 || giro.getAccY() != 0);
  giroPrevio = giro.getAngleZ();
  giroAcum = 0;
  tGiro = millis();
#endif
}

bool hwGiroPresente() { return giroOk; }
float hwRumboGiro() { return giroAcum; }

void hwActualizar() {
  const uint32_t ahora = millis();
#if USAR_GIROSCOPIO
  if (giroOk && ahora - tGiro >= 8) {
    tGiro = ahora;
    giro.update();
    float a = giro.getAngleZ();
    float d = a - giroPrevio;
    if (d > 180) d -= 360;
    if (d < -180) d += 360;
    giroPrevio = a;
    giroAcum += SIGNO_GIROSCOPIO * d;
  }
#endif
#if USAR_ULTRASONIDO
  if (ahora - tUS >= 60) {
    tUS = ahora;
    float d = us.distanceCm(200);
    distUS = (d <= 0 || d >= 399) ? 999 : d;   // la biblioteca da 400 si no hay eco
  }
#endif
#if USAR_SIGUELINEAS
  uint8_t s = lineas.readSensors();   // 0 = los dos en negro, 3 = los dos en blanco
  estadoLinea = ((s & 0x02) ? 0 : 1) | ((s & 0x01) ? 0 : 2);
#endif
}

static bool motoresParados = true;
bool hwMotoresParados() { return motoresParados; }

void hwMotores(int izq, int der) {
  motoresParados = (izq == 0 && der == 0);
  encIzq.setMotorPwm(constrain(izq, -255, 255) * SENTIDO_MOTOR_IZQ);
  encDer.setMotorPwm(constrain(der, -255, 255) * SENTIDO_MOTOR_DER);
}
void hwParar() { hwMotores(0, 0); }
long hwPulsosIzq() { return leerPulsos(encIzq) * SENTIDO_COD_IZQ; }
long hwPulsosDer() { return leerPulsos(encDer) * SENTIDO_COD_DER; }

void hwPinzaPwm(int pwm) { encPinza.setMotorPwm(constrain(pwm, -255, 255) * SENTIDO_PINZA); }
long hwPulsosPinza() { return leerPulsos(encPinza) * SENTIDO_COD_PINZA; }
void hwBrazoPwm(int pwm) { if (USAR_BRAZO) encBrazo.setMotorPwm(constrain(pwm, -255, 255) * SENTIDO_BRAZO); }
long hwPulsosBrazo() { return leerPulsos(encBrazo) * SENTIDO_COD_BRAZO; }

static MeEncoderOnBoard& encDe(uint8_t m) {
  switch (m) { case MOT_IZQ: return encIzq; case MOT_DER: return encDer; case MOT_PINZA: return encPinza; default: return encBrazo; }
}
void hwCero(uint8_t m) {
  noInterrupts();
  encDe(m).setPulsePos(0);
  interrupts();
}
void hwMotorPwm(uint8_t m, int pwm) {
  switch (m) {
    case MOT_IZQ: encIzq.setMotorPwm(constrain(pwm, -255, 255) * SENTIDO_MOTOR_IZQ); break;
    case MOT_DER: encDer.setMotorPwm(constrain(pwm, -255, 255) * SENTIDO_MOTOR_DER); break;
    case MOT_PINZA: hwPinzaPwm(pwm); break;
    default: encBrazo.setMotorPwm(constrain(pwm, -255, 255) * SENTIDO_BRAZO); break;
  }
}
long hwPulsos(uint8_t m) {
  switch (m) {
    case MOT_IZQ: return hwPulsosIzq();
    case MOT_DER: return hwPulsosDer();
    case MOT_PINZA: return hwPulsosPinza();
    default: return hwPulsosBrazo();
  }
}

float hwDistanciaUS() { return distUS; }
uint8_t hwLinea() { return estadoLinea; }
bool hwColorPresente() { return colorOk; }

// Ganancia automática del BH1745 (×1, ×2, ×16): un objeto lejano refleja poca luz
// del LED -> se sube la sensibilidad; demasiado cerca satura -> se baja. Las
// lecturas se devuelven normalizadas a ×1 (la calibración sigue valiendo).
static uint8_t gananciaColor = 1;
static char senalColor = '?';   // D débil (lejos), B buena, S saturada (demasiado cerca)
uint8_t hwColorGanancia() { return gananciaColor; }
char hwColorSenal() { return senalColor; }

bool hwLeerColor(LecturaColor& l) {
  const uint32_t ahora = millis();
#if TIPO_SENSOR_COLOR == 1
  if ((int32_t)(ahora - tColor) < 165) return false;
  tColor = ahora;
  sensorColor.ColorDataRead();
  const uint16_t cBruto = sensorColor.ReturnColorData();
  const uint8_t g = gananciaColor;
  l.r = (sensorColor.ReturnRedData() + g / 2) / g;
  l.g = (sensorColor.ReturnGreenData() + g / 2) / g;
  l.b = (sensorColor.ReturnBlueData() + g / 2) / g;
  l.c = (cBruto + g / 2) / g;
  senalColor = cBruto > 60000 ? 'S' : (g == 16 && cBruto < 800) ? 'D' : 'B';
  // ajuste de la ganancia para la medida siguiente
  uint8_t nueva = g;
  if (cBruto < 700 && g < 16) nueva = g == 1 ? 2 : 16;
  else if (cBruto > 52000 && g > 1) nueva = g == 16 ? 2 : 1;
  if (nueva != g) {
    gananciaColor = nueva;
    sensorColor.writeReg(MODE_CONTROL2, 0x10 | (nueva == 1 ? 0x00 : nueva == 2 ? 0x01 : 0x02));
    tColor = ahora + 170;   // la medida en curso mezcla las dos ganancias: se descarta
  }
  return true;
#elif TIPO_SENSOR_COLOR == 2
  if (ahora - tColor < 25) return false;
  tColor = ahora;
  uint8_t b[8];
  if (!tcsLeer(0x14, b, 8)) return false;
  l.c = b[1] << 8 | b[0];
  l.r = b[3] << 8 | b[2];
  l.g = b[5] << 8 | b[4];
  l.b = b[7] << 8 | b[6];
  return true;
#else
  (void)l; (void)ahora;
  return false;
#endif
}
