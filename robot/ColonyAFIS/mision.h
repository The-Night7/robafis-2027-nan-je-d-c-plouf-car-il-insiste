// =============================================================================
//  Misiones: comportamientos de alto nivel (recoger, depositar, leer tarjeta)
//  y los dos escenarios del CDC (§3.1): "Partida estándar" y "Auto-test".
// =============================================================================
#pragma once
#include "nucleo.h"

Res misionRecoger(int8_t yac, uint16_t aceptar, uint8_t& recogido);
Res misionDepositar(uint8_t zona);
Res misionLeerTarjeta();
void ejecutarPartida();
void ejecutarAutotest();
