# ColonyAFIS — ROBAFIS 2026

Sistema completo para el concurso ROBAFIS 2026 (CDC v1.3, FAQ v2):

| Carpeta | Contenido |
|---|---|
| `robot/` | Firmware del robot recolector (mBot Ultimate 2.0, placa **MegaPi**), C++/Arduino |
| `interfaz/` | Interfaz del gobernador (TypeScript + Vite, se abre en Chrome/Edge) |
| `consignas/` | Documentos oficiales (CDC, reglamento, FAQ, plantilla del dossier) |
| `docs/manual-gobernador/` | Manual del gobernador (A4 recto-verso, PDF para el Audit 2) y su fuente |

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
| Sigue-líneas (debajo, delante de las orugas) | `PORT_8` (**nunca en el PORT_5**: comparte pines con el Bluetooth) |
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

### Puesta a punto (sin recompilar)

Todos los ajustes (puertos, sentidos de los motores, codificadores, giroscopio, distancia, pinza,
brazo, medidas, colores) se hacen desde la interfaz, pestaña **«Puesta a punto»**, y se guardan
en la EEPROM del robot. `config.h` solo contiene los valores por defecto.

1. **Encender el robot con el brazo ARRIBA y la pinza abierta** (posiciones de referencia).
2. **Asistente, pasos 1-4**: cada motor se mueve medio segundo y se responde a la pregunta
   (avanzó / retrocedió, se cerró / se abrió, bajó / subió, «se movió otra cosa» para corregir
   los puertos). El sentido del motor y el del codificador se corrigen solos.
   Después, **«Calibración automática de las orugas»**: el robot avanza ~30 cm y mide la fuerza
   de cada motor (PWM de arranque y PWM por cm/s) para que las dos orugas vayan igual de rápido.
3. **Paso 5, ¿giroscopio?**: «Sí» si el Me 3-Axis Gyro está montado (el robot corrige solo su
   signo), «No» si no lo hay (ajuste por defecto). **Sin giroscopio**, hacer el **paso 7**: girar
   360°, medir el ángulo real y aplicarlo. Repetirlo 3 veces: si varía más de ±7°, los giros no
   son repetibles (tensión / limpieza de las orugas) y el robot se perderá en los partidos.
4. **Paso 6, distancia**: «Avanzar 50 cm», medir con una regla, escribir el valor, «Aplicar».
5. **Pasos 8-9**: «Abrir hasta el tope» / «Subir hasta el tope» (posición 0), luego llevar la
   pinza y el brazo con los botones finos y guardar «cerrada sin cubo», «cerrada con cubo» y
   «brazo abajo». El robot detecta que ha cogido un cubo cuando la pinza se bloquea entre esas
   dos posiciones.
6. **Medidas del robot** (cm, desde el centro entre las orugas): frente y detrás de las orugas,
   mitad de la anchura, centro del cubo en la pinza, punto que ve el sensor de color, sigue-líneas,
   mitad de la abertura de la pinza. Navegación, giros y seguridad se calculan con ellas.
7. **Colores**: brazo abajo, sensor sobre cada muestra, pulsar la clase. Comprobar con
   «Sensores en vivo». Repetir en el terreno de Toulouse durante los tests operacionales.
8. **Plantilla de salida**: el robot arranca en x = 65 cm, y = 20 cm (modificable), mirando hacia
   los yacimientos. Hacer una plantilla de cartón para que el mantenedor lo coloque siempre igual:
   un error de 2° al colocarlo se convierte en varios cm al final del partido.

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
  dentro (ultrasonido), pasada con la pinza abierta y bajada (un cubo que entra entre las
  mandíbulas es empujado por el fondo de la U), cierre al ver el color o al fondo del yacimiento.
  Si la pinza se bloquea antes del final, hay cubo: se identifica con el sensor de color. Si no,
  siguiente carril (calculados a partir de la abertura de la pinza). La pinza solo se cierra si el
  robot toca el yacimiento (CDC: hay que estar dentro para coger).
- **Control de las orugas** (`control.cpp`): cada oruga está regulada en velocidad con su
  codificador (PI + modelo del motor medido por la calibración automática). Avances con perfil
  trapezoidal y frenado activo; giros con perfil de velocidad angular y llegada estable.
- **Pinza y brazo**: acercamiento proporcional con zona lenta, bloqueo detectado por la velocidad
  del codificador. Al abrir la pinza / subir el brazo se va hasta el tope mecánico y el
  codificador se pone a 0: el estado (abierta / cerrada / con cubo / brazo arriba / abajo) se
  relee en cada ciclo y se muestra en la interfaz. Si el cubo cae durante el transporte, la pinza
  (que sigue apretando) lo nota: evento `CUBO_PERDIDO`.
- **Sin giroscopio** (ajuste `giroscopio = 0`): el rumbo sale de los codificadores y se
  **recalibra con las líneas negras**: al cruzar una línea horizontal conocida, los dos sensores
  del sigue-líneas la tocan con un desfase que da el ángulo exacto del robot. El robot cruza la
  línea de la colonia antes de cada entrada en un yacimiento y, si ha girado mucho desde la
  última línea, antes de cada recorrido largo por el pasillo (que además está 3 cm más lejos de
  los yacimientos). La corrección de y solo se aplica si la línea es inequívoca (la colonia y los
  yacimientos están a 10 cm). Simulación con giros repetibles a ±2 %: 7/7 partidos sin
  infracción, 1-4 infraestructuras; con ±4 % ya no es fiable.
- **Deriva del giroscopio**: cada vez que el robot está parado se mide la deriva y se resta.
- **Tarjeta de estado**: hasta 3 lecturas en posiciones distintas; un cambio de 2 estados o más
  respecto a la estimación (o un colapso) debe confirmarse con una segunda lectura.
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
| Robot perdido | Línea negra donde el mapa no espera ninguna → parada (`LINEA_INESPERADA`) |
| Coger solo dentro del yacimiento (§3.1) | La pinza solo se cierra si la huella del robot toca el yacimiento |
| No entrar en la colonia rival | Geocerca (huella del robot) + detección de línea |
| Máx. 20 s en un yacimiento | Salida forzada a los 14 s, parada automática a los 19 s |
| Un solo yacimiento a la vez | Cálculo exacto de la huella; parada si toca dos |
| No entrar en un yacimiento ocupado | Comprobación ultrasónica antes de entrar |
| No tocar al otro robot | Parada si obstáculo < 16 cm, abandono a los 4 s |
| Pérdida del Bluetooth (FAQ 18) | Pausa de seguridad tras 3 s sin mensajes, reanudación automática |
| Solo parada/reanudación tras el inicio (§3.1) | El robot rechaza cualquier otra orden durante la ejecución |
| Cubo transportado retirado por el árbitro (§3.1, FAQ 5) | El modelo del mundo lo olvida en cada parada |

### Simulación (firmware real + física + árbitro)

`robot/simulacion/` compila el **firmware real, sin modificar**, para el PC, con un terreno
simulado: orugas con zona muerta y deslizamiento, codificadores con 2 % de error de calibración,
giroscopio con deriva, sigue-líneas, sensor de color, pinza en U y brazo con topes, cubos colocados
al azar y repuestos según el estado, degradación del rival y un **árbitro** que comprueba las reglas
del CDC con la posición REAL del robot (salidas, colonia rival, dos yacimientos, 20 s, coger fuera
del yacimiento). Los PING del gobernador se envían en paralelo, como la interfaz.

```bash
cd robot/simulacion
```

```bash
./simular.sh autotest 3
```

```bash
./simular.sh partida 12
```

```bash
./simular.sh control
```

El segundo argumento es la semilla (posición de los cubos). La física incluye inercia, rozamiento
estático, un motor 10 % más débil, pilas que se descargan y una pinza/brazo que arrancan en una
posición cualquiera. Resultados actuales: 10/10 auto-tests correctos (18-37 s, límite 120 s),
5/5 partidos de 6 min sin ninguna infracción (3-4 infraestructuras) y, en `control`: giros con
error < 1,5°, el centro se desplaza < 0,5 cm al pivotar, avances de 50 cm con error y desvío
< 0,3 cm, pinza con y sin cubo bien detectada. `SIM_TRAZA=1` muestra toda la telemetría, `SIM_SIN_GIRO=1` simula un robot
sin giroscopio y `SIM_DESLIZ_VAR=0.02` fija la variabilidad del deslizamiento en los giros
(±2 %; por defecto ±4 %). `SIM_US_BLOQUEADO=1` y `SIM_COD_IZQ_AL_REVES=1` reproducen un
ultrasonido tapado y un codificador mal configurado.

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
- **Puesta a punto**: sensores en vivo, asistente paso a paso, medidas, colores, todos los
  parámetros y terminal (ver sección 1).
- **Mando (manette)** Xbox / PlayStation / genérico, o flechas del teclado: en reposo, con
  «Pilotaje manual» activado, palanca izquierda = avanzar/girar (velocidad regulada), A = cerrar
  pinza, X = abrir, gatillos RT/LT = cerrar/abrir la pinza progresivamente, cruceta ↑↓ / Y / LB /
  RB (mantener) o palanca derecha (proporcional) = subir/bajar el brazo, sin tirones (consigna
  continua con rampa en el robot). El robot se para solo si no recibe
  órdenes durante 0,3 s. **Durante un partido el mando solo sirve de parada de emergencia
  (B / círculo o Select)**: el robot rechaza el pilotaje manual (CDC §3.1).
- **Ecolocalización** (pilotar sin mirar el robot): el terreno con el robot en su posición
  estimada y, en directo, el haz del ultrasonido. Cada eco se dibuja como un **arco** (el haz
  mide ±12°: un eco solo dice «hay algo a d cm en algún punto del haz»); los arcos de varias
  medidas se cruzan y dibujan el contorno del obstáculo. Colores según la distancia: rojo
  < 12 cm, naranja < 25, amarillo < 50, verde < 100, turquesa más lejos; se borran en 20 s.
  Las líneas negras pisadas y los cubos vistos por el sensor de color quedan marcados en el mapa.
  A la derecha: distancia en grande, brújula, radar centrado en el robot (adelante = arriba),
  sigue-líneas y color, y un **sónar sonoro** opcional (pitidos cada vez más rápidos al
  acercarse, tono continuo < 8 cm). «Escanear 360°» hace girar el robot despacio sobre sí mismo
  para cartografiar alrededor. Pilotaje con los botones en pantalla (mantener pulsado), las
  flechas del teclado o el mando, solo en reposo. Durante un partido la vista sigue
  funcionando (solo lectura, sin color).
  Un recuadro de diagnóstico dice si llegan los datos (si no: firmware antiguo), si el
  ultrasonido no recibe ningún eco (probar con la mano a 20 cm; cable del puerto 7) o si ve
  siempre la misma distancia corta (una pieza del robot delante del sensor). Al terminar un
  escaneo, la interfaz pregunta si el robot ha dado de verdad la vuelta completa: sin
  giroscopio las orugas patinan al pivotar y el robot gira menos de lo que cree; con el ángulo
  real se corrige `anchoVia`, lo que arregla también los giros del partido.
- **Para cargar el firmware**, pulsar antes «Desconectar»: si la interfaz tiene el puerto
  abierto, Arduino da «Device or resource busy».
- Si la conexión se abre pero el robot no envía datos, la interfaz muestra qué comprobar.

---

## 3. Protocolo (texto, 115200 baudios, una línea por mensaje)

Gobernador → robot:

```
CONF DUR=360 EST=80 ESTR=EQUILIBRADA YAC=A?M     (antes del inicio; EST=-1 si desconocida)
INICIO PARTIDA | INICIO AUTOTEST
PARADA | REANUDAR | REANUDAR COLONIA | FIN       (únicas órdenes durante la ejecución)
PING                                             (latido cada 500 ms)
ESTADO | COLOR | REFS | CAL <CLASE> | BORRAR_CAL
PARAM | PARAM nombre=valor ... | PARAM_DEFECTO   (ajustes guardados en la EEPROM)
SENSORES 1|0 | MOVER IZQ|DER|PINZA|BRAZO <pwm> <ms> | CERO PINZA|BRAZO | AUTO GIRO
AUTO MOTORES | REFERENCIAR | MANUAL <v cm/s> <w °/s>   (solo en reposo)
ESCANEO [grados]   giro lento (40 °/s) sobre sí mismo, 360 por defecto (solo en reposo)
ECO 1|0            flujo de ecolocalización cada 100 ms (también en partido):
                   ECO x=<cm> y=<cm> h=<°> d=<ultrasonido cm> l=<líneas bit0 izq bit1 der> c=<clase de color o ->
PRUEBA AVANZAR <cm> | PRUEBA GIRAR <°> | PRUEBA PINZA ABRIR|CERRAR | PRUEBA GIROSCOPIO
```

Robot → gobernador: `TEL …` cada 400 ms (posición, modo, estabilidad, carga, zona, yacimientos,
infraestructuras…) y eventos `EV <TIPO> clave=valor…`: `HOLA`, `CONF_OK`, `INICIO`, `OBJETIVO`,
`DETECTADO`, `RECOGIDO`, `DEPOSITADO`, `CONSTRUIDO`, `TERRITORIO`, `PARADA`, `REANUDADO`,
`AUTOTEST_FIN`, `FIN`, `AVISO`…
