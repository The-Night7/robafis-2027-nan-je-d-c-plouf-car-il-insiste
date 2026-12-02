// =============================================================================
//  ColonyAFIS — Robot recolector autónomo — ROBAFIS 2026
//  Placa MegaPi (mBot Ultimate 2.0). Ver README.md en la raíz del repositorio.
// =============================================================================
#include "src/makeblock/MeMegaPi.h"
#include "config.h"
#include "nucleo.h"
#include "hardware.h"
#include "color.h"
#include "mundo.h"
#include "mision.h"
#include "comandos.h"

static void ejecutarPrueba() {
  const uint8_t prueba = P.prueba;
  const float arg = P.arg;
  P.prueba = 0;
  g_abortar = false;
  R.escenario = E_PRUEBA;
  Res r = RES_OK;
  switch (prueba) {
    case 1: {   // PRUEBA AVANZAR <cm>: mide los pulsos para calibrar CM_POR_PULSO
      const long i0 = hwPulsosIzq(), d0 = hwPulsosDer();
      r = avanzar(arg, PWM_CRUCERO, F_IGNORAR_US);
      evento(F("PRUEBA"));
      OUT.print(F(" avanzar_cm=")); OUT.print(arg, 1);
      OUT.print(F(" pulsos_izq=")); OUT.print(hwPulsosIzq() - i0);
      OUT.print(F(" pulsos_der=")); OUT.print(hwPulsosDer() - d0);
      OUT.print(F(" giro=")); OUT.print(R.pose.h, 1);
      break;
    }
    case 2: {
      const float h0 = R.pose.h;
      r = girarA(h0 + arg);
      evento(F("PRUEBA"));
      OUT.print(F(" girar=")); OUT.print(arg, 1);
      OUT.print(F(" medido=")); OUT.print(R.pose.h - h0, 1);
      break;
    }
    case 3:
      r = arg > 0.5f ? pinzaCerrar() : pinzaAbrir();
      evento(F("PRUEBA"));
      OUT.print(F(" pinza_pulsos=")); OUT.print(hwPulsosPinza());
      break;
    case 5:
      r = arg > 0.5f ? brazoBajar() : brazoSubir();
      evento(F("PRUEBA"));
      OUT.print(F(" brazo_pulsos=")); OUT.print(hwPulsosBrazo());
      break;
    case 4:
      hwGiroCalibrar();
      reiniciarPose(R.pose.x, R.pose.y, R.pose.h);
      evento(F("PRUEBA"));
      OUT.print(F(" giroscopio=")); OUT.print(hwGiroPresente() ? 1 : 0);
      break;
  }
  OUT.print(F(" res=")); OUT.print(r);
  finLinea();
  hwParar();
  R.escenario = E_NINGUNO;
}

void setup() {
  Serial.begin(BAUDIOS);
#if USAR_SERIAL2
  Serial2.begin(BAUDIOS);
#endif
  Serial3.begin(BAUDIOS);
  hwIniciar();
  colorIniciar();
  nucleoIniciar();
  const uint8_t ninguno[N_YAC] = {R_DESCONOCIDO, R_DESCONOCIDO, R_DESCONOCIDO};
  mundoReiniciar(-1, ninguno, ES_EQUILIBRADA);
  evento(F("HOLA"));
  OUT.print(F(" robot=ColonyAFIS version=1.0 giro="));
  OUT.print(hwGiroPresente() ? 1 : 0);
  OUT.print(F(" color="));
  OUT.print(hwColorPresente() ? 1 : 0);
  finLinea();
}

void loop() {
  tick();

  if (P.inicio) {
    const uint8_t e = P.inicio;
    P.inicio = 0;
    comandosIniciarEscenario(e);
  }

  if (P.reanudar) {
    P.reanudar = false;
    if (R.modo == M_PARADA) {
      if (P.reanudarColonia) reiniciarPose(POSE_INICIAL_X, POSE_INICIAL_Y, POSE_INICIAL_RUMBO);
      R.modo = M_MARCHA;
      g_abortar = false;
      marcarEnlace();
      evento(F("REANUDADO"));
      OUT.print(P.reanudarColonia ? F(" pos=COLONIA") : F(" pos=SITIO"));
      finLinea();
      pinzaAbrir();   // el árbitro ha retirado el cubo eventual
      brazoSubir();
    }
  }

  if (R.modo == M_MARCHA && !g_abortar) {
    if (R.escenario == E_PARTIDA) ejecutarPartida();
    else if (R.escenario == E_AUTOTEST) ejecutarAutotest();
    hwParar();
  }

  if (P.prueba && R.modo != M_MARCHA) ejecutarPrueba();
}
