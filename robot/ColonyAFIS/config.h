// =============================================================================
//  ColonyAFIS — Configuración del robot recolector (mBot Ultimate 2.0 / MegaPi)
// =============================================================================
//  TODO lo que depende del montaje físico está aquí. Antes del primer partido:
//    1. Ajustar los puertos y sentidos de motor.
//    2. Calibrar CM_POR_PULSO con "PRUEBA AVANZAR 100" (medir con regla).
//    3. Medir la geometría del robot (distancias desde el centro de giro).
//    4. Calibrar los colores desde la interfaz (pestaña Mantenimiento).
//  Unidades: centímetros, grados, milisegundos, PWM en [-255, 255].
// =============================================================================
#pragma once
#include <Arduino.h>

// ----------------------------------------------------------------------------
// Puertos (MegaPi)
// ----------------------------------------------------------------------------
#define SLOT_BRAZO            1      // 1B: motor que sube/baja el brazo
#define SLOT_MOTOR_IZQ        2      // 2B: oruga izquierda
#define SLOT_MOTOR_DER        3      // 3B: oruga derecha
#define SLOT_PINZA            4      // 4B: pinza
#define SENTIDO_MOTOR_IZQ    (-1)    // +1 o -1 para que PWM>0 = avanzar
#define SENTIDO_MOTOR_DER    (+1)
#define SENTIDO_COD_IZQ      (-1)    // +1 o -1 para que los pulsos crezcan al avanzar
#define SENTIDO_COD_DER      (+1)
#define SENTIDO_PINZA        (+1)    // +1 o -1 para que PWM>0 = cerrar
#define SENTIDO_BRAZO        (+1)    // +1 o -1 para que PWM>0 = bajar

#define PUERTO_ULTRASONIDO    PORT_7
#define PUERTO_SIGUELINEAS    PORT_5
#define PUERTO_COLOR          PORT_6
#define DIRECCION_GIROSCOPIO  0x68   // Me 3-Axis Accelerometer and Gyro

// Sensor de color: 1 = Me Color Sensor (Makeblock, BH1745), 2 = TCS34725 genérico
#define TIPO_SENSOR_COLOR     1

#define USAR_GIROSCOPIO       1      // 0 = rumbo estimado solo con los codificadores
#define SIGNO_GIROSCOPIO     (+1)    // +1 si el ángulo Z crece al girar a la izquierda
#define USAR_ULTRASONIDO      1
#define USAR_SIGUELINEAS      1

// ----------------------------------------------------------------------------
// Odometría
// ----------------------------------------------------------------------------
#define CM_POR_PULSO          0.0270f  // A CALIBRAR: distancia recorrida / pulsos
#define ANCHO_VIA_CM          17.0f    // distancia entre orugas (solo si USAR_GIROSCOPIO=0)

// ----------------------------------------------------------------------------
// Geometría del robot (desde el centro de giro, eje adelante = +)
// ----------------------------------------------------------------------------
#define DIST_TRASERA_CM       10.0f   // parte trasera en contacto con el suelo
#define MEDIO_ANCHO_CM        10.5f   // mitad de la anchura (orugas incluidas)
#define FRENTE_SUELO_CM       11.0f   // parte delantera que toca el suelo (orugas)
#define DIST_CUBO_CM          15.0f   // centro del cubo cuando está en la pinza
#define DIST_COLOR_CM         15.0f   // punto del suelo que ve el sensor de color
#define DIST_LINEA_CM          8.0f   // sensor sigue-líneas

// ----------------------------------------------------------------------------
// Pose inicial (colocada por el mantenedor). Ver README: marca de salida.
// Coordenadas relativas a NUESTRA colonia: x de izquierda a derecha visto desde
// detrás de la colonia, y hacia el centro del terreno. Válido para A y B.
// ----------------------------------------------------------------------------
#define POSE_INICIAL_X        65.0f
#define POSE_INICIAL_Y        20.0f
#define POSE_INICIAL_RUMBO    90.0f   // 90° = mirando hacia los yacimientos

// ----------------------------------------------------------------------------
// Movimiento
// ----------------------------------------------------------------------------
#define PWM_CRUCERO           170
#define PWM_LENTO             95
#define PWM_BUSQUEDA          85
#define PWM_GIRO_MAX          150
#define PWM_GIRO_MIN          70
#define KP_RUMBO              4.0f    // corrección de rumbo en línea recta (PWM/°)
#define KP_GIRO               3.0f
#define TOLERANCIA_GIRO       2.0f    // grados
#define RAMPA_PWM_POR_CICLO   12      // aceleración suave (evita deslizar)
#define Y_PASILLO             30.0f   // carril de circulación (centro del robot) entre zonas y yacimientos
// Los cubos se depositan en la parte baja de la zona para que ningún giro en el
// pasillo los toque. Tres huecos por zona (desfase en x).
#define ZONA_CUBO_Y           12.5f
static const float HUECOS_DX[3] = {-4.5f, 4.5f, 0.0f};

// ----------------------------------------------------------------------------
// Pinza
// ----------------------------------------------------------------------------
#define PINZA_POR_TIEMPO      0       // 1 = sin codificador: se mueve durante PINZA_MS
#define PINZA_PWM             180
#define PINZA_PWM_SOSTENER    45      // pequeño par para no soltar el cubo
#define PINZA_PULSOS_CIERRE   900     // recorrido abierta -> cerrada (pulsos)
#define PINZA_MS              700
#define PINZA_TIMEOUT_MS      1500

// ----------------------------------------------------------------------------
// Brazo. Al encender el robot, el brazo debe estar ARRIBA (posición 0).
// Se baja para coger, depositar y leer la tarjeta; se sube para transportar.
// ----------------------------------------------------------------------------
#define USAR_BRAZO            1
#define BRAZO_PWM             160
#define BRAZO_PWM_SOSTENER    0       // >0 si el brazo cae solo por su peso
#define BRAZO_PULSOS_BAJAR    600     // recorrido arriba -> abajo (pulsos)
#define BRAZO_TIMEOUT_MS      2000
#define TARJETA_CON_BRAZO_BAJADO 1    // 1 si el sensor de color va en la pinza/brazo

// ----------------------------------------------------------------------------
// Búsqueda del cubo dentro del yacimiento (20x20 cm)
// ----------------------------------------------------------------------------
#define N_CARRILES            3
static const float CARRILES_CM[N_CARRILES] = {0.0f, -6.0f, 6.0f};  // desfase lateral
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
#define PERIODO_TARJETA_S     100     // releer la tarjeta de estado como mínimo así
#define DRENAJE_RIVAL_DEFECTO 4.0f    // puntos de estabilidad/min que quita el rival

// Velocidad de los puertos serie (USB = Serial, módulo BT = Serial3)
#define BAUDIOS               115200
// El PORT_5 de la MegaPi usa los pines 16/17 = Serial2. Si hay un sensor en el
// PORT_5, Serial2 debe quedar desactivado (0). Si el Bluetooth no responde, mover
// el sensor al PORT_8 y poner 1.
#define USAR_SERIAL2          0
