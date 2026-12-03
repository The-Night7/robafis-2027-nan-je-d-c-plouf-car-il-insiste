// =============================================================================
//  Parámetros ajustables en tiempo de ejecución (guardados en la EEPROM)
// =============================================================================
//  Cada macro de config.h que aparece aquí apunta a un campo de CFG: el código
//  usa los nombres de siempre (CM_POR_PULSO, SENTIDO_MOTOR_IZQ...) pero los
//  valores se cambian desde la interfaz con la orden PARAM, sin recompilar.
// =============================================================================
#pragma once
#include <Arduino.h>

struct Parametros {
  int8_t slotIzq;
  int8_t slotDer;
  int8_t slotPinza;
  int8_t slotBrazo;
  int8_t sentIzq;
  int8_t sentDer;
  int8_t codIzq;
  int8_t codDer;
  int8_t sentPinza;
  int8_t codPinza;
  int8_t sentBrazo;
  int8_t codBrazo;
  int8_t signoGiro;
  float cmPorPulso;
  float anchoVia;
  float frenteSuelo;
  float trasera;
  float medioAncho;
  float distCubo;
  float distColor;
  float distLinea;
  float poseX;
  float poseY;
  float yPasillo;
  float velCrucero;
  float velLenta;
  float velBusqueda;
  float aceleracion;
  float ffIzq;
  float ffDer;
  int16_t arranqueIzq;
  int16_t arranqueDer;
  float kpVel;
  float kiVel;
  float kpRumbo;
  float giroVelMax;
  float giroAcel;
  int16_t pinzaPwm;
  int8_t pinzaTope;
  int16_t brazoPwm;
  int16_t brazoPwmBajar;
  int8_t brazoTope;
  int8_t giroscopio;
  int16_t pinzaMs;
  int16_t brazoMs;
  float sepLinea;
  int16_t pinzaPulsos;
  int16_t pinzaSostener;
  int16_t pinzaCubo;
  float pinzaMedioAncho;
  float pinzaProfundidad;
  int8_t usarBrazo;
  int16_t brazoPulsos;
  int16_t brazoSostener;
  int8_t tarjetaBrazo;
  int8_t leerTarjeta;
};
extern Parametros CFG;

struct DescParam { const char* nombre; char tipo; void* ptr; };
extern const DescParam PARAMS[];
extern const uint8_t N_PARAMS;

void parametrosDefecto();
void parametrosCargar();      // al arrancar (si la EEPROM es válida)
extern bool parametrosGuardados;   // false = valores por defecto, puesta a punto no hecha
void parametrosGuardar();
const DescParam* parametroPorNombre(const char* n);
bool parametroAsignar(const DescParam* d, const char* valor);
void parametroImprimir(Print& p, const DescParam* d);

#define SLOT_MOTOR_IZQ (CFG.slotIzq)
#define SLOT_MOTOR_DER (CFG.slotDer)
#define SLOT_PINZA (CFG.slotPinza)
#define SLOT_BRAZO (CFG.slotBrazo)
#define SENTIDO_MOTOR_IZQ (CFG.sentIzq)
#define SENTIDO_MOTOR_DER (CFG.sentDer)
#define SENTIDO_COD_IZQ (CFG.codIzq)
#define SENTIDO_COD_DER (CFG.codDer)
#define SENTIDO_PINZA (CFG.sentPinza)
#define SENTIDO_COD_PINZA (CFG.codPinza)
#define SENTIDO_BRAZO (CFG.sentBrazo)
#define SENTIDO_COD_BRAZO (CFG.codBrazo)
#define SIGNO_GIROSCOPIO (CFG.signoGiro)
#define CM_POR_PULSO (CFG.cmPorPulso)
#define ANCHO_VIA_CM (CFG.anchoVia)
#define FRENTE_SUELO_CM (CFG.frenteSuelo)
#define DIST_TRASERA_CM (CFG.trasera)
#define MEDIO_ANCHO_CM (CFG.medioAncho)
#define DIST_CUBO_CM (CFG.distCubo)
#define DIST_COLOR_CM (CFG.distColor)
#define DIST_LINEA_CM (CFG.distLinea)
#define POSE_INICIAL_X (CFG.poseX)
#define POSE_INICIAL_Y (CFG.poseY)
// Sin giroscopio el rumbo es menos preciso: el pasillo se aleja de los yacimientos
bool hwGiroPresente();
#define Y_PASILLO (CFG.yPasillo - (hwGiroPresente() ? 0.0f : DESVIO_PASILLO_SIN_GIRO))
#define VEL_CRUCERO (CFG.velCrucero)
#define VEL_LENTA (CFG.velLenta)
#define VEL_BUSQUEDA (CFG.velBusqueda)
#define ACELERACION (CFG.aceleracion)
#define FF_IZQ (CFG.ffIzq)
#define FF_DER (CFG.ffDer)
#define ARRANQUE_IZQ (CFG.arranqueIzq)
#define ARRANQUE_DER (CFG.arranqueDer)
#define KP_VEL (CFG.kpVel)
#define KI_VEL (CFG.kiVel)
#define KP_RUMBO (CFG.kpRumbo)
#define GIRO_VEL_MAX (CFG.giroVelMax)
#define GIRO_ACEL (CFG.giroAcel)
#define PINZA_PWM (CFG.pinzaPwm)
#define PINZA_TOPE (CFG.pinzaTope)
#define BRAZO_PWM (CFG.brazoPwm)
#define BRAZO_PWM_BAJAR (CFG.brazoPwmBajar)
#define BRAZO_TOPE (CFG.brazoTope)
#define TIENE_GIROSCOPIO (CFG.giroscopio)
#define PINZA_MS_SIN_COD (CFG.pinzaMs)
#define BRAZO_MS_SIN_COD (CFG.brazoMs)
#define SEP_LINEA_CM (CFG.sepLinea)
#define PINZA_PULSOS_CIERRE (CFG.pinzaPulsos)
#define PINZA_PWM_SOSTENER (CFG.pinzaSostener)
#define PINZA_PULSOS_CUBO (CFG.pinzaCubo)
#define PINZA_MEDIO_ANCHO (CFG.pinzaMedioAncho)
#define PINZA_PROFUNDIDAD (CFG.pinzaProfundidad)
#define USAR_BRAZO (CFG.usarBrazo)
#define BRAZO_PULSOS_BAJAR (CFG.brazoPulsos)
#define BRAZO_PWM_SOSTENER (CFG.brazoSostener)
#define TARJETA_CON_BRAZO_BAJADO (CFG.tarjetaBrazo)
#define LEER_TARJETA (CFG.leerTarjeta)
