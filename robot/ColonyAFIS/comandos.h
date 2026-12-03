#pragma once
#include <Arduino.h>

// Peticiones que se ejecutan en el bucle principal (nunca dentro de tick())
struct Pendiente {
  uint8_t inicio;          // E_PARTIDA / E_AUTOTEST (0 = nada)
  bool reanudar;
  bool reanudarColonia;
  uint8_t prueba;          // 1 avanzar, 2 girar, 3 pinza, 4 giroscopio, 5 brazo,
                           // 6 mover un motor, 7 comprobar el signo del giroscopio
  float arg;
  uint8_t motor;
  int16_t pwm;
  uint16_t ms;
  bool silencio;           // MOVER ... S: sin evento (movimiento continuo con el mando)
};
extern Pendiente P;

void comandosLeer();
void sensoresEnviar();     // flujo "SEN ..." en reposo (puesta a punto)
void comandosIniciarEscenario(uint8_t escenario);
