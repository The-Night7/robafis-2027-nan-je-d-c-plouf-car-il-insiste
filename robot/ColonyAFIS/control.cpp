#include "control.h"
#include "config.h"
#include "hardware.h"
#include "nucleo.h"
#include "mundo.h"

// ---------------------------------------------------------------------------
// Orugas
// ---------------------------------------------------------------------------
static bool activo = false;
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
  if (g_abortar && R.escenario != E_PRUEBA) { orugasParar(); return; }
  hwMotores(regular(refI, vI, intI, FF_IZQ, ARRANQUE_IZQ, dt), regular(refD, vD, intD, FF_DER, ARRANQUE_DER, dt));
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
