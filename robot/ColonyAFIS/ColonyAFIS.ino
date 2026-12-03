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
#include "control.h"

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
      r = avanzar(arg, VEL_CRUCERO, F_IGNORAR_US);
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
    case 6: {   // MOVER: movimiento manual de un motor, devuelve los pulsos medidos
      const long p0 = hwPulsos(P.motor);
      const float h0 = hwRumboGiro();
      const uint32_t t0 = millis();
      while (millis() - t0 < P.ms) {
        tick();
        if (g_abortar) break;
        hwMotorPwm(P.motor, P.pwm);
      }
      hwMotorPwm(P.motor, 0);
      if (P.silencio) { R.escenario = E_NINGUNO; return; }   // mando: la siguiente orden sigue
      esperar(150);   // inercia
      evento(F("MOVIDO"));
      OUT.print(F(" motor="));
      OUT.print(P.motor == MOT_IZQ ? F("IZQ") : P.motor == MOT_DER ? F("DER") : P.motor == MOT_PINZA ? F("PINZA") : F("BRAZO"));
      OUT.print(F(" pwm=")); OUT.print(P.pwm);
      OUT.print(F(" pulsos=")); OUT.print(hwPulsos(P.motor) - p0);
      OUT.print(F(" posicion=")); OUT.print(hwPulsos(P.motor));
      OUT.print(F(" giro=")); OUT.print(hwRumboGiro() - h0, 1);
      break;
    }
    case 7: {   // AUTO GIRO: giro a la izquierda con las orugas, sin usar el giroscopio
      if (!hwGiroPresente()) { evento(F("GIRO_AUTO")); OUT.print(F(" giroscopio=0")); break; }
      const float h0 = hwRumboGiro();
      const uint32_t t0 = millis();
      while (millis() - t0 < 500) {
        tick();
        if (g_abortar) break;
        hwMotores(-130, 130);
      }
      hwParar();
      esperar(300);
      const float d = hwRumboGiro() - h0;
      bool cambiado = false;
      if (fabs(d) > 5 && d < 0) {   // debería crecer al girar a la izquierda
        CFG.signoGiro = -CFG.signoGiro;
        parametrosGuardar();
        cambiado = true;
      }
      reiniciarPose(R.pose.x, R.pose.y, R.pose.h);
      evento(F("GIRO_AUTO"));
      OUT.print(F(" giroscopio=1 delta=")); OUT.print(d, 1);
      OUT.print(F(" signo=")); OUT.print(CFG.signoGiro);
      OUT.print(F(" cambiado=")); OUT.print(cambiado ? 1 : 0);
      OUT.print(F(" fiable=")); OUT.print(fabs(d) > 5 ? 1 : 0);
      break;
    }
    case 8: {   // AUTO MOTORES: PWM fijo 100 y 190, se mide la velocidad de cada oruga
      float v[2][2];
      const int PWMS[2] = {100, 190};
      for (uint8_t k = 0; k < 2 && !g_abortar; k++) {
        const uint32_t t0 = millis();
        long i0 = 0, d0 = 0;
        uint32_t tm = 0;
        while (millis() - t0 < 900) {
          tick();
          if (g_abortar) break;
          hwMotores(PWMS[k], PWMS[k]);
          if (!tm && millis() - t0 >= 450) { tm = millis(); i0 = hwPulsosIzq(); d0 = hwPulsosDer(); }
        }
        const float dt = (millis() - tm) / 1000.0f;
        v[k][0] = (hwPulsosIzq() - i0) * CM_POR_PULSO / dt;
        v[k][1] = (hwPulsosDer() - d0) * CM_POR_PULSO / dt;
      }
      orugasParar();
      esperar(300);
      evento(F("MOTORES_AUTO"));
      if (g_abortar || v[1][0] - v[0][0] < 1 || v[1][1] - v[0][1] < 1 || v[0][0] <= 0 || v[0][1] <= 0) {
        OUT.print(F(" ok=0 vi100=")); OUT.print(v[0][0], 1); OUT.print(F(" vd100=")); OUT.print(v[0][1], 1);
        OUT.print(F(" vi190=")); OUT.print(v[1][0], 1); OUT.print(F(" vd190=")); OUT.print(v[1][1], 1);
        break;
      }
      CFG.ffIzq = (PWMS[1] - PWMS[0]) / (v[1][0] - v[0][0]);
      CFG.ffDer = (PWMS[1] - PWMS[0]) / (v[1][1] - v[0][1]);
      CFG.arranqueIzq = constrain((int)(PWMS[0] - CFG.ffIzq * v[0][0]), 15, 140);
      CFG.arranqueDer = constrain((int)(PWMS[0] - CFG.ffDer * v[0][1]), 15, 140);
      parametrosGuardar();
      OUT.print(F(" ok=1 ffIzq=")); OUT.print(CFG.ffIzq, 2);
      OUT.print(F(" arranqueIzq=")); OUT.print(CFG.arranqueIzq);
      OUT.print(F(" ffDer=")); OUT.print(CFG.ffDer, 2);
      OUT.print(F(" arranqueDer=")); OUT.print(CFG.arranqueDer);
      OUT.print(F(" vmaxIzq=")); OUT.print((255 - CFG.arranqueIzq) / CFG.ffIzq, 1);
      OUT.print(F(" vmaxDer=")); OUT.print((255 - CFG.arranqueDer) / CFG.ffDer, 1);
      break;
    }
    case 10: {   // ESCANEO: giro lento sobre sí mismo (40 °/s) para «mirar» alrededor
      const float objetivo = constrain(fabs(arg), 10.0f, 720.0f);
      const float sentido = arg < 0 ? -1 : 1;
      const float v = 40.0f * DEG_TO_RAD * ANCHO_VIA_CM / 2;
      float girado = 0, hPrev = R.pose.h;
      const uint32_t t0 = millis();
      while (girado < objetivo && millis() - t0 < (uint32_t)(objetivo / 40.0f * 1000 * 2.5f) + 2000) {
        tick();
        if (g_abortar) break;
        girado += fabs(difAngulo(R.pose.h, hPrev));
        hPrev = R.pose.h;
        orugasVel(-sentido * v, sentido * v);
      }
      orugasParar();
      evento(F("PRUEBA"));
      OUT.print(F(" escaneo=")); OUT.print(girado, 0);
      break;
    }
    case 9:
      r = referenciarActuadores();
      evento(F("PRUEBA"));
      OUT.print(F(" referencia=1"));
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
  orugasParar();
  R.escenario = E_NINGUNO;
}

void setup() {
  Serial.begin(BAUDIOS);
#if USAR_SERIAL2
  Serial2.begin(BAUDIOS);
#endif
  Serial3.begin(BAUDIOS);
  parametrosCargar();   // ajustes guardados desde la interfaz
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
  OUT.print(F(" ajustes="));
  OUT.print(parametrosGuardados ? 1 : 0);
  OUT.print(F(" colores="));
  OUT.print(colorCalibradas());
  OUT.print(F(" tarjeta="));
  OUT.print(LEER_TARJETA ? 1 : 0);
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
      referenciarActuadores();   // el árbitro ha retirado el cubo eventual
    }
  }

  if (R.modo == M_MARCHA && !g_abortar) {
    // estado de la pinza o del brazo desconocido: se releen contra sus topes
    if (estadoPinza == PZ_DESCONOCIDA || estadoBrazo == BR_DESCONOCIDO) referenciarActuadores();
    if (R.tInicio && millis() - R.tInicio < 8000) comprobarAntesDeSalir();
    if (R.modo == M_MARCHA && !g_abortar) {
      if (R.escenario == E_PARTIDA) ejecutarPartida();
      else if (R.escenario == E_AUTOTEST) ejecutarAutotest();
    }
    orugasParar();
  }

  if (P.prueba && R.modo != M_MARCHA) ejecutarPrueba();
}
