// =============================================================================
//  Modelo del mundo (lo que el robot sabe) y estrategia de desarrollo
// =============================================================================
#pragma once
#include <Arduino.h>
#include "mapa.h"

enum Estrategia : uint8_t { ES_EQUILIBRADA = 0, ES_AGRESIVA, ES_ECOLOGICA, ES_HABITAT };

struct Mundo {
  uint8_t tipoYac[N_YAC];          // R_AGUA / R_ENERGIA / R_MATERIAL / R_DESCONOCIDO
  uint32_t libreDesde[N_YAC];      // millis() a partir del cual se espera un cubo
  uint8_t dep[N_INFRAS][N_RECURSOS];  // cubos depositados aún no consumidos
  uint8_t cubosEnZona[N_ZONAS];    // cubos físicamente presentes (para colocar el siguiente)
  uint8_t construidas[N_INFRAS];
  float estabBase;                 // estimación de la estabilidad en tAncla
  uint32_t tAncla;
  bool estabConocida;
  int16_t estabInicial;            // -1 si desconocida
  uint8_t estadoTarjeta;           // última lectura de la tarjeta
  uint32_t tTarjeta;               // 0 = nunca leída
  uint8_t estadoAnunciado;
  float drenajeRival;              // puntos/min
  uint8_t carga;                   // recurso transportado (R_NINGUNO)
  int8_t yacCarga;
  uint8_t estrategia;
  bool bonusRecogida, bonusDeposito, bonusConstruccion, bonusEstado;
};
extern Mundo M;

enum TipoAccion : uint8_t { A_DEPOSITAR, A_RECOGER, A_LEER_TARJETA, A_ESPERAR, A_NADA };
struct Accion {
  TipoAccion tipo;
  int8_t yac;          // A_RECOGER
  uint8_t recurso;     // recurso buscado (o R_DESCONOCIDO al explorar)
  uint16_t aceptar;    // máscara de recursos aceptables (bit = Recurso)
  uint8_t zona;        // A_DEPOSITAR
  uint32_t esperaMs;   // A_ESPERAR
};

void mundoReiniciar(int16_t estabInicial, const uint8_t tipos[N_YAC], uint8_t estrategia);
float estabilidadEstimada();
uint8_t estadoEstimado();
void mundoRecogido(uint8_t recurso, int8_t yac);
void mundoDepositado(uint8_t zona, uint8_t recurso);
void mundoTarjeta(uint8_t estado);
void mundoYacVacio(int8_t yac);
void mundoYacOcupado(int8_t yac);
void mundoTipoYac(int8_t yac, uint8_t recurso);
void mundoParadaEmergencia();
void mundoCuboPerdido();
uint8_t mejorZonaPara(uint8_t recurso);
Accion planificar();
float puntuacionActual();
const char* nombreEstrategia(uint8_t e);
uint8_t estrategiaDeNombre(const char* s);
