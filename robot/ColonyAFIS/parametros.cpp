#include "parametros.h"
#include "config.h"
#include <EEPROM.h>

Parametros CFG;

static const uint16_t MAGIA_PARAM = 0x5A08;   // cambiar si cambia la estructura
static const int DIR_PARAM = 256;

const DescParam PARAMS[] = {
  {"slotIzq", 'b', &CFG.slotIzq},
  {"slotDer", 'b', &CFG.slotDer},
  {"slotPinza", 'b', &CFG.slotPinza},
  {"slotBrazo", 'b', &CFG.slotBrazo},
  {"sentIzq", 'b', &CFG.sentIzq},
  {"sentDer", 'b', &CFG.sentDer},
  {"codIzq", 'b', &CFG.codIzq},
  {"codDer", 'b', &CFG.codDer},
  {"sentPinza", 'b', &CFG.sentPinza},
  {"codPinza", 'b', &CFG.codPinza},
  {"sentBrazo", 'b', &CFG.sentBrazo},
  {"codBrazo", 'b', &CFG.codBrazo},
  {"signoGiro", 'b', &CFG.signoGiro},
  {"cmPorPulso", 'f', &CFG.cmPorPulso},
  {"anchoVia", 'f', &CFG.anchoVia},
  {"frenteSuelo", 'f', &CFG.frenteSuelo},
  {"trasera", 'f', &CFG.trasera},
  {"medioAncho", 'f', &CFG.medioAncho},
  {"distCubo", 'f', &CFG.distCubo},
  {"distColor", 'f', &CFG.distColor},
  {"distLinea", 'f', &CFG.distLinea},
  {"poseX", 'f', &CFG.poseX},
  {"poseY", 'f', &CFG.poseY},
  {"yPasillo", 'f', &CFG.yPasillo},
  {"velCrucero", 'f', &CFG.velCrucero},
  {"velLenta", 'f', &CFG.velLenta},
  {"velBusqueda", 'f', &CFG.velBusqueda},
  {"aceleracion", 'f', &CFG.aceleracion},
  {"ffIzq", 'f', &CFG.ffIzq},
  {"ffDer", 'f', &CFG.ffDer},
  {"arranqueIzq", 'h', &CFG.arranqueIzq},
  {"arranqueDer", 'h', &CFG.arranqueDer},
  {"kpVel", 'f', &CFG.kpVel},
  {"kiVel", 'f', &CFG.kiVel},
  {"kpRumbo", 'f', &CFG.kpRumbo},
  {"giroVelMax", 'f', &CFG.giroVelMax},
  {"giroAcel", 'f', &CFG.giroAcel},
  {"pinzaPwm", 'h', &CFG.pinzaPwm},
  {"pinzaTope", 'b', &CFG.pinzaTope},
  {"brazoPwm", 'h', &CFG.brazoPwm},
  {"brazoPwmBajar", 'h', &CFG.brazoPwmBajar},
  {"brazoTope", 'b', &CFG.brazoTope},
  {"giroscopio", 'b', &CFG.giroscopio},
  {"pinzaMs", 'h', &CFG.pinzaMs},
  {"brazoMs", 'h', &CFG.brazoMs},
  {"sepLinea", 'f', &CFG.sepLinea},
  {"pinzaPulsos", 'h', &CFG.pinzaPulsos},
  {"pinzaSostener", 'h', &CFG.pinzaSostener},
  {"pinzaCubo", 'h', &CFG.pinzaCubo},
  {"pinzaMedioAncho", 'f', &CFG.pinzaMedioAncho},
  {"pinzaProfundidad", 'f', &CFG.pinzaProfundidad},
  {"usarBrazo", 'b', &CFG.usarBrazo},
  {"brazoPulsos", 'h', &CFG.brazoPulsos},
  {"brazoSostener", 'h', &CFG.brazoSostener},
  {"tarjetaBrazo", 'b', &CFG.tarjetaBrazo},
  {"leerTarjeta", 'b', &CFG.leerTarjeta},
};
const uint8_t N_PARAMS = sizeof(PARAMS) / sizeof(PARAMS[0]);

void parametrosDefecto() {
  CFG.slotIzq = DEF_SLOT_MOTOR_IZQ;
  CFG.slotDer = DEF_SLOT_MOTOR_DER;
  CFG.slotPinza = DEF_SLOT_PINZA;
  CFG.slotBrazo = DEF_SLOT_BRAZO;
  CFG.sentIzq = DEF_SENTIDO_MOTOR_IZQ;
  CFG.sentDer = DEF_SENTIDO_MOTOR_DER;
  CFG.codIzq = DEF_SENTIDO_COD_IZQ;
  CFG.codDer = DEF_SENTIDO_COD_DER;
  CFG.sentPinza = DEF_SENTIDO_PINZA;
  CFG.codPinza = DEF_SENTIDO_COD_PINZA;
  CFG.sentBrazo = DEF_SENTIDO_BRAZO;
  CFG.codBrazo = DEF_SENTIDO_COD_BRAZO;
  CFG.signoGiro = DEF_SIGNO_GIROSCOPIO;
  CFG.cmPorPulso = DEF_CM_POR_PULSO;
  CFG.anchoVia = DEF_ANCHO_VIA_CM;
  CFG.frenteSuelo = DEF_FRENTE_SUELO_CM;
  CFG.trasera = DEF_DIST_TRASERA_CM;
  CFG.medioAncho = DEF_MEDIO_ANCHO_CM;
  CFG.distCubo = DEF_DIST_CUBO_CM;
  CFG.distColor = DEF_DIST_COLOR_CM;
  CFG.distLinea = DEF_DIST_LINEA_CM;
  CFG.poseX = DEF_POSE_INICIAL_X;
  CFG.poseY = DEF_POSE_INICIAL_Y;
  CFG.yPasillo = DEF_Y_PASILLO;
  CFG.velCrucero = DEF_VEL_CRUCERO;
  CFG.velLenta = DEF_VEL_LENTA;
  CFG.velBusqueda = DEF_VEL_BUSQUEDA;
  CFG.aceleracion = DEF_ACELERACION;
  CFG.ffIzq = DEF_FF_IZQ;
  CFG.ffDer = DEF_FF_DER;
  CFG.arranqueIzq = DEF_ARRANQUE_IZQ;
  CFG.arranqueDer = DEF_ARRANQUE_DER;
  CFG.kpVel = DEF_KP_VEL;
  CFG.kiVel = DEF_KI_VEL;
  CFG.kpRumbo = DEF_KP_RUMBO;
  CFG.giroVelMax = DEF_GIRO_VEL_MAX;
  CFG.giroAcel = DEF_GIRO_ACEL;
  CFG.pinzaPwm = DEF_PINZA_PWM;
  CFG.pinzaTope = DEF_PINZA_TOPE;
  CFG.brazoPwm = DEF_BRAZO_PWM;
  CFG.brazoPwmBajar = DEF_BRAZO_PWM_BAJAR;
  CFG.brazoTope = DEF_BRAZO_TOPE;
  CFG.giroscopio = DEF_GIROSCOPIO;
  CFG.pinzaMs = DEF_PINZA_MS;
  CFG.brazoMs = DEF_BRAZO_MS;
  CFG.sepLinea = DEF_SEP_LINEA;
  CFG.pinzaPulsos = DEF_PINZA_PULSOS_CIERRE;
  CFG.pinzaSostener = DEF_PINZA_PWM_SOSTENER;
  CFG.pinzaCubo = DEF_PINZA_PULSOS_CUBO;
  CFG.pinzaMedioAncho = DEF_PINZA_MEDIO_ANCHO;
  CFG.pinzaProfundidad = DEF_PINZA_PROFUNDIDAD;
  CFG.usarBrazo = DEF_USAR_BRAZO;
  CFG.brazoPulsos = DEF_BRAZO_PULSOS_BAJAR;
  CFG.brazoSostener = DEF_BRAZO_PWM_SOSTENER;
  CFG.tarjetaBrazo = DEF_TARJETA_CON_BRAZO_BAJADO;
  CFG.leerTarjeta = DEF_LEER_TARJETA;
}

bool parametrosGuardados = false;

void parametrosCargar() {
  parametrosDefecto();
  uint16_t m;
  EEPROM.get(DIR_PARAM, m);
  parametrosGuardados = (m == MAGIA_PARAM);
  if (parametrosGuardados) EEPROM.get(DIR_PARAM + 2, CFG);
}

void parametrosGuardar() {
  parametrosGuardados = true;
  EEPROM.put(DIR_PARAM, MAGIA_PARAM);
  EEPROM.put(DIR_PARAM + 2, CFG);
}

const DescParam* parametroPorNombre(const char* n) {
  for (uint8_t i = 0; i < N_PARAMS; i++)
    if (strcasecmp(n, PARAMS[i].nombre) == 0) return &PARAMS[i];
  return nullptr;
}

bool parametroAsignar(const DescParam* d, const char* v) {
  if (!d || !v || !*v) return false;
  switch (d->tipo) {
    case 'b': *(int8_t*)d->ptr = (int8_t)atoi(v); break;
    case 'h': *(int16_t*)d->ptr = (int16_t)atoi(v); break;
    case 'f': *(float*)d->ptr = (float)atof(v); break;
    default: return false;
  }
  return true;
}

void parametroImprimir(Print& p, const DescParam* d) {
  p.print(d->nombre);
  p.print('=');
  switch (d->tipo) {
    case 'b': p.print(*(int8_t*)d->ptr); break;
    case 'h': p.print(*(int16_t*)d->ptr); break;
    case 'f': p.print(*(float*)d->ptr, 4); break;
  }
}
