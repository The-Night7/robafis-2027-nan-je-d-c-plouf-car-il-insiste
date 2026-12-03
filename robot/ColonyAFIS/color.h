// =============================================================================
//  Clasificación de colores (cubos y tarjeta de estado del territorio)
// =============================================================================
//  Cada clase tiene una referencia RGBC calibrada (guardada en EEPROM).
//  La clasificación es contextual: en un yacimiento solo se buscan cubos,
//  en la zona de observación solo tarjetas.
// =============================================================================
#pragma once
#include <Arduino.h>
#include "hardware.h"

enum ClaseColor : uint8_t {
  C_SUELO_GRIS = 0, C_SUELO_BLANCO, C_NEGRO,
  C_CUBO_AZUL, C_CUBO_AMARILLO, C_CUBO_ROJO,
  C_TARJ_VERDE, C_TARJ_AMARILLA, C_TARJ_NARANJA, C_TARJ_ROJA, C_TARJ_NEGRA,
  N_CLASES, C_INDEFINIDO = 0xFF
};

#define MASCARA(c) (1u << (c))
#define MASCARA_YACIMIENTO (MASCARA(C_SUELO_GRIS) | MASCARA(C_SUELO_BLANCO) | MASCARA(C_NEGRO) | \
                            MASCARA(C_CUBO_AZUL) | MASCARA(C_CUBO_AMARILLO) | MASCARA(C_CUBO_ROJO))
#define MASCARA_TARJETA (MASCARA(C_TARJ_VERDE) | MASCARA(C_TARJ_AMARILLA) | MASCARA(C_TARJ_NARANJA) | \
                         MASCARA(C_TARJ_ROJA) | MASCARA(C_TARJ_NEGRA))

void colorIniciar();                                    // carga la calibración
uint8_t colorClasificar(const LecturaColor& l, uint16_t mascara, float* distancia = nullptr);
bool colorCalibrar(uint8_t clase, LecturaColor& media);  // promedia 20 lecturas y guarda
void colorBorrarCalibracion();
uint16_t colorCalibradas();   // máscara: bit i = clase i calibrada
const char* nombreClase(uint8_t c);
uint8_t claseDeNombre(const char* s);
uint8_t recursoDeClase(uint8_t c);                      // cubo -> Recurso, si no R_NINGUNO
uint8_t estadoDeClase(uint8_t c);                       // tarjeta -> EstadoTerritorio
void colorReferencia(uint8_t clase, LecturaColor& l);
