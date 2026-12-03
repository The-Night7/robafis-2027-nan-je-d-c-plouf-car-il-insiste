#include "control.h"
#include "config.h"
#include "hardware.h"
#include "nucleo.h"
#include "mundo.h"

// ---------------------------------------------------------------------------
// Orugas
// ---------------------------------------------------------------------------
static bool activo = false;
static bool manual = false;                // pilotaje con mando en curso
static uint32_t tManual = 0;
static int16_t actObj[4] = {0, 0, 0, 0}, actPwm[4] = {0, 0, 0, 0};   // pinza / brazo con el mando
static uint32_t tAct[4] = {0, 0, 0, 0};
static float refI = 0, refD = 0;           // consignas (cm/s)
static float vI = 0, vD = 0, wGiro = 0;    // medidas filtradas
static float intI = 0, intD = 0;           // integrales del regulador PI
static long pI0 = 0, pD0 = 0;
static float h0 = 0;
static uint32_t t0 = 0;

float velIzq() { return vI; }
float velDer() { return vD; }
float velGiro() { return wGiro; }

void orugasVel(float a, float b) {
  if (!activo) { intI = intD = 0; }
  activo = true;
  refI = a;
  refD = b;
}

void orugasParar() {
  activo = false;
  refI = refD = 0;
  intI = intD = 0;
  hwParar();
}

// Un regulador por oruga. Con consigna 0 frena de forma activa hasta pararse.
static int regular(float ref, float v, float& integ, float ff, int arranque, float dt) {
  const float e = ref - v;
  if (fabs(ref) < 0.05f) {
    integ = 0;
    if (fabs(v) < 1.0f) return 0;
    return constrain((int)(KP_VEL * 2 * e), -110, 110);   // frenado activo
  }
  integ = constrain(integ + e * dt, -60.0f / max(KI_VEL, 0.1f), 60.0f / max(KI_VEL, 0.1f));
  float pwm = (ref > 0 ? arranque : -arranque) + ff * ref + KP_VEL * e + KI_VEL * integ;
  return constrain((int)pwm, -255, 255);
}

// Una oruga a la que se pide moverse (> 4 cm/s) pero que no se mueve o va al
// revés durante 0,7 s: motor sin pilas, sentido o codificador mal configurado...
// Sin esta vigilancia, un codificador al revés haría que el regulador acelerase
// al máximo en la dirección equivocada.
static float tFalloI = 0, tFalloD = 0;
static void vigilarOrugas(float dt) {
  auto mal = [](float ref, float v) { return fabs(ref) > 4 && v * (ref > 0 ? 1 : -1) < 1.0f; };
  tFalloI = mal(refI, vI) ? tFalloI + dt : 0;
  tFalloD = mal(refD, vD) ? tFalloD + dt : 0;
  if (tFalloI < 0.7f && tFalloD < 0.7f) return;
  const bool izq = tFalloI >= 0.7f;
  const float ref = izq ? refI : refD, v = izq ? vI : vD;
  const bool alReves = v * (ref > 0 ? 1 : -1) < -1.5f;
  tFalloI = tFalloD = 0;
  if (izq) paradaEmergencia(alReves ? F("ORUGA_IZQ_AL_REVES") : F("ORUGA_IZQ_NO_SE_MUEVE"));
  else paradaEmergencia(alReves ? F("ORUGA_DER_AL_REVES") : F("ORUGA_DER_NO_SE_MUEVE"));
  if (R.escenario == E_PRUEBA || manual) { manualDetener(); g_abortar = true; }
}

void controlOrugas() {
  const uint32_t ahora = millis();
  if (ahora - t0 < 15) return;
  const float dt = (ahora - t0) / 1000.0f;
  t0 = ahora;
  const long pI = hwPulsosIzq(), pD = hwPulsosDer();
  const float nI = (pI - pI0) * CM_POR_PULSO / dt, nD = (pD - pD0) * CM_POR_PULSO / dt;
  pI0 = pI;
  pD0 = pD;
  vI = 0.6f * vI + 0.4f * nI;
  vD = 0.6f * vD + 0.4f * nD;
  const float w = (R.pose.h - h0) / dt;
  h0 = R.pose.h;
  wGiro = 0.6f * wGiro + 0.4f * w;
  if (!activo) return;
  if (g_abortar && R.escenario != E_PRUEBA && !manual) { orugasParar(); return; }
  vigilarOrugas(dt);
  hwMotores(regular(refI, vI, intI, FF_IZQ, ARRANQUE_IZQ, dt), regular(refD, vD, intD, FF_DER, ARRANQUE_DER, dt));
}

// ---------------------------------------------------------------------------
// Pilotaje manual
// ---------------------------------------------------------------------------
void manualVel(float v, float w) {
  v = constrain(v, -1.5f * VEL_CRUCERO, 1.5f * VEL_CRUCERO);
  w = constrain(w, -GIRO_VEL_MAX, GIRO_VEL_MAX);
  tManual = millis();
  if (fabs(v) < 0.2f && fabs(w) < 1.0f) {   // palancas al centro: frenar y soltar
    if (manual) orugasVel(0, 0);
    return;
  }
  manual = true;
  const float dv = w * DEG_TO_RAD * ANCHO_VIA_CM / 2;
  orugasVel(v - dv, v + dv);
}

void manualDetener() {
  for (uint8_t m = 0; m < 4; m++) { actObj[m] = 0; if (actPwm[m]) { actPwm[m] = 0; hwMotorPwm(m, 0); } }
  if (!manual) return;
  manual = false;
  orugasParar();
}

bool manualActivo() { return manual || actPwm[MOT_PINZA] || actPwm[MOT_BRAZO]; }

void manualActuador(uint8_t m, int pwm) {
  if (m != MOT_PINZA && m != MOT_BRAZO) return;
  actObj[m] = constrain(pwm, -255, 255);
  tAct[m] = millis();
  if (m == MOT_BRAZO) estadoBrazo = BR_MOVIENDO;
  else estadoPinza = PZ_MOVIENDO;
}

// Aplica las consignas de la pinza y del brazo con una rampa (sin tirones)
static void actuadoresManuales() {
  static uint32_t t = 0;
  if (millis() - t < 15) return;
  t = millis();
  for (uint8_t m = MOT_PINZA; m <= MOT_BRAZO; m++) {
    if (!actObj[m] && !actPwm[m]) continue;
    if (millis() - tAct[m] > 350) actObj[m] = 0;            // el mando ya no envía nada
    const int16_t paso = actObj[m] == 0 ? 40 : 14;           // frena más deprisa que acelera
    actPwm[m] += constrain(actObj[m] - actPwm[m], -paso, paso);
    // la zona muerta del motor se salta de golpe (si no, unos ms sin moverse)
    if (actObj[m] && abs(actPwm[m]) < 70) actPwm[m] = actObj[m] > 0 ? 70 : -70;
    if (!actObj[m] && abs(actPwm[m]) < 70) actPwm[m] = 0;
    hwMotorPwm(m, actPwm[m]);
    if (!actPwm[m]) {   // parado: estado según la posición
      const long p = hwPulsos(m);
      if (m == MOT_BRAZO) estadoBrazo = p < 40 ? BR_ARRIBA : p > BRAZO_PULSOS_BAJAR - 60 ? BR_ABAJO : BR_DESCONOCIDO;
      else estadoPinza = p < 40 ? PZ_ABIERTA : PZ_DESCONOCIDA;
    }
  }
}

void vigilarManual() {
  actuadoresManuales();
  if (!manual) return;
  if (millis() - tManual > 300 || (fabs(velIzq()) < 0.5f && fabs(velDer()) < 0.5f && millis() - tManual > 150 && refI == 0 && refD == 0)) {
    manualDetener();
  }
}

// ---------------------------------------------------------------------------
// Vigilancia del cubo transportado: si la pinza (que sigue apretando) se cierra
// más allá del umbral, es que el cubo se ha caído.
// ---------------------------------------------------------------------------
char estadoPinza = PZ_DESCONOCIDA;
char estadoBrazo = BR_DESCONOCIDO;

void vigilarCubo() {
  static uint32_t t = 0;
  if (estadoPinza != PZ_CUBO || millis() - t < 100) return;
  t = millis();
  const long umbral = (PINZA_PULSOS_CIERRE + PINZA_PULSOS_CUBO) / 2;
  if (hwPulsosPinza() > umbral + 30) {
    estadoPinza = PZ_CERRADA;
    hwPinzaPwm(0);
    evento(F("CUBO_PERDIDO"));
    OUT.print(F(" pos="));
    OUT.print(hwPulsosPinza());
    finLinea();
    mundoCuboPerdido();
  }
}
