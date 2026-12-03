// =============================================================================
//  Capa de hardware: motores, codificadores, giroscopio, ultrasonido,
//  sigue-líneas, sensor de color y pinza.
// =============================================================================
#pragma once
#include <Arduino.h>

struct LecturaColor { uint16_t r, g, b, c; };

void hwIniciar();
void hwActualizar();                // a llamar en cada ciclo (giroscopio, ultrasonido, líneas)

void hwMotores(int izq, int der);   // PWM con sentido corregido (+ = avanzar)
void hwParar();
bool hwMotoresParados();
long hwPulsosIzq();
long hwPulsosDer();

void hwPinzaPwm(int pwm);           // + = cerrar
long hwPulsosPinza();
void hwBrazoPwm(int pwm);           // + = bajar
long hwPulsosBrazo();

// Acceso genérico a los 4 motores (puesta a punto)
enum Motor : uint8_t { MOT_IZQ = 0, MOT_DER, MOT_PINZA, MOT_BRAZO };
void hwMotorPwm(uint8_t m, int pwm);   // + = avanzar / cerrar / bajar
long hwPulsos(uint8_t m);
void hwCero(uint8_t m);
bool hwRanurasValidas();
bool hwConfigurarRanuras();

void hwGiroCalibrar();              // el robot debe estar inmóvil (~1 s)
bool hwGiroPresente();
float hwRumboGiro();                // grados, sin saltos de ±180 (desenrollado)

float hwDistanciaUS();              // cm (999 si nada / sin sensor)
uint8_t hwLinea();                  // bit0 = sensor izq. en negro, bit1 = sensor der. en negro

bool hwColorPresente();
uint8_t hwColorGanancia();          // 1, 2 o 16 (automática)
char hwColorSenal();                // 'D' débil (lejos), 'B' buena, 'S' saturada (demasiado cerca)
bool hwLeerColor(LecturaColor& l);  // true si hay una medida nueva
