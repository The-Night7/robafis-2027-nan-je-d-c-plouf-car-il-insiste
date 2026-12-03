#include "nucleo.h"
#include "config.h"
#include "hardware.h"
#include "mundo.h"
#include "control.h"

EstadoRobot R;
volatile bool g_abortar = false;
Salida OUT;

// Definidos en comandos.cpp / mundo.cpp
void comandosLeer();
void telemetriaEnviar();
void sensoresEnviar();
void mundoParadaEmergencia();

// ---------------------------------------------------------------------------
// Salida
// ---------------------------------------------------------------------------
size_t Salida::write(uint8_t c) {
  Serial.write(c);
#if USAR_SERIAL2
  Serial2.write(c);
#endif
  Serial3.write(c);
  return 1;
}
void evento(const __FlashStringHelper* tipo) { OUT.print(F("EV ")); OUT.print(tipo); }
void finLinea() { OUT.print('\n'); }
void aviso(const __FlashStringHelper* txt) { evento(F("AVISO")); OUT.print(F(" txt=")); OUT.print(txt); finLinea(); }

// ---------------------------------------------------------------------------
// Odometría
// ---------------------------------------------------------------------------
static long pIzqPrev = 0, pDerPrev = 0;
static float sAcum = 0;   // distancia recorrida por el centro (cm, con signo)
static float giroDesdeFix = 0;   // grados girados desde la última recalibración del rumbo
static float rumboOffset = 0;

// Rumbo del giroscopio corregido de su deriva. Cada vez que las orugas están
// paradas se mide la velocidad aparente de giro (debería ser 0) y se usa como
// estimación del sesgo, que se resta en todo momento.
static float giroCorr = 0, giroPrev = 0, sesgo = 0;
static uint32_t tGiroPrev = 0, tParado = 0, tVentana = 0;
static float acumVentana = 0;

static void actualizarGiroCorregido() {
  const uint32_t ahora = millis();
  const float g = hwRumboGiro();
  const float d = g - giroPrev;
  const float dt = (ahora - tGiroPrev) / 1000.0f;
  giroPrev = g;
  tGiroPrev = ahora;
  giroCorr += d - sesgo * dt;
  if (!hwMotoresParados()) { tParado = ahora; tVentana = 0; return; }
  if (ahora - tParado < 400) return;                 // esperar a que se calme
  if (!tVentana) { tVentana = ahora; acumVentana = 0; return; }
  acumVentana += d;
  if (ahora - tVentana >= 1000) {
    const float vel = acumVentana * 1000.0f / (ahora - tVentana);
    if (fabs(vel) < 2.0f) sesgo = 0.7f * sesgo + 0.3f * vel;
    tVentana = ahora;
    acumVentana = 0;
  }
}

void reiniciarPose(float x, float y, float h) {
  R.pose = {x, y, h};
  pIzqPrev = hwPulsosIzq();
  pDerPrev = hwPulsosDer();
  giroPrev = hwRumboGiro();
  tGiroPrev = millis();
  rumboOffset = h - giroCorr;
}

void reiniciarSesgoGiro() { sesgo = 0; }

static void odometria() {
  long pI = hwPulsosIzq(), pD = hwPulsosDer();
  float dI = (pI - pIzqPrev) * CM_POR_PULSO;
  float dD = (pD - pDerPrev) * CM_POR_PULSO;
  pIzqPrev = pI;
  pDerPrev = pD;
  actualizarGiroCorregido();
  float hNuevo = hwGiroPresente() ? giroCorr + rumboOffset
                                  : R.pose.h + (dD - dI) / ANCHO_VIA_CM * RAD_TO_DEG;
  float hMedio = (R.pose.h + hNuevo) * 0.5f * DEG_TO_RAD;
  float d = (dI + dD) * 0.5f;
  sAcum += d;
  R.pose.x += d * cos(hMedio);
  R.pose.y += d * sin(hMedio);
  giroDesdeFix += fabs(hNuevo - R.pose.h);
  R.pose.h = hNuevo;
}

float difAngulo(float a, float b) {
  float d = fmod(a - b, 360.0f);
  if (d > 180) d -= 360;
  if (d < -180) d += 360;
  return d;
}

// ---------------------------------------------------------------------------
// Seguridad
// ---------------------------------------------------------------------------
static uint32_t ultimoRx = 0;
void marcarEnlace() { ultimoRx = millis(); }

void paradaEmergencia(const __FlashStringHelper* motivo) {
  manualDetener();
  orugasParar();
  hwPinzaPwm(0);
  hwBrazoPwm(0);
  g_abortar = true;
  if (R.modo == M_MARCHA) {
    R.modo = M_PARADA;
    mundoParadaEmergencia();   // el árbitro retira el cubo transportado
  }
  evento(F("PARADA"));
  OUT.print(F(" motivo="));
  OUT.print(motivo);
  finLinea();
}

void finEjecucion(const __FlashStringHelper* motivo) {
  orugasParar();
  hwPinzaPwm(0);
  hwBrazoPwm(0);
  g_abortar = true;
  R.modo = M_FIN;
  evento(F("FIN"));
  OUT.print(F(" motivo="));
  OUT.print(motivo);
  finLinea();
}

uint32_t msTranscurridos() { return R.tInicio ? millis() - R.tInicio : 0; }
uint32_t msRestantes() {
  uint32_t t = msTranscurridos();
  return t >= R.duracionMs ? 0 : R.duracionMs - t;
}
static bool usBloqueado = false;
float distanciaObstaculo() { return usBloqueado ? 999 : hwDistanciaUS(); }

// Antes de salir: en la marca de salida no hay nada delante. Si el ultrasonido
// ve algo cerca, es una pieza del propio robot (brazo, pinza): se ignora el
// ultrasonido en este partido en vez de quedarse bloqueado.
void comprobarAntesDeSalir() {
  usBloqueado = false;
  if (!USAR_ULTRASONIDO) return;
  uint8_t cerca = 0;
  float minimo = 999;
  for (uint8_t i = 0; i < 6; i++) {
    if (esperar(70) != RES_OK) return;
    const float d = hwDistanciaUS();
    minimo = min(minimo, d);
    if (d < OBSTACULO_CM + 4) cerca++;
  }
  if (cerca >= 4) {
    usBloqueado = true;
    evento(F("AVISO"));
    OUT.print(F(" txt=ultrasonido_bloqueado d="));
    OUT.print((int)minimo);
    finLinea();
  }
}
uint32_t msEnYacimiento() { return R.yacActual >= 0 ? millis() - R.tEntradaYac : 0; }

static uint8_t lineaPrev = 0;

// ---------------------------------------------------------------------------
// Rumbo absoluto a partir de las líneas negras horizontales conocidas
// ---------------------------------------------------------------------------
// Al cruzar una línea horizontal con rumbo casi vertical, los dos sensores del
// sigue-líneas (separados SEP_LINEA_CM) la tocan con un desfase de distancia Δ:
// el ángulo del robot respecto a la perpendicular es asin(Δ / SEP). Se mide al
// entrar en la línea y al salir de ella. Imprescindible sin giroscopio: el error
// de rumbo de los giros (deslizamiento de las orugas) se pone a cero en cada viaje.
struct Cruce { float sI, sD; bool hayI, hayD; float s0; };
static Cruce subida = {0, 0, false, false, 0}, bajada = {0, 0, false, false, 0};
static uint8_t lineaBitsPrev = 0;
static float sPrevLinea = 0;
static uint8_t correccionesRumbo = 0;

static bool lineaHorizontalConocida(float sx, float sy, float s) {
  if (fabs(sy - LINEA_COLONIA_Y) < 4.0f) return true;                       // línea de la colonia
  for (uint8_t i = 0; i < N_YAC; i++)                                       // borde inferior de un yacimiento
    if (s > 0 && fabs(sy - YAC_Y0) < 4.0f && fabs(sx - YAC_CX[i]) < YAC_LADO / 2 - 2) return true;
  for (uint8_t z = 1; z < N_ZONAS; z++)                                     // borde superior de una zona
    if (s < 0 && fabs(sy - ZONA_Y1) < 4.0f && fabs(sx - zonaCX(z)) < ZONA_LADO / 2 - 2) return true;
  return false;
}

static void aplicarCruce(Cruce& c, float s) {
  const float delta = c.sI - c.sD;
  c.hayI = c.hayD = false;
  if (fabs(delta) > 0.8f * SEP_LINEA_CM) return;                 // incoherente
  const float desv = asin(constrain(delta / SEP_LINEA_CM, -0.7f, 0.7f)) * RAD_TO_DEG;
  const float medido = (s > 0 ? 90.0f : 270.0f) + desv;
  const float corr = difAngulo(medido, R.pose.h);
  if (fabs(corr) > 15) return;                                   // demasiado lejos: no fiable
  R.pose.h += (hwGiroPresente() ? 0.3f : 0.8f) * corr;
  correccionesRumbo++;
  giroDesdeFix = 0;
}

// Movimiento en línea recta (sin pivotar): +1 hacia delante, -1 marcha atrás, 0 otro
static int8_t sentidoRecto = 0;

static void medirRumboConLinea(uint8_t l, float sx, float sy, float h) {
  const float ds = sAcum - sPrevLinea;
  sentidoRecto = fabs(velGiro()) < 15.0f && fabs(ds) > 0.001f ? (ds > 0 ? 1 : -1) : 0;
  const bool avanza = sentidoRecto > 0;   // el ángulo solo se mide hacia delante
  sPrevLinea = sAcum;
  const uint8_t sube = l & ~lineaBitsPrev, baja = lineaBitsPrev & ~l;
  lineaBitsPrev = l;
  const float s = sin(h);
  if (!avanza || fabs(s) < 0.94f || !lineaHorizontalConocida(sx, sy, s)) {
    subida.hayI = subida.hayD = bajada.hayI = bajada.hayD = false;
    return;
  }
  Cruce* cs[2] = {&subida, &bajada};
  const uint8_t flancos[2] = {sube, baja};
  for (uint8_t k = 0; k < 2; k++) {
    Cruce& c = *cs[k];
    if ((c.hayI || c.hayD) && sAcum - c.s0 > 3.0f) c.hayI = c.hayD = false;   // el otro no llegó
    if (flancos[k] & 1) { c.sI = sAcum; if (!c.hayI && !c.hayD) c.s0 = sAcum; c.hayI = true; }
    if (flancos[k] & 2) { c.sD = sAcum; if (!c.hayI && !c.hayD) c.s0 = sAcum; c.hayD = true; }
    if (c.hayI && c.hayD) aplicarCruce(c, s);
  }
}

static void vigilarLineas() {
  uint8_t l = hwLinea();
  bool flanco = l && !lineaPrev;
  lineaPrev = l;
  const float h = R.pose.h * DEG_TO_RAD;
  const float sx = R.pose.x + DIST_LINEA_CM * cos(h);
  const float sy = R.pose.y + DIST_LINEA_CM * sin(h);
  medirRumboConLinea(l, sx, sy, h);
  if (!l) return;

  // 1) Línea negra cerca del borde del terreno o de la colonia rival y que no es
  //    una línea interior conocida: el robot está saliendo -> parada automática.
  if (cercaDeLimite(sx, sy, 8.0f) && !lineaConocidaCerca(sx, sy, 5.0f)) {
    paradaEmergencia(F("LINEA_LIMITE"));
    return;
  }
  // 1b) Línea negra donde el mapa no espera ninguna (y fuera de yacimientos y
  //     zonas, donde un cubo o la tarjeta pueden parecer oscuros): la posición
  //     estimada es falsa, el robot está perdido -> parada por seguridad.
  if (!lineaConocidaCerca(sx, sy, 6.0f) && !enZonaConObjetos(sx, sy)) {
    paradaEmergencia(F("LINEA_INESPERADA"));
    return;
  }
  if (!flanco || sentidoRecto == 0) return;   // al pivotar el sensor barre un arco: no fiable

  // 2) Recalibración de y con las líneas horizontales conocidas (rumbo casi vertical)
  const float s = sin(h);
  if (fabs(s) < 0.87f) return;   // más de 30° de la vertical: no fiable
  // Líneas horizontales candidatas en esta x. Solo se corrige si la más cercana
  // es inequívoca: a menos de 3,5 cm y la siguiente al menos 3 cm más lejos (la
  // línea de la colonia y el borde de los yacimientos están a 10 cm: confundirlas
  // desplazaría la posición 10 cm de golpe).
  float cand[3];
  uint8_t n = 0;
  cand[n++] = LINEA_COLONIA_Y;
  for (uint8_t i = 0; i < N_YAC; i++)
    if (fabs(sx - YAC_CX[i]) < YAC_LADO / 2 - 1) cand[n++] = YAC_Y0;
  for (uint8_t z = 1; z < N_ZONAS && n < 3; z++)
    if (fabs(sx - zonaCX(z)) < ZONA_LADO / 2 - 1) cand[n++] = ZONA_Y1;
  float yLinea = -1, d1 = 1e9, d2 = 1e9;
  for (uint8_t i = 0; i < n; i++) {
    const float d = fabs(sy - cand[i]);
    if (d < d1) { d2 = d1; d1 = d; yLinea = cand[i]; }
    else if (d < d2) d2 = d;
  }
  if (d1 > 3.5f || d2 - d1 < 3.0f) return;
  // El primer borde detectado depende del sentido de la marcha (y del rumbo)
  const float yBorde = s * sentidoRecto > 0 ? yLinea - ANCHO_LINEA / 2 : yLinea + ANCHO_LINEA / 2;
  R.pose.y += 0.8f * (yBorde - sy);
}

static void vigilarYacimientos() {
  int8_t y = yacimientoTocado(R.pose);
  if (y == -2) { paradaEmergencia(F("DOS_YACIMIENTOS")); return; }
  if (y != R.yacActual) {
    R.yacActual = y;
    R.tEntradaYac = millis();
  }
  if (y >= 0 && millis() - R.tEntradaYac > YAC_LIMITE_PARADA_MS) paradaEmergencia(F("TIEMPO_YACIMIENTO"));
}

static void seguridad() {
  if (R.modo != M_MARCHA || R.escenario == E_PRUEBA) return;
  if (huellaFueraDeLimites(R.pose, -0.5f)) { paradaEmergencia(F("GEOCERCA")); return; }
  vigilarLineas();
  if (R.modo != M_MARCHA) return;
  vigilarYacimientos();
  if (R.modo != M_MARCHA) return;

#if VIGILAR_ENLACE
  bool perdido = millis() - ultimoRx > ENLACE_TIMEOUT_MS;
  if (perdido != R.pausaEnlace) {
    R.pausaEnlace = perdido;
    evento(perdido ? F("ENLACE_PERDIDO") : F("ENLACE_RECUPERADO"));
    finLinea();
  }
#endif
  if (R.escenario == E_PARTIDA && msRestantes() == 0) finEjecucion(F("TIEMPO"));
}

// ---------------------------------------------------------------------------
void nucleoIniciar() {
  memset(&R, 0, sizeof(R));
  R.modo = M_REPOSO;
  R.yacActual = -1;
  R.zonaObjetivo = -1;
  R.accion = "REPOSO";
  R.duracionMs = (uint32_t)DURACION_DEFECTO_S * 1000UL;
  reiniciarPose(POSE_INICIAL_X, POSE_INICIAL_Y, POSE_INICIAL_RUMBO);
}

void tick() {
  comandosLeer();
  hwActualizar();
  odometria();
  controlOrugas();
  vigilarCubo();
  seguridad();
  telemetriaEnviar();
  sensoresEnviar();
  vigilarManual();
  if (R.modo != M_MARCHA && R.escenario != E_PRUEBA && !manualActivo()) orugasParar();
}

// ---------------------------------------------------------------------------
// Primitivas de movimiento
// ---------------------------------------------------------------------------
static bool enPausa() { return R.pausaEnlace && R.modo == M_MARCHA; }

Res esperar(uint32_t ms) {
  const uint32_t t0 = millis();
  while (millis() - t0 < ms) {
    tick();
    if (g_abortar) return RES_ABORTADO;
  }
  return RES_OK;
}

// Frenado activo hasta parar (o 400 ms)
static void frenar() {
  orugasVel(0, 0);
  const uint32_t t0 = millis();
  while (millis() - t0 < 400) {
    tick();
    if (g_abortar) break;
    if (fabs(velIzq()) < 1.0f && fabs(velDer()) < 1.0f) break;
  }
  orugasParar();
}

// Giro sobre sí mismo con perfil de velocidad angular: acelera, va a velocidad
// constante y frena de forma progresiva (raíz cuadrada del ángulo restante), con
// el giroscopio como referencia. Llegada válida = dentro de la tolerancia Y casi
// parado durante 3 ciclos.
Res girarA(float rumbo) {
  uint32_t t0 = millis(), tPrev = millis();
  uint8_t estables = 0;
  float wRef = 0;
  while (true) {
    tick();
    if (g_abortar) { orugasParar(); return RES_ABORTADO; }
    const uint32_t ahora = millis();
    const float dt = max(0.001f, (ahora - tPrev) / 1000.0f);
    tPrev = ahora;
    if (enPausa()) { orugasParar(); wRef = 0; t0 = ahora; continue; }
    const float e = difAngulo(rumbo, R.pose.h);
    if (fabs(e) < TOLERANCIA_GIRO && fabs(velGiro()) < 15) {
      orugasVel(0, 0);
      wRef = 0;
      if (++estables >= 3) { orugasParar(); return RES_OK; }
      continue;
    }
    estables = 0;
    if (ahora - t0 > 6000) { orugasParar(); aviso(F("giro_timeout")); return RES_OBSTACULO; }
    // velocidad angular deseada: frenado progresivo, mínimo para no quedarse corto
    float wObj = min(GIRO_VEL_MAX, sqrt(2 * GIRO_ACEL * 0.8f * max(fabs(e) - 0.5f * TOLERANCIA_GIRO, 0.0f)));
    wObj = max(wObj, 18.0f) * (e > 0 ? 1 : -1);
    const float paso = GIRO_ACEL * dt;
    wRef += constrain(wObj - wRef, -2 * paso, paso);   // aceleración limitada, frenado más fuerte
    const float v = wRef * DEG_TO_RAD * ANCHO_VIA_CM / 2;
    orugasVel(-v, v);   // giro a la izquierda (antihorario) si e > 0
  }
}

// Avance en línea recta con perfil trapezoidal de velocidad (aceleración y
// frenado limitados) y mantenimiento del rumbo con el giroscopio.
Res avanzar(float cm, float vMax, uint8_t flags, bool (*cond)()) {
  const float rumbo = R.pose.h;
  const float sentido = cm >= 0 ? 1.0f : -1.0f;
  const float objetivo = fabs(cm);
  float recorrido = 0, v = 0;
  float xPrev = R.pose.x, yPrev = R.pose.y;
  uint32_t tBloqueo = 0, tPrev = millis();
  uint32_t tLimite = millis() + (uint32_t)(objetivo * 400) + 4000;   // > 2.5 cm/s
  while (true) {
    tick();
    if (g_abortar) { orugasParar(); return RES_ABORTADO; }
    const uint32_t ahora = millis();
    const float dt = max(0.001f, (ahora - tPrev) / 1000.0f);
    tPrev = ahora;
    recorrido += hypot(R.pose.x - xPrev, R.pose.y - yPrev);
    xPrev = R.pose.x;
    yPrev = R.pose.y;
    if (enPausa()) { orugasVel(0, 0); v = 0; tLimite = ahora + (uint32_t)((objetivo - recorrido) * 400) + 4000; continue; }
    const float resto = objetivo - recorrido;
    if (resto <= 0.3f) { frenar(); return RES_OK; }
    if (cond && cond()) { frenar(); return RES_CONDICION; }
    if (sentido > 0 && !(flags & F_SALIDA) && msEnYacimiento() > YAC_LIMITE_AVANCE_MS) { frenar(); return RES_TIEMPO_YAC; }
    if (sentido > 0 && !(flags & F_IGNORAR_US) && distanciaObstaculo() < OBSTACULO_CM) {
      orugasVel(0, 0);
      v = 0;
      if (!tBloqueo) { tBloqueo = ahora; evento(F("OBSTACULO")); finLinea(); }
      if (ahora - tBloqueo > OBSTACULO_ESPERA_MS) { orugasParar(); return RES_OBSTACULO; }
      tLimite = ahora + (uint32_t)(resto * 400) + 4000;
      continue;
    }
    tBloqueo = 0;
    if (ahora > tLimite) { orugasParar(); aviso(F("avance_timeout")); return RES_OBSTACULO; }
    // perfil: v ≤ vMax, v ≤ √(2·a·resto) para frenar a tiempo, aceleración limitada
    const float vObj = max(2.5f, min(vMax, sqrt(2 * ACELERACION * 0.8f * resto)));
    v += constrain(vObj - v, -3 * ACELERACION * dt, ACELERACION * dt);
    // rumbo: velocidad angular de corrección (°/s) convertida en diferencia de orugas
    const float wCorr = constrain(KP_RUMBO * difAngulo(rumbo, R.pose.h), -60.0f, 60.0f);
    const float dv = wCorr * DEG_TO_RAD * ANCHO_VIA_CM / 2;
    orugasVel(sentido * v - dv, sentido * v + dv);
  }
}

Res irA(float x, float y, uint8_t flags) {
  for (uint8_t i = 0; i < 3; i++) {
    float dx = x - R.pose.x, dy = y - R.pose.y;
    float d = hypot(dx, dy);
    if (d < 1.0f) return RES_OK;
    Res r = girarA(atan2(dy, dx) * RAD_TO_DEG);
    if (r != RES_OK) return r;
    r = avanzar(min(d, 50.0f), VEL_CRUCERO, flags);
    if (r != RES_OK) return r;
  }
  return RES_OK;
}

// ---------------------------------------------------------------------------
// Navegación
// ---------------------------------------------------------------------------
Res alPasillo() {
  const float dy = Y_PASILLO - R.pose.y;
  if (fabs(dy) <= 1.5f) return RES_OK;
  const float s = sin(R.pose.h * DEG_TO_RAD);
  if (fabs(s) > 0.5f) {
    // se deshace el camino en línea recta (adelante o atrás según el rumbo)
    const float d = dy / s;
    return avanzar(d, VEL_CRUCERO, d < 0 ? (F_SALIDA | F_IGNORAR_US) : 0);
  }
  return irA(R.pose.x, Y_PASILLO);
}

// Recalibración del rumbo y de y: mirando hacia los yacimientos, el sigue-líneas
// cruza la línea de la colonia (ida y vuelta) y el robot vuelve al pasillo.
Res recalibrarConLineaColonia() {
  Res r = girarA(90);
  if (r != RES_OK) return r;
  const float yAntes = LINEA_COLONIA_Y - ANCHO_LINEA - 1.5f - DIST_LINEA_CM;
  const float yDespues = LINEA_COLONIA_Y + ANCHO_LINEA + 1.5f - DIST_LINEA_CM;
  if (R.pose.y > yAntes) {
    r = avanzar(-(R.pose.y - yAntes), VEL_LENTA, F_SALIDA | F_IGNORAR_US);
    if (r != RES_OK) return r;
  }
  r = avanzar(yDespues - R.pose.y, VEL_LENTA, F_IGNORAR_US);
  if (r != RES_OK) return r;
  return avanzar(-(R.pose.y - Y_PASILLO), VEL_LENTA, F_SALIDA | F_IGNORAR_US);
}

Res porPasilloA(float x) {
  Res r = alPasillo();
  if (r != RES_OK) return r;
  const float dx = x - R.pose.x;
  if (fabs(dx) <= 1.5f) return RES_OK;
  // Sin giroscopio: antes de un recorrido largo con mucho giro acumulado desde la
  // última línea, recalibrar el rumbo (si no, un error de 8° = 8 cm en 60 cm).
  if (!hwGiroPresente() && giroDesdeFix > 100 && fabs(dx) > 20) {
    r = recalibrarConLineaColonia();
    if (r != RES_OK) return r;
  }
  r = girarA(dx > 0 ? 0 : 180);
  if (r != RES_OK) return r;
  return avanzar(fabs(dx), VEL_CRUCERO);
}

// Radio barrido por las partes al suelo durante un giro sobre sí mismo
static float radioGiro() {
  float l = max(FRENTE_SUELO_CM, DIST_TRASERA_CM);
  return sqrt(l * l + MEDIO_ANCHO_CM * MEDIO_ANCHO_CM);
}

static bool circuloTocaRect(float cx, float cy, float r, float x0, float y0, float x1, float y1) {
  float dx = cx < x0 ? x0 - cx : (cx > x1 ? cx - x1 : 0);
  float dy = cy < y0 ? y0 - cy : (cy > y1 ? cy - y1 : 0);
  return dx * dx + dy * dy < r * r;
}

// Rectángulo ocupado por los cubos depositados en una zona
static void rectCubos(uint8_t z, float& x0, float& y0, float& x1, float& y1) {
  x0 = zonaCX(z) - ZONA_LADO / 2;
  x1 = zonaCX(z) + ZONA_LADO / 2;
  y0 = ZONA_Y0;
  y1 = ZONA_CUBO_Y + 1.5f;
}

static float costeGiroEn(float x, float y) {
  const float rg = radioGiro() + 0.5f;
  float c = 0;
  uint8_t nYac = 0;
  for (uint8_t i = 0; i < N_YAC; i++)
    if (circuloTocaRect(x, y, rg, YAC_CX[i] - YAC_LADO / 2 - 1, YAC_Y0 - 1, YAC_CX[i] + YAC_LADO / 2 + 1, YAC_Y1 + 1)) nYac++;
  c += nYac >= 2 ? 1000 : nYac * 25;
  for (uint8_t z = 1; z < N_ZONAS; z++) {
    if (!M.cubosEnZona[z]) continue;
    float x0, y0, x1, y1;
    rectCubos(z, x0, y0, x1, y1);
    if (circuloTocaRect(x, y, rg, x0, y0, x1, y1)) c += 400;
  }
  if (x - rg < ANCHO_LINEA + 1 || x + rg > CAMPO_ANCHO - ANCHO_LINEA - 1) c += 5000;
  return c;
}

static float costeTrayecto(float tx, float ty, float ex, float ey, int8_t zonaDestino) {
  const float h = atan2(ey - ty, ex - tx) * RAD_TO_DEG;
  const float d = hypot(ex - tx, ey - ty);
  float c = 0;
  for (float s = 0; s <= d + 0.01f; s += 2.0f) {
    const float f = min(s, d) / max(d, 0.01f);
    Pose p = {tx + (ex - tx) * f, ty + (ey - ty) * f, h};
    if (huellaFueraDeLimites(p, MARGEN_GEOCERCA_CM)) return 1e6;
    if (yacimientoTocado(p) != -1) c += 60;
    for (uint8_t z = 1; z < N_ZONAS; z++) {
      if (!M.cubosEnZona[z] || z == zonaDestino) continue;
      float x0, y0, x1, y1;
      rectCubos(z, x0, y0, x1, y1);
      if (huellaTocaRect(p, x0, y0, x1, y1)) c += 60;
    }
  }
  return c;
}

Res acercarA(float px, float py, float adelante, int8_t zonaDestino, float& tx, float& ty) {
  // Búsqueda del mejor punto de giro en el pasillo
  float mejorC = 1e9, mejorX = R.pose.x, ex = px, ey = py;
  for (float x = 15; x <= CAMPO_ANCHO - 15 + 0.01f; x += 2.5f) {
    const float d = hypot(px - x, py - Y_PASILLO);
    if (d < adelante + 2) continue;
    const float ux = (px - x) / d, uy = (py - Y_PASILLO) / d;
    const float cx = px - adelante * ux, cy = py - adelante * uy;
    float c = costeGiroEn(x, Y_PASILLO) + costeTrayecto(x, Y_PASILLO, cx, cy, zonaDestino) +
              fabs(x - R.pose.x) / 6.0f + fabs(atan2(uy, ux) * RAD_TO_DEG + 90) / (hwGiroPresente() ? 20.0f : 2.5f);
    if (c < mejorC) { mejorC = c; mejorX = x; ex = cx; ey = cy; }
  }
  tx = mejorX;
  ty = Y_PASILLO;
  if (mejorC >= 1e5) { aviso(F("sin_trayecto_seguro")); return RES_OBSTACULO; }
  (void)ex; (void)ey;
  Res r = porPasilloA(tx);
  if (r != RES_OK) return r;
  // Se apunta al objetivo desde la posición REAL estimada (no desde el punto de
  // giro teórico): así el punto "adelante" cae exactamente sobre (px, py).
  r = girarA(atan2(py - R.pose.y, px - R.pose.x) * RAD_TO_DEG);
  if (r != RES_OK) return r;
  const float d = hypot(px - R.pose.x, py - R.pose.y) - adelante;
  if (d <= 0.3f) return RES_OK;
  return avanzar(d, VEL_LENTA * 1.4f, F_IGNORAR_US);
}

Res volverA(float tx, float ty) {
  return avanzar(-hypot(tx - R.pose.x, ty - R.pose.y), VEL_CRUCERO, F_SALIDA | F_IGNORAR_US);
}

// ---------------------------------------------------------------------------
// Pinza
// ---------------------------------------------------------------------------
// Movimiento de un actuador (pinza o brazo) hacia una posición del codificador.
// PWM proporcional a la distancia (zona lenta al final), mínimo para vencer el
// rozamiento. Bloqueo = el codificador casi no se mueve durante 150 ms.
struct ResAct { bool bloqueado; long pos; bool sinCodificador; };
static bool avisoSinCod[4] = {false, false, false, false};
static bool sinCodificador[4] = {false, false, false, false};   // detectado en un movimiento anterior

// Motor cuyo codificador no cuenta (o sin codificador): se mueve durante un
// tiempo fijo en el sentido pedido (pinzaMs / brazoMs).
static Res moverPorTiempo(uint8_t m, int pwm, uint16_t ms, uint32_t t0) {
  if (!avisoSinCod[m]) {
    avisoSinCod[m] = true;
    evento(F("AVISO"));
    OUT.print(m == MOT_PINZA ? F(" txt=pinza_sin_codificador") : F(" txt=brazo_sin_codificador"));
    finLinea();
  }
  while (millis() - t0 < ms) {
    tick();
    if (g_abortar) { hwMotorPwm(m, 0); return RES_ABORTADO; }
    hwMotorPwm(m, pwm);
  }
  hwMotorPwm(m, 0);
  return RES_OK;
}

// haciaTope: el movimiento va hacia un tope mecánico (abrir la pinza, subir el
// brazo). Si entonces el codificador no cuenta nada, es que YA está en el tope
// (no que falte el codificador), salvo si ya se sabe que no tiene.
static Res moverActuador(uint8_t m, long objetivo, int pwmMax, uint16_t timeoutMs, ResAct& out, bool haciaTope = false) {
  const uint32_t t0 = millis();
  uint32_t tVel = t0, tLento = 0;
  const long pInicio = hwPulsos(m);
  long pVel = pInicio;
  float vel = 1000;
  out.bloqueado = false;
  out.sinCodificador = false;
  while (true) {
    tick();
    if (g_abortar && R.escenario != E_PRUEBA) { hwMotorPwm(m, 0); out.pos = hwPulsos(m); return RES_ABORTADO; }
    if (g_abortar) { hwMotorPwm(m, 0); out.pos = hwPulsos(m); return RES_ABORTADO; }
    const uint32_t ahora = millis();
    const long p = hwPulsos(m);
    const long e = objetivo - p;
    if (labs(e) <= 12) break;
    if (labs(p - pInicio) >= 8) sinCodificador[m] = false;   // el codificador cuenta
    if (ahora - tVel >= 40) {
      vel = (p - pVel) * 1000.0f / (ahora - tVel);
      pVel = p;
      tVel = ahora;
    }
    // ¿el codificador no ha contado nada en 350 ms con el motor alimentado?
    if (ahora - t0 > 350 && labs(p - pInicio) < 8 && haciaTope && !sinCodificador[m]) {
      out.bloqueado = true;   // ya estaba contra el tope
      break;
    }
    if (ahora - t0 > 350 && labs(p - pInicio) < 8) {
      sinCodificador[m] = true;
      out.sinCodificador = true;
      const int pwm = (objetivo > p ? 1 : -1) * pwmMax;
      const uint16_t ms = m == MOT_BRAZO ? BRAZO_MS_SIN_COD : PINZA_MS_SIN_COD;
      Res r = moverPorTiempo(m, pwm, ms, t0);
      out.pos = hwPulsos(m);
      return r;
    }
    if (ahora - t0 > 250 && fabs(vel) < 80) {
      if (!tLento) tLento = ahora;
      else if (ahora - tLento > 150) { out.bloqueado = true; break; }
    } else {
      tLento = 0;
    }
    if (ahora - t0 > timeoutMs) { out.bloqueado = true; break; }
    const int pwm = constrain((int)(0.6f * labs(e)), 80, pwmMax);
    hwMotorPwm(m, e > 0 ? pwm : -pwm);
  }
  hwMotorPwm(m, 0);
  out.pos = hwPulsos(m);
  return RES_OK;
}

static void eventoPinza() {
  evento(F("PINZA"));
  OUT.print(F(" estado="));
  OUT.print(estadoPinza == PZ_ABIERTA ? F("ABIERTA") : estadoPinza == PZ_CERRADA ? F("CERRADA") :
            estadoPinza == PZ_CUBO ? F("CUBO") : F("DESCONOCIDA"));
  OUT.print(F(" pos="));
  OUT.print(hwPulsosPinza());
  finLinea();
}

Res pinzaAbrir() {
  estadoPinza = PZ_MOVIENDO;
  ResAct a;
  Res r;
  if (PINZA_TOPE) {
    // hasta el tope mecánico de apertura, y ese punto pasa a ser el 0
    r = moverActuador(MOT_PINZA, -(long)PINZA_PULSOS_CIERRE - 400, PINZA_PWM * 3 / 4, 2000, a, true);
    if (r != RES_OK) { estadoPinza = PZ_DESCONOCIDA; return r; }
    hwCero(MOT_PINZA);
  } else {
    r = moverActuador(MOT_PINZA, 0, PINZA_PWM, 1500, a);
    if (r != RES_OK) { estadoPinza = PZ_DESCONOCIDA; return r; }
  }
  estadoPinza = PZ_ABIERTA;
  R.pinzaCerrada = 0;
  return RES_OK;
}

Res pinzaCerrar() {
  estadoPinza = PZ_MOVIENDO;
  ResAct a;
  Res r = moverActuador(MOT_PINZA, PINZA_PULSOS_CIERRE, PINZA_PWM, 1500, a);
  if (r != RES_OK) { estadoPinza = PZ_DESCONOCIDA; return r; }
  const long umbral = (PINZA_PULSOS_CIERRE + PINZA_PULSOS_CUBO) / 2;
  if (a.sinCodificador) {
    // sin codificador no se sabe si hay cubo: se supone que sí y el sensor de
    // color lo confirma (identificarYDecidir abre la pinza si no ve un cubo)
    estadoPinza = PZ_CUBO;
    hwPinzaPwm(PINZA_PWM_SOSTENER);
  } else if (a.bloqueado && a.pos > PINZA_PULSOS_CUBO / 3 && a.pos < umbral) {
    estadoPinza = PZ_CUBO;
    hwPinzaPwm(PINZA_PWM_SOSTENER);   // sigue apretando: si el cubo cae, se nota
  } else {
    estadoPinza = PZ_CERRADA;
  }
  R.pinzaCerrada = 1;
  eventoPinza();
  return RES_OK;
}

bool pinzaTieneCubo() { return estadoPinza == PZ_CUBO; }

Res brazoSubir() {
  if (!USAR_BRAZO) { R.brazoBajado = 0; return RES_OK; }
  estadoBrazo = BR_MOVIENDO;
  ResAct a;
  Res r;
  if (BRAZO_TOPE) {
    r = moverActuador(MOT_BRAZO, -(long)BRAZO_PULSOS_BAJAR - 400, BRAZO_PWM, 2500, a, true);
    if (r != RES_OK) { estadoBrazo = BR_DESCONOCIDO; return r; }
    hwCero(MOT_BRAZO);
  } else {
    r = moverActuador(MOT_BRAZO, 0, BRAZO_PWM, 2000, a);
    if (r != RES_OK) { estadoBrazo = BR_DESCONOCIDO; return r; }
  }
  hwBrazoPwm(-BRAZO_PWM_SOSTENER);
  estadoBrazo = BR_ARRIBA;
  R.brazoBajado = 0;
  return RES_OK;
}

Res brazoBajar() {
  if (!USAR_BRAZO) { R.brazoBajado = 1; return RES_OK; }
  estadoBrazo = BR_MOVIENDO;
  ResAct a;
  Res r = moverActuador(MOT_BRAZO, BRAZO_PULSOS_BAJAR, BRAZO_PWM_BAJAR, 2000, a);
  if (r != RES_OK) { estadoBrazo = BR_DESCONOCIDO; return r; }
  estadoBrazo = BR_ABAJO;   // bloqueado antes = la pinza toca el suelo: también vale
  R.brazoBajado = 1;
  return RES_OK;
}

Res referenciarActuadores() {
  Res r = brazoSubir();
  if (r == RES_OK) r = pinzaAbrir();
  evento(F("REFERENCIA"));
  OUT.print(F(" brazo=")); OUT.print(estadoBrazo);
  OUT.print(F(" pinza=")); OUT.print(estadoPinza);
  finLinea();
  return r;
}
