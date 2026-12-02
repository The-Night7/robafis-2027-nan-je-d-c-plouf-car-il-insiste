// =============================================================================
//  Mapa del territorio (CDC §1.2, figura 1) y tipos comunes
// =============================================================================
//  Sistema de coordenadas en cm, relativo a NUESTRA colonia:
//    - origen en la esquina inferior izquierda vista desde detrás de la colonia
//    - x: 0 → 130 (izquierda → derecha), y: 0 → 110 (colonia propia → rival)
//  El terreno es simétrico por rotación de 180°, por lo que el mismo programa
//  sirve para la colonia A y la colonia B.
//
//      y=110 ┌──────────────────────────── colonia RIVAL ───┐
//      y=75  ├──────────────────────────────────────────────┤
//      y=65  │     [ Y0 ]        [ Y1 ]        [ Y2 ]       │  yacimientos 20x20
//      y=45  │                                              │
//      y=35  ├──────────────────────────────────────────────┤
//      y=25  │ [OBS] [HAB] [GRA] [IND] [REC]                │  zonas 15x15
//      y=10  │                  colonia PROPIA              │
//      y=0   └──────────────────────────────────────────────┘
// =============================================================================
#pragma once
#include <Arduino.h>

#define CAMPO_ANCHO      130.0f
#define CAMPO_ALTO       110.0f
#define ANCHO_LINEA        1.0f
#define LINEA_COLONIA_Y   35.0f   // límite colonia propia / zona de exploración
#define LINEA_RIVAL_Y     75.0f   // límite de la colonia rival (prohibida)

// --- Yacimientos -------------------------------------------------------------
#define N_YAC              3
#define YAC_LADO          20.0f
#define YAC_Y0            45.0f
#define YAC_Y1            65.0f
static const float YAC_CX[N_YAC] = {30.0f, 65.0f, 100.0f};

// --- Zonas de la colonia -------------------------------------------------------
#define ZONA_LADO         15.0f
#define ZONA_Y0           10.0f
#define ZONA_Y1           25.0f
#define ZONA_PRIMERA_X0   12.5f
#define ZONA_PASO         22.5f   // 15 cm de zona + 7.5 cm de separación

enum Zona : uint8_t { Z_OBS = 0, Z_HABITAT, Z_GRANJA, Z_INDUSTRIA, Z_RECICLAJE, N_ZONAS };
inline float zonaCX(uint8_t z) { return ZONA_PRIMERA_X0 + z * ZONA_PASO + ZONA_LADO / 2; }
#define ZONA_CY ((ZONA_Y0 + ZONA_Y1) / 2)

// --- Recursos e infraestructuras -------------------------------------------
enum Recurso : uint8_t { R_AGUA = 0, R_ENERGIA, R_MATERIAL, N_RECURSOS, R_NINGUNO = 0xFE, R_DESCONOCIDO = 0xFF };
enum Infra : uint8_t { I_HABITAT = 0, I_GRANJA, I_INDUSTRIA, I_RECICLAJE, N_INFRAS };
enum EstadoTerritorio : uint8_t { T_ESTABLE = 0, T_ALERTA, T_CRISIS, T_CRITICO, T_COLAPSO, T_DESCONOCIDO };

inline uint8_t zonaDeInfra(uint8_t i) { return i + 1; }

// Coste de cada infraestructura [infra][recurso]  (CDC §2.2)
static const uint8_t COSTE[N_INFRAS][N_RECURSOS] = {
  {1, 0, 1},  // Hábitat: agua + material
  {2, 0, 0},  // Granja: 2 agua
  {0, 1, 2},  // Industria: energía + 2 materiales
  {1, 1, 1},  // Reciclaje: uno de cada
};
// Efecto sobre la estabilidad (CDC §2.3)
static const int8_t EFECTO_INFRA[N_INFRAS] = {0, +4, -4, +8};
static const int8_t EFECTO_RECURSO[N_RECURSOS] = {-1, -2, -3};
// Prosperidad según el estado del territorio al final (CDC §2.4)
static const uint8_t PUNTOS[N_INFRAS][5] = {
  {5, 5, 5, 5, 5},
  {3, 3, 3, 3, 3},
  {12, 11, 9, 6, 3},
  {1, 1, 2, 3, 4},
};
// Retraso de reposición de un cubo según el estado (s). En "estable" el jurado
// lo repone a mano: se estiman unos segundos.
static const uint8_t RETRASO_REPOSICION_S[5] = {5, 10, 20, 40, 40};

inline EstadoTerritorio estadoDeEstabilidad(float s) {
  if (s >= 71) return T_ESTABLE;
  if (s >= 51) return T_ALERTA;
  if (s >= 31) return T_CRISIS;
  if (s >= 1)  return T_CRITICO;
  return T_COLAPSO;
}
// Intervalo [min, max] de estabilidad que corresponde a cada estado
static const int8_t ESTADO_MIN[5] = {71, 51, 31, 1, 0};
static const int8_t ESTADO_MAX[5] = {100, 70, 50, 30, 0};

const char* nombreRecurso(uint8_t r);
const char* nombreZona(uint8_t z);
const char* nombreInfra(uint8_t i);
const char* nombreEstado(uint8_t e);
uint8_t recursoDeLetra(char c);

// --- Geometría -----------------------------------------------------------------
struct Pose { float x, y, h; };  // h en grados, 0 = +x, 90 = +y

// Rectángulo del yacimiento i (línea incluida)
inline bool puntoEnYacimiento(uint8_t i, float x, float y, float margen) {
  return x >= YAC_CX[i] - YAC_LADO / 2 - margen && x <= YAC_CX[i] + YAC_LADO / 2 + margen &&
         y >= YAC_Y0 - margen && y <= YAC_Y1 + margen;
}

// Huella al suelo del robot: devuelve las 4 esquinas en coordenadas del campo
void huellaRobot(const Pose& p, float esquinas[4][2]);
// ¿La huella toca el rectángulo [x0,x1]x[y0,y1]? (separación de ejes, exacto)
bool huellaTocaRect(const Pose& p, float x0, float y0, float x1, float y1);
// Índice del yacimiento tocado (-1 ninguno, -2 varios)
int8_t yacimientoTocado(const Pose& p);
// ¿Algún punto de la huella toca la línea exterior o la colonia rival?
bool huellaFueraDeLimites(const Pose& p, float margen);
// ¿Hay una línea negra conocida cerca del punto (x,y)?
bool lineaConocidaCerca(float x, float y, float tolerancia);
// ¿El punto está dentro de un yacimiento o de una zona (donde hay cubos/tarjeta)?
bool enZonaConObjetos(float x, float y);
// ¿El punto está cerca del borde exterior o de la colonia rival?
bool cercaDeLimite(float x, float y, float distancia);
