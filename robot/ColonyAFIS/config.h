// =============================================================================
//  ColonyAFIS — Configuración del robot recolector (mBot Ultimate 2.0 / MegaPi)
// =============================================================================
//  Los valores marcados "(EEPROM)" son solo los valores POR DEFECTO: se ajustan
//  desde la interfaz (pestaña «Puesta a punto») y se guardan en la EEPROM del
//  robot, sin recompilar. Ver parametros.h.
//  Unidades: centímetros, grados, milisegundos, PWM en [-255, 255].
// =============================================================================
#pragma once
#include <Arduino.h>

// ----------------------------------------------------------------------------
// Puertos (MegaPi)
// ----------------------------------------------------------------------------
#define DEF_SLOT_BRAZO        1      // 1B: motor que sube/baja el brazo (EEPROM)
#define DEF_SLOT_MOTOR_IZQ    2      // 2B: oruga izquierda (EEPROM)
#define DEF_SLOT_MOTOR_DER    3      // 3B: oruga derecha (EEPROM)
#define DEF_SLOT_PINZA        4      // 4B: pinza (EEPROM)
#define DEF_SENTIDO_MOTOR_IZQ (-1)    // +1 o -1 para que PWM>0 = avanzar (EEPROM)
#define DEF_SENTIDO_MOTOR_DER (+1)  // (EEPROM)
#define DEF_SENTIDO_COD_IZQ  (-1)    // +1 o -1 para que los pulsos crezcan al avanzar (EEPROM)
#define DEF_SENTIDO_COD_DER  (+1)  // (EEPROM)
#define DEF_SENTIDO_PINZA    (+1)    // +1 o -1 para que PWM>0 = cerrar (EEPROM)
#define DEF_SENTIDO_COD_PINZA (+1)    // +1 o -1 para que los pulsos crezcan al cerrar (EEPROM)
#define DEF_SENTIDO_BRAZO    (+1)    // +1 o -1 para que PWM>0 = bajar (EEPROM)
#define DEF_SENTIDO_COD_BRAZO (+1)    // +1 o -1 para que los pulsos crezcan al bajar (EEPROM)

#define PUERTO_ULTRASONIDO    PORT_7
#define PUERTO_SIGUELINEAS    PORT_8   // ¡no en el PORT_5! (comparte pines con el Bluetooth, ver USAR_SERIAL2)
#define PUERTO_COLOR          PORT_6
#define DIRECCION_GIROSCOPIO  0x68   // Me 3-Axis Accelerometer and Gyro

// Sensor de color: 1 = Me Color Sensor (Makeblock, BH1745), 2 = TCS34725 genérico
#define TIPO_SENSOR_COLOR     1

#define USAR_GIROSCOPIO       1      // compilar el soporte del giroscopio (se activa con el ajuste «giroscopio»)
#define DEF_GIROSCOPIO        0      // 1 si el robot tiene el Me 3-Axis Gyro montado (EEPROM)
#define DEF_SEP_LINEA         1.4f   // distancia entre los 2 sensores del sigue-líneas, cm (EEPROM)
#define DEF_SIGNO_GIROSCOPIO (+1)    // +1 si el ángulo Z crece al girar a la izquierda (EEPROM)
#define USAR_ULTRASONIDO      1
#define USAR_SIGUELINEAS      1

// ----------------------------------------------------------------------------
// Odometría
// ----------------------------------------------------------------------------
#define DEF_CM_POR_PULSO      0.0270f  // A CALIBRAR: distancia recorrida / pulsos (EEPROM)
#define DEF_ANCHO_VIA_CM      17.0f    // distancia entre orugas (solo si USAR_GIROSCOPIO=0) (EEPROM)

// ----------------------------------------------------------------------------
// Geometría del robot (desde el centro de giro, eje adelante = +)
// ----------------------------------------------------------------------------
#define DEF_DIST_TRASERA_CM   10.0f   // parte trasera en contacto con el suelo (EEPROM)
#define DEF_MEDIO_ANCHO_CM    10.5f   // mitad de la anchura (orugas incluidas) (EEPROM)
#define DEF_FRENTE_SUELO_CM   11.0f   // parte delantera que toca el suelo (orugas) (EEPROM)
#define DEF_DIST_CUBO_CM      15.0f   // centro del cubo cuando está en la pinza (EEPROM)
#define DEF_DIST_COLOR_CM     15.0f   // punto del suelo que ve el sensor de color (EEPROM)
#define DEF_DIST_LINEA_CM      8.0f   // sensor sigue-líneas (EEPROM)

// ----------------------------------------------------------------------------
// Pose inicial (colocada por el mantenedor). Ver README: marca de salida.
// Coordenadas relativas a NUESTRA colonia: x de izquierda a derecha visto desde
// detrás de la colonia, y hacia el centro del terreno. Válido para A y B.
// ----------------------------------------------------------------------------
#define DEF_POSE_INICIAL_X    65.0f  // (EEPROM)
#define DEF_POSE_INICIAL_Y    20.0f  // (EEPROM)
#define POSE_INICIAL_RUMBO    90.0f   // 90° = mirando hacia los yacimientos

// ----------------------------------------------------------------------------
// Movimiento
// ----------------------------------------------------------------------------
// Velocidades (cm/s): las orugas están reguladas en velocidad con los codificadores
#define DEF_VEL_CRUCERO       18.0f  // (EEPROM)
#define DEF_VEL_LENTA         9.0f   // (EEPROM)
#define DEF_VEL_BUSQUEDA      11.0f  // (EEPROM)
#define DEF_ACELERACION       45.0f  // cm/s² (EEPROM)
// Modelo de cada motor: PWM = ff × velocidad + arranque (lo mide «AUTO MOTORES»)
#define DEF_FF_IZQ            8.0f   // PWM por cm/s (EEPROM)
#define DEF_FF_DER            8.0f   // (EEPROM)
#define DEF_ARRANQUE_IZQ      45     // PWM mínimo para que la oruga se mueva (EEPROM)
#define DEF_ARRANQUE_DER      45     // (EEPROM)
#define DEF_KP_VEL            4.0f   // regulador de velocidad: PWM por cm/s de error (EEPROM)
#define DEF_KI_VEL            30.0f  // (EEPROM)
#define DEF_KP_RUMBO          3.0f   // corrección de rumbo en recta: °/s por ° de error (EEPROM)
#define DEF_GIRO_VEL_MAX      140.0f // °/s (EEPROM)
#define DEF_GIRO_ACEL         350.0f // °/s² (EEPROM)
#define TOLERANCIA_GIRO       1.5f    // grados
#define DESVIO_PASILLO_SIN_GIRO 3.0f   // cm más abajo sin giroscopio
#define DEF_Y_PASILLO         29.0f   // carril de circulación (centro del robot) entre zonas y yacimientos (EEPROM)
// Los cubos se depositan en la parte baja de la zona para que ningún giro en el
// pasillo los toque. Tres huecos por zona (desfase en x).
#define ZONA_CUBO_Y           12.5f
static const float HUECOS_DX[3] = {-4.5f, 4.5f, 0.0f};

// ----------------------------------------------------------------------------
// Pinza
// ----------------------------------------------------------------------------
#define PINZA_POR_TIEMPO      0       // 1 = sin codificador: se mueve durante PINZA_MS
#define DEF_PINZA_PWM         200     // (EEPROM)
#define DEF_PINZA_PWM_SOSTENER 70      // par para no soltar el cubo (EEPROM)
#define DEF_PINZA_MS          700     // apertura/cierre completos si el motor no tiene codificador (EEPROM)
#define DEF_BRAZO_MS          1200    // subida/bajada completas si el motor no tiene codificador (EEPROM)
#define DEF_PINZA_TOPE        1       // 1 = al abrir, la pinza va hasta su tope mecánico y se pone a 0 (EEPROM)
#define DEF_PINZA_PULSOS_CIERRE 900     // recorrido abierta -> cerrada en vacío (pulsos) (EEPROM)
#define DEF_PINZA_PULSOS_CUBO  560     // posición en la que un cubo bloquea la pinza (EEPROM)
#define DEF_PINZA_MEDIO_ANCHO  4.0f    // mitad de la anchura útil entre las mandíbulas abiertas, cm (EEPROM)
#define DEF_PINZA_PROFUNDIDAD  3.0f    // profundidad de captura de las mandíbulas, cm (EEPROM)
#define PINZA_MS              700
#define PINZA_TIMEOUT_MS      1500

// ----------------------------------------------------------------------------
// Brazo. Al encender el robot, el brazo debe estar ARRIBA (posición 0).
// Se baja para coger, depositar y leer la tarjeta; se sube para transportar.
// ----------------------------------------------------------------------------
#define DEF_USAR_BRAZO        1  // (EEPROM)
#define DEF_BRAZO_PWM         200     // subida (EEPROM)
#define DEF_BRAZO_PWM_BAJAR   140     // bajada, más suave (EEPROM)
#define DEF_BRAZO_TOPE        1       // 1 = al subir, el brazo va hasta su tope mecánico y se pone a 0 (EEPROM)
#define DEF_BRAZO_PWM_SOSTENER 0       // >0 si el brazo cae solo por su peso (EEPROM)
#define DEF_BRAZO_PULSOS_BAJAR 600     // recorrido arriba -> abajo (pulsos) (EEPROM)
#define BRAZO_TIMEOUT_MS      2000
#define DEF_LEER_TARJETA      1       // 0 si el sensor de color no puede ver el suelo (mira hacia delante) (EEPROM)
#define DEF_TARJETA_CON_BRAZO_BAJADO 1    // 1 si el sensor de color va en la pinza/brazo (EEPROM)

// ----------------------------------------------------------------------------
// Búsqueda del cubo dentro del yacimiento (20x20 cm)
// ----------------------------------------------------------------------------
// Los carriles se calculan a partir de PINZA_MEDIO_ANCHO para cubrir los 20 cm.
#define AVANCE_TRAS_DETECCION_CM  1.0f
#define LECTURAS_CONFIRMACION     2
#define YAC_LIMITE_AVANCE_MS  14000   // tras este tiempo dentro: solo se permite salir
#define YAC_LIMITE_PARADA_MS  19000   // seguridad: parada de emergencia automática
#define YAC_OCUPADO_CM        28      // obstáculo más cerca que esto delante = ocupado

// ----------------------------------------------------------------------------
// Seguridad
// ----------------------------------------------------------------------------
#define OBSTACULO_CM          16      // parada si un objeto está más cerca
#define OBSTACULO_ESPERA_MS   4000    // luego se abandona el desplazamiento
#define MARGEN_GEOCERCA_CM    2.0f    // margen respecto a la línea exterior (1 cm)
#define VIGILAR_ENLACE        1       // pausa automática si se pierde Bluetooth (FAQ 18)
#define ENLACE_TIMEOUT_MS     3000
#define PERIODO_TELEMETRIA_MS 400

// ----------------------------------------------------------------------------
// Estrategia
// ----------------------------------------------------------------------------
#define DURACION_DEFECTO_S    360
#define T_VIAJE_ESTIMADO_S    32.0f   // tiempo medio de un viaje yacimiento -> zona
#define PERIODO_TARJETA_S     150     // releer la tarjeta de estado como mínimo así
#define DRENAJE_RIVAL_DEFECTO 4.0f    // puntos de estabilidad/min que quita el rival

// Velocidad de los puertos serie (USB = Serial, módulo BT = Serial3)
#define BAUDIOS               115200
// El módulo Bluetooth de la MegaPi puede estar cableado a Serial2 o a Serial3 (el
// firmware oficial de Makeblock escucha los dos). Serial2 usa los pines 16/17, los
// mismos que el PORT_5: no conectar ningún sensor en el PORT_5 con USAR_SERIAL2 = 1.
#define USAR_SERIAL2          1

#include "parametros.h"
