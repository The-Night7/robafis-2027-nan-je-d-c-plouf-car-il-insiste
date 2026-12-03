// =============================================================================
//  Control de bajo nivel: velocidad de las orugas, pinza y brazo
// =============================================================================
//  Orugas: cada oruga está regulada en VELOCIDAD (cm/s) con su codificador:
//    PWM = arranque + ff × consigna + Kp × error + Ki × ∫error
//  Así las dos orugas van igual de rápido aunque un motor sea más débil o las
//  pilas bajen, el robot gira sobre su centro y frena de forma activa.
//
//  Pinza y brazo: acercamiento proporcional con zona lenta, bloqueo detectado por
//  la velocidad del codificador. Al abrir la pinza / subir el brazo se va hasta
//  el tope mecánico y el codificador se pone a 0: el estado se relee cada vez.
// =============================================================================
#pragma once
#include <Arduino.h>

// --- Orugas -------------------------------------------------------------------
void orugasVel(float vIzq, float vDer);   // consignas en cm/s (+ = avanzar)
void orugasParar();                       // PWM 0 inmediato, regulador desactivado
void controlOrugas();                     // se llama en cada tick()
float velIzq();                           // velocidades medidas (cm/s)
float velDer();
float velGiro();                          // velocidad de giro medida (°/s, + = izquierda)

// --- Pilotaje manual (mando), solo en reposo ------------------------------------
// v en cm/s (+ = avanzar), w en °/s (+ = izquierda). Si no llega una orden nueva
// en 300 ms el robot se para solo (mando desconectado, pérdida de enlace...).
void manualVel(float v, float w);
void manualDetener();
// Pinza / brazo con el mando: PWM mantenido (con rampa) mientras lleguen órdenes;
// parada si no llega ninguna en 350 ms. + = cerrar / bajar.
void manualActuador(uint8_t motor, int pwm);
bool manualActivo();
void vigilarManual();

// --- Pinza y brazo ----------------------------------------------------------------
enum EstadoPinza : char { PZ_DESCONOCIDA = '?', PZ_ABIERTA = 'A', PZ_CERRADA = 'C', PZ_CUBO = 'K', PZ_MOVIENDO = 'M' };
enum EstadoBrazo : char { BR_DESCONOCIDO = '?', BR_ARRIBA = 'U', BR_ABAJO = 'D', BR_MOVIENDO = 'M' };
extern char estadoPinza;
extern char estadoBrazo;
void vigilarCubo();                       // se llama en cada tick(): ¿se ha caído el cubo?
