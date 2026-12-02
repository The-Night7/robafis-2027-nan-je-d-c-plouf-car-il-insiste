# ColonyAFIS — ROBAFIS 2026

Sistema completo para el concurso ROBAFIS 2026 (CDC v1.3, FAQ v2):

| Carpeta | Contenido |
|---|---|
| `robot/` | Firmware del robot recolector (mBot Ultimate 2.0, placa **MegaPi**), C++/Arduino |
| `interfaz/` | Interfaz del gobernador (TypeScript + Vite, se abre en Chrome/Edge) |
| `consignas/` | Documentos oficiales (CDC, reglamento, FAQ, plantilla del dossier) |

---

## 1. Robot

### Hardware supuesto (todo configurable en `robot/ColonyAFIS/config.h`)

| Elemento | Puerto por defecto |
|---|---|
| Motor del brazo (sube/baja) | `1B` → `SLOT_BRAZO 1` |
| Oruga izquierda | `2B` → `SLOT_MOTOR_IZQ 2` |
| Oruga derecha | `3B` → `SLOT_MOTOR_DER 3` |
| Pinza | `4B` → `SLOT_PINZA 4` |
| Sensor ultrasónico (mirando hacia delante, **por encima de los cubos**) | `PORT_7` |
| Sigue-líneas (debajo, delante de las orugas) | `PORT_5` (desactiva `Serial2`, ver `USAR_SERIAL2`) |
| Sensor de color (Me Color Sensor) | `PORT_6` |
| Giroscopio Me 3-Axis (I2C, dirección `0x68`) | cualquier puerto libre (p. ej. `PORT_8`); si falta, se usan solo los codificadores |
| Módulo Bluetooth Makeblock | zócalo BT de la MegaPi (`Serial3`) |

El sensor de color debe ver **el suelo justo delante del robot, entre las mandíbulas de la pinza**
(orientado hacia abajo, a 1–3 cm): así ve el cubo cuando entra en la pinza y la tarjeta de estado
cuando el robot avanza sobre la zona de observación. Si el sensor del organizador es un TCS34725
genérico, poner `TIPO_SENSOR_COLOR 2`.

### Compilar y cargar

La librería Makeblock va **incluida** en `robot/ColonyAFIS/src/makeblock/` (GPL v2, ver
`LEEME.md` en esa carpeta): no hay que instalar nada.

Con PlatformIO:

```bash
cd robot
```

```bash
pio run -t upload
```

Con el IDE de Arduino: abrir `robot/ColonyAFIS/ColonyAFIS.ino` (copiar siempre la carpeta
`ColonyAFIS` entera, con su subcarpeta `src`), placa **Arduino Mega or Mega 2560**, procesador
**ATmega2560**, y *Subir*.

### Puesta a punto (una vez, en este orden)

1. **Sentidos de los motores**: pestaña *Mantenimiento* → «Avanzar 20 cm». Si el robot gira o
   retrocede, cambiar `SENTIDO_MOTOR_*` / `SENTIDO_COD_*`.
2. **Giroscopio**: «Girar 90°» debe girar a la izquierda. Si no, `SIGNO_GIROSCOPIO -1`.
3. **Distancia**: «Avanzar 100 cm», medir la distancia real *d* y poner
   `CM_POR_PULSO = CM_POR_PULSO × d / 100`.
4. **Pinza**: «Abrir» / «Cerrar». Ajustar `PINZA_PULSOS_CIERRE` y `SENTIDO_PINZA`
   (o `PINZA_POR_TIEMPO 1` si no hay codificador).
   **Brazo**: encender el robot con el brazo ARRIBA (posición de referencia), luego
   «Bajar» / «Subir». Ajustar `SENTIDO_BRAZO` y `BRAZO_PULSOS_BAJAR`; si el brazo cae solo,
   `BRAZO_PWM_SOSTENER` (p. ej. 40).
5. **Geometría**: medir desde el centro de giro las distancias `FRENTE_SUELO_CM`,
   `DIST_TRASERA_CM`, `MEDIO_ANCHO_CM`, `DIST_CUBO_CM`, `DIST_COLOR_CM`, `DIST_LINEA_CM`.
   Toda la navegación (puntos de giro, aproximaciones, geocerca) se calcula a partir de ellas.
6. **Colores**: poner el sensor sobre cada muestra (suelo gris, suelo blanco, línea negra,
   los 3 cubos y las 5 tarjetas) y pulsar el botón correspondiente. Se guarda en la EEPROM.
   Repetir en el terreno de Toulouse durante los tests operacionales (art. 7.5).
7. **Marca de salida**: el robot arranca en `POSE_INICIAL_*` (por defecto x = 65 cm,
   y = 20 cm, mirando hacia los yacimientos, es decir centrado en la zona Granja). Hacer una
   marca/plantilla para que el mantenedor lo coloque siempre igual. Vale para la colonia A y la B:
   el terreno es simétrico.

### Cómo funciona

- **Coordenadas** relativas a nuestra colonia (abajo), en cm; posición por odometría
  (codificadores) + rumbo por giroscopio, recalibrada en `y` al cruzar la línea de la colonia y la
  línea inferior de los yacimientos.
- **Navegación**: el robot circula por un pasillo (`Y_PASILLO`) entre las zonas y los yacimientos.
  Con un robot de ~25 cm es imposible girar en ese pasillo sin tocar algo, así que los giros se
  hacen en **puntos de giro calculados** (nunca dos yacimientos a la vez, nunca sobre los cubos ya
  depositados, que se colocan en la parte baja de la zona), y desde allí el robot va en línea recta
  (a veces en diagonal) a su destino y vuelve marcha atrás por el mismo camino.
- **Recogida**: aproximación vertical al yacimiento, comprobación de que el otro robot no está
  dentro (ultrasonido), barrido lento en hasta 3 carriles buscando el color del cubo, cierre de la
  pinza, identificación y salida. Se informa: detectado / recogido.
- **Estrategia** (`mundo.cpp`): el robot estima la estabilidad (sus propias acciones + una
  degradación atribuida al rival, corregida cada vez que lee la tarjeta). Para cada
  infraestructura calcula el **valor marginal al final del partido** (incluido el efecto sobre el
  valor de las industrias ya construidas) dividido por el tiempo necesario, y elige la mejor.
  Las 4 estrategias del gobernador ajustan esos pesos.

### Seguridad (trazabilidad CDC)

| Exigencia | Implementación |
|---|---|
| Parada < 3 s (§3.4) | Todas las primitivas llaman a `tick()` cada ciclo: parada en < 20 ms |
| Espera de una orden explícita de reanudación (§3.4, FAQ 17) | Modo `PARADA`, solo sale con `REANUDAR` |
| Parada automática al salir del terreno (§3.1, FAQ 25) | Línea negra detectada cerca del borde que no es una línea conocida, o huella estimada sobre el borde |
| No entrar en la colonia rival | Geocerca (huella del robot) + detección de línea |
| Máx. 20 s en un yacimiento | Salida forzada a los 14 s, parada automática a los 19 s |
| Un solo yacimiento a la vez | Cálculo exacto de la huella; parada si toca dos |
| No entrar en un yacimiento ocupado | Comprobación ultrasónica antes de entrar |
| No tocar al otro robot | Parada si obstáculo < 16 cm, abandono a los 4 s |
| Pérdida del Bluetooth (FAQ 18) | Pausa de seguridad tras 3 s sin mensajes, reanudación automática |
| Solo parada/reanudación tras el inicio (§3.1) | El robot rechaza cualquier otra orden durante la ejecución |
| Cubo transportado retirado por el árbitro (§3.1, FAQ 5) | El modelo del mundo lo olvida en cada parada |

---

## 2. Interfaz del gobernador

```bash
cd interfaz
```

```bash
npm install
```

```bash
npm run dev
```

Abrir la dirección indicada en **Chrome o Edge** (Web Serial / Web Bluetooth). `npm run build`
genera `interfaz/dist/`, utilizable sin conexión a internet el día del concurso.

- **Conexión**: «USB / Bluetooth (serie)» para el cable USB o el puerto COM del Bluetooth
  emparejado; «Bluetooth BLE» para el módulo BLE de Makeblock (UUID modificables en
  Mantenimiento); «Robot simulado» para entrenar al gobernador sin el robot.
- **Preparación**: duración anunciada, estabilidad inicial (si se comunica), estrategia, tipo de
  los yacimientos (si se conoce). Bloqueada en cuanto empieza el partido.
- **Mando**: parada de emergencia (botón, `Esc` o barra espaciadora), reanudación en el sitio o
  desde la colonia, fin de la ejecución.
- **Supervisión**: cronómetro, estado del territorio y estabilidad estimada, mapa en vivo, recurso
  detectado/transportado, zona objetivo, infraestructuras, prosperidad, bonificaciones obtenidas.
- **Diario** exportable en CSV (útil para el dossier de V&V).

---

## 3. Protocolo (texto, 115200 baudios, una línea por mensaje)

Gobernador → robot:

```
CONF DUR=360 EST=80 ESTR=EQUILIBRADA YAC=A?M     (antes del inicio; EST=-1 si desconocida)
INICIO PARTIDA | INICIO AUTOTEST
PARADA | REANUDAR | REANUDAR COLONIA | FIN       (únicas órdenes durante la ejecución)
PING                                             (latido cada 500 ms)
ESTADO | COLOR | REFS | CAL <CLASE> | BORRAR_CAL
PRUEBA AVANZAR <cm> | PRUEBA GIRAR <°> | PRUEBA PINZA ABRIR|CERRAR | PRUEBA GIROSCOPIO
```

Robot → gobernador: `TEL …` cada 400 ms (posición, modo, estabilidad, carga, zona, yacimientos,
infraestructuras…) y eventos `EV <TIPO> clave=valor…`: `HOLA`, `CONF_OK`, `INICIO`, `OBJETIVO`,
`DETECTADO`, `RECOGIDO`, `DEPOSITADO`, `CONSTRUIDO`, `TERRITORIO`, `PARADA`, `REANUDADO`,
`AUTOTEST_FIN`, `FIN`, `AVISO`…
