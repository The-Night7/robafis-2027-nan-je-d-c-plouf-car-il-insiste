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
  int16_t pwmCrucero;
  int16_t pwmLento;
  int16_t pwmBusqueda;
  int16_t pinzaPulsos;
  int16_t pinzaSostener;
  int16_t pinzaCubo;
  float pinzaMedioAncho;
  float pinzaProfundidad;
  int8_t usarBrazo;
  int16_t brazoPulsos;
  int16_t brazoSostener;
  int8_t tarjetaBrazo;
};
extern Parametros CFG;

struct DescParam { const char* nombre; char tipo; void* ptr; };
extern const DescParam PARAMS[];
extern const uint8_t N_PARAMS;

void parametrosDefecto();
void parametrosCargar();      // al arrancar (si la EEPROM es válida)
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
#define Y_PASILLO (CFG.yPasillo)
#define PWM_CRUCERO (CFG.pwmCrucero)
#define PWM_LENTO (CFG.pwmLento)
#define PWM_BUSQUEDA (CFG.pwmBusqueda)
#define PINZA_PULSOS_CIERRE (CFG.pinzaPulsos)
#define PINZA_PWM_SOSTENER (CFG.pinzaSostener)
#define PINZA_PULSOS_CUBO (CFG.pinzaCubo)
#define PINZA_MEDIO_ANCHO (CFG.pinzaMedioAncho)
#define PINZA_PROFUNDIDAD (CFG.pinzaProfundidad)
#define USAR_BRAZO (CFG.usarBrazo)
#define BRAZO_PULSOS_BAJAR (CFG.brazoPulsos)
#define BRAZO_PWM_SOSTENER (CFG.brazoSostener)
#define TARJETA_CON_BRAZO_BAJADO (CFG.tarjetaBrazo)
