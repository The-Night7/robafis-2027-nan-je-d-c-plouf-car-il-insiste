#pragma once
#include <Arduino.h>

// Peticiones que se ejecutan en el bucle principal (nunca dentro de tick())
struct Pendiente {
  uint8_t inicio;          // E_PARTIDA / E_AUTOTEST (0 = nada)
  bool reanudar;
  bool reanudarColonia;
  uint8_t prueba;          // 1 avanzar, 2 girar, 3 pinza, 4 giroscopio, 5 brazo
  float arg;
};
extern Pendiente P;

void comandosLeer();
void comandosIniciarEscenario(uint8_t escenario);
