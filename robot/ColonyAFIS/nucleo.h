// =============================================================================
//  Núcleo: estado global, ciclo de servicio (tick), seguridad, odometría,
//  primitivas de movimiento y salida de mensajes hacia el gobernador.
// =============================================================================
//  Todas las primitivas de movimiento son bloqueantes PERO llaman a tick() en
//  cada iteración: los mensajes del gobernador (parada de emergencia...) se
//  procesan siempre, y el robot se detiene en el siguiente ciclo (< 20 ms).
// =============================================================================
#pragma once
#include <Arduino.h>
#include "mapa.h"

enum Modo : uint8_t { M_REPOSO = 0, M_MARCHA, M_PARADA, M_FIN };
enum Escenario : uint8_t { E_NINGUNO = 0, E_PARTIDA, E_AUTOTEST, E_PRUEBA };

enum Res : uint8_t {
  RES_OK = 0,
  RES_ABORTADO,     // parada de emergencia / fin / tiempo agotado
  RES_CONDICION,    // la condición de parada se cumplió
  RES_OBSTACULO,    // bloqueado demasiado tiempo
  RES_TIEMPO_YAC,   // límite de tiempo dentro del yacimiento
  RES_OCUPADO,      // yacimiento ocupado por el otro robot
  RES_VACIO,        // no hay cubo
  RES_RECHAZADO,    // cubo encontrado pero no útil
};

// Opciones de avanzar()
#define F_IGNORAR_US  0x01   // no vigilar obstáculos (aproximación al cubo...)
#define F_SALIDA      0x02   // maniobra de salida de yacimiento (siempre permitida)

struct EstadoRobot {
  Modo modo;
  Escenario escenario;
  bool pausaEnlace;
  uint32_t tInicio;
  uint32_t duracionMs;
  Pose pose;
  int8_t yacActual;        // yacimiento tocado (-1 ninguno)
  uint32_t tEntradaYac;
  uint8_t pinzaCerrada;
  uint8_t brazoBajado;
  const char* accion;      // texto corto para la telemetría
  int8_t zonaObjetivo;
};

extern EstadoRobot R;
extern volatile bool g_abortar;

// --- Salida hacia el gobernador (USB + Bluetooth a la vez) -------------------
class Salida : public Print {
 public:
  size_t write(uint8_t c) override;
};
extern Salida OUT;
void evento(const __FlashStringHelper* tipo);   // empieza una línea "EV <tipo>"
void finLinea();
void aviso(const __FlashStringHelper* txt);

// --- Ciclo ---------------------------------------------------------------------
void nucleoIniciar();
void tick();
void paradaEmergencia(const __FlashStringHelper* motivo);
void finEjecucion(const __FlashStringHelper* motivo);
void reiniciarPose(float x, float y, float h);
void reiniciarSesgoGiro();
void marcarEnlace();
uint32_t msRestantes();
uint32_t msTranscurridos();
float distanciaObstaculo();
void comprobarAntesDeSalir();
uint32_t msEnYacimiento();

// --- Movimiento -------------------------------------------------------------
float difAngulo(float a, float b);   // a - b en [-180, 180]
Res girarA(float rumbo);
Res avanzar(float cm, float vMax, uint8_t flags = 0, bool (*cond)() = nullptr);   // vMax en cm/s
Res irA(float x, float y, uint8_t flags = 0);

// --- Navegación en el terreno ---------------------------------------------------
//  El robot circula por el pasillo (y = Y_PASILLO) con rumbo 0° o 180°. Solo gira
//  en "puntos de giro" del pasillo elegidos para no tocar dos yacimientos ni los
//  cubos ya depositados, y desde allí va en línea recta (a veces en diagonal)
//  hasta su destino. La vuelta se hace en marcha atrás por el mismo camino.
Res alPasillo();
Res porPasilloA(float x);
// Lleva el robot de forma que el punto situado "adelante" cm delante de su centro
// quede sobre (px, py). Devuelve en (tx, ty) el punto de giro usado.
Res acercarA(float px, float py, float adelante, int8_t zonaDestino, float& tx, float& ty);
Res volverA(float tx, float ty);
Res esperar(uint32_t ms);

// --- Pinza ----------------------------------------------------------------------
Res pinzaAbrir();
Res pinzaCerrar();
bool pinzaTieneCubo();    // tras cerrar: la pinza se ha bloqueado antes del final

// --- Brazo ----------------------------------------------------------------------
Res brazoSubir();          // hasta el tope (si BRAZO_TOPE): el codificador se pone a 0
Res brazoBajar();
Res referenciarActuadores(); // brazo arriba + pinza abierta, contra sus topes
