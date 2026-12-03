#include "color.h"
#include "mapa.h"
#include <EEPROM.h>

static const uint16_t MAGIA = 0xC0A6;          // referencias + máscara de clases calibradas
static const uint16_t MAGIA_ANTIGUA = 0xC0A5;   // versión anterior (sin máscara)
static uint16_t calibradas = 0;                 // bit i = clase i calibrada con el sensor real
static const int DIR_EEPROM = 0;
static const float UMBRAL_DISTANCIA = 0.32f;   // más allá: C_INDEFINIDO

// Valores por defecto aproximados (Me Color Sensor a ~1.5 cm). ¡Calibrar siempre!
static const LecturaColor DEFECTO[N_CLASES] = {
  {420, 470, 400, 1300},   // suelo gris
  {900, 980, 860, 2700},   // suelo blanco
  {60, 65, 60, 190},       // negro (línea)
  {120, 260, 520, 900},    // cubo azul
  {1000, 850, 260, 2100},  // cubo amarillo
  {800, 200, 170, 1150},   // cubo rojo
  {220, 520, 260, 1000},   // tarjeta verde
  {1000, 880, 300, 2200},  // tarjeta amarilla
  {1000, 450, 200, 1650},  // tarjeta naranja
  {780, 210, 190, 1180},   // tarjeta roja
  {70, 75, 70, 220},       // tarjeta negra
};
static LecturaColor ref[N_CLASES];   // referencias actuales (por defecto o calibradas)

// Balance de blancos: cada sensor tiene su «tinte» (el BH1745 con su LED ve más
// rojo y verde que azul). En cuanto se calibra el suelo gris (o el blanco), se
// calculan unas ganancias por canal que llevan las lecturas al espacio «neutro»
// de los valores por defecto: así también las clases aún no calibradas se
// reconocen razonablemente.
static float ganancia[4] = {1, 1, 1, 1};
static void calcularBalance() {
  int8_t base = -1;
  if (calibradas & (1u << C_SUELO_GRIS)) base = C_SUELO_GRIS;
  else if (calibradas & (1u << C_SUELO_BLANCO)) base = C_SUELO_BLANCO;
  if (base < 0) { ganancia[0] = ganancia[1] = ganancia[2] = ganancia[3] = 1; return; }
  const LecturaColor& m = ref[base];
  const LecturaColor& d = DEFECTO[base];
  ganancia[0] = m.r ? (float)d.r / m.r : 1;
  ganancia[1] = m.g ? (float)d.g / m.g : 1;
  ganancia[2] = m.b ? (float)d.b / m.b : 1;
  ganancia[3] = m.c ? (float)d.c / m.c : 1;
}


static const char* const NOMBRES[N_CLASES] = {
  "SUELO_GRIS", "SUELO_BLANCO", "NEGRO", "CUBO_AZUL", "CUBO_AMARILLO", "CUBO_ROJO",
  "TARJ_VERDE", "TARJ_AMARILLA", "TARJ_NARANJA", "TARJ_ROJA", "TARJ_NEGRA",
};

const char* nombreClase(uint8_t c) { return c < N_CLASES ? NOMBRES[c] : "INDEFINIDO"; }

uint8_t claseDeNombre(const char* s) {
  for (uint8_t i = 0; i < N_CLASES; i++)
    if (strcasecmp(s, NOMBRES[i]) == 0) return i;
  return C_INDEFINIDO;
}

void colorReferencia(uint8_t clase, LecturaColor& l) { if (clase < N_CLASES) l = ref[clase]; }

void colorIniciar() {
  memcpy(ref, DEFECTO, sizeof(ref));
  uint16_t m;
  EEPROM.get(DIR_EEPROM, m);
  if (m == MAGIA || m == MAGIA_ANTIGUA) EEPROM.get(DIR_EEPROM + 2, ref);
  if (m == MAGIA) EEPROM.get(DIR_EEPROM + 2 + sizeof(ref), calibradas);
  else if (m == MAGIA_ANTIGUA) calibradas = (1u << N_CLASES) - 1;   // se supone calibrado
  else calibradas = 0;
  calcularBalance();
}

uint16_t colorCalibradas() { return calibradas; }

static void guardar() {
  EEPROM.put(DIR_EEPROM, MAGIA);
  EEPROM.put(DIR_EEPROM + 2, ref);
  EEPROM.put(DIR_EEPROM + 2 + sizeof(ref), calibradas);
}

void colorBorrarCalibracion() {
  EEPROM.put(DIR_EEPROM, (uint16_t)0xFFFF);
}

// Descriptor: cromaticidad (r,g,b normalizados) + luminosidad logarítmica
// Descriptor en el espacio neutro: lecturas del sensor y referencias calibradas
// pasan por el balance de blancos; las referencias por defecto ya son neutras.
static void descriptor(const LecturaColor& l, float d[4], bool balancear = true) {
  const float r = l.r * (balancear ? ganancia[0] : 1), g = l.g * (balancear ? ganancia[1] : 1);
  const float b = l.b * (balancear ? ganancia[2] : 1), c = l.c * (balancear ? ganancia[3] : 1);
  const float s = r + g + b + 1.0f;
  d[0] = r / s;
  d[1] = g / s;
  d[2] = b / s;
  d[3] = log(c + r + g + b + 1.0f) / 10.0f;
}

uint8_t colorClasificar(const LecturaColor& l, uint16_t mascara, float* distancia) {
  float d[4], e[4];
  descriptor(l, d);
  // Suelo gris, suelo blanco y línea negra tienen el mismo efecto (no hay cubo):
  // confundirlos entre sí no importa.
  auto suelo = [](uint8_t c) { return c == C_SUELO_GRIS || c == C_SUELO_BLANCO || c == C_NEGRO; };
  uint8_t mejor = C_INDEFINIDO;
  float dmin = 1e9, dist[N_CLASES];
  for (uint8_t i = 0; i < N_CLASES; i++) {
    dist[i] = 1e9;
    if (!(mascara & MASCARA(i))) continue;
    descriptor(ref[i], e, (calibradas >> i) & 1);
    // la cromaticidad pesa más que la luminosidad (la iluminación varía)
    float dd = 2.0f * (sq(d[0] - e[0]) + sq(d[1] - e[1]) + sq(d[2] - e[2]));
    dist[i] = sqrt(dd) + 0.6f * fabs(d[3] - e[3]);
    if (dist[i] < dmin) { dmin = dist[i]; mejor = i; }
  }
  if (distancia) *distancia = dmin;
  if (dmin > UMBRAL_DISTANCIA) return C_INDEFINIDO;
  // Ambiguo entre dos clases que importan (p. ej. cubo rojo / suelo): mejor
  // «indefinido» (se vuelve a mirar) que una decisión al azar.
  for (uint8_t i = 0; i < N_CLASES; i++) {
    if (i == mejor || dist[i] >= 1e8 || (suelo(i) && suelo(mejor))) continue;
    if (dist[i] - dmin < 0.03f) return C_INDEFINIDO;
  }
  return mejor;
}

bool colorCalibrar(uint8_t clase, LecturaColor& media) {
  if (clase >= N_CLASES || !hwColorPresente()) return false;
  uint32_t sr = 0, sg = 0, sb = 0, sc = 0;
  uint8_t n = 0;
  const uint32_t t0 = millis();
  while (n < 20 && millis() - t0 < 4000) {
    LecturaColor l;
    if (hwLeerColor(l)) { sr += l.r; sg += l.g; sb += l.b; sc += l.c; n++; }
  }
  if (n < 5) return false;
  media = {(uint16_t)(sr / n), (uint16_t)(sg / n), (uint16_t)(sb / n), (uint16_t)(sc / n)};
  ref[clase] = media;
  calibradas |= 1u << clase;
  calcularBalance();
  guardar();
  return true;
}

uint8_t recursoDeClase(uint8_t c) {
  switch (c) {
    case C_CUBO_AZUL: return R_AGUA;
    case C_CUBO_AMARILLO: return R_ENERGIA;
    case C_CUBO_ROJO: return R_MATERIAL;
    default: return R_NINGUNO;
  }
}

uint8_t estadoDeClase(uint8_t c) {
  switch (c) {
    case C_TARJ_VERDE: return T_ESTABLE;
    case C_TARJ_AMARILLA: return T_ALERTA;
    case C_TARJ_NARANJA: return T_CRISIS;
    case C_TARJ_ROJA: return T_CRITICO;
    case C_TARJ_NEGRA: return T_COLAPSO;
    default: return T_DESCONOCIDO;
  }
}
