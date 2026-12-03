// =============================================================================
//  Simulación física del terreno ROBAFIS para ejecutar el firmware REAL en un PC
// =============================================================================
//  - Orugas con zona muerta, deslizamiento y error de calibración
//  - Codificadores, giroscopio, sigue-líneas, sensor de color, ultrasonido
//  - Pinza y brazo con topes mecánicos, cubos que se cogen, transportan y sueltan
//  - Reposición de los yacimientos, estabilidad real, degradación del rival
//  - Un ÁRBITRO que comprueba las reglas del CDC con la posición REAL del robot
//
//  Uso:  ./simular.sh autotest | partida | todo
// =============================================================================
#include "Arduino.h"
#include "EEPROM.h"
#include "Wire.h"
#include "config.h"
#include "mapa.h"
#include "hardware.h"
#include "nucleo.h"
#include <random>
#include <vector>
#include <string>

void setup();
void loop();

int TCCR1A, TCCR1B, TCCR2A, TCCR2B, TCCR3A, TCCR3B, TCCR4A, TCCR4B;
EEPROMSim EEPROM;
TwoWire Wire;
HardwareSerial Serial(0), Serial2(2), Serial3(3);

// ---------------------------------------------------------------------------
// Parámetros del mundo "real"
// ---------------------------------------------------------------------------
static const double VMAX = 28.0;            // cm/s a PWM 255
static const int ZONA_MUERTA = 35;          // PWM por debajo del cual la oruga no se mueve
static const double CM_REAL = 0.0275;       // el robot cree 0.0270: 2 % de error
static const double DESLIZ = 0.97;          // la oruga patina un poco
static const double VIA = 17.0;
static const double DERIVA_GIRO = 0.25 / 60; // °/s de deriva del giroscopio

static std::mt19937 rng(12345);
static double azar(double a, double b) { return std::uniform_real_distribution<double>(a, b)(rng); }

static uint32_t T = 0;            // ms simulados
static double X, Y, H;            // pose real (H en grados)
static int pwmR[5];               // PWM bruto por ranura 1..4
static double pulsosR[5];         // pulsos brutos por ranura
static double posPinza = 0, posBrazo = 0;   // posición FÍSICA (0 = tope abierta / tope arriba)
static double offPinza = 0, offBrazo = 0;   // el codificador cuenta desde el encendido
static double vRealI = 0, vRealD = 0;        // velocidad real de cada oruga (inercia)
static const double FACTOR_DER = 0.90;      // el motor derecho es un 10 % más débil
static const int ARRANQUE = 52;             // rozamiento estático: PWM para arrancar parado
static double giroDeriva = 0;
static bool giroscopioPresente = getenv("SIM_SIN_GIRO") == nullptr;
static double estab = 80;
static bool colapso = false;

// Ranuras reales del robot de la usuaria: 1B brazo, 2B oruga izq., 3B oruga der., 4B pinza
enum { R_BRAZO = 1, R_IZQ = 2, R_DER = 3, R_PINZA = 4 };

struct Cubo { double x, y; int tipo; bool cogido; int yacOrigen; bool fueraYac; bool vivo; };
static std::vector<Cubo> cubos;
static int tipoYac[3] = {R_ENERGIA, R_AGUA, R_MATERIAL};
static uint32_t reponerEn[3] = {0, 0, 0};
static int construidas[4] = {0, 0, 0, 0};

// ---------------------------------------------------------------------------
// Árbitro
// ---------------------------------------------------------------------------
static int infracciones = 0;
static std::vector<std::string> registro;
static void infraccion(const char* txt) {
  static std::string ultima;
  static uint32_t tUltima = 0;
  if (ultima == txt && T - tUltima < 3000) return;
  ultima = txt;
  tUltima = T;
  infracciones++;
  printf("[%7.2f s] *** INFRACCIÓN: %s (pose real %.1f, %.1f, %.0f°)\n", T / 1000.0, txt, X, Y, H);
}

static int estadoReal() { return estadoDeEstabilidad(estab); }

// ---------------------------------------------------------------------------
// Geometría auxiliar
// ---------------------------------------------------------------------------
static void delante(double d, double lat, double& px, double& py) {
  const double r = H * M_PI / 180;
  px = X + d * cos(r) - lat * sin(r);
  py = Y + d * sin(r) + lat * cos(r);
}
static bool enLinea(double x, double y) {
  if (x < 1 || x > 129 || y < 1 || y > 109) return true;
  if (fabs(y - 35) < 0.5 || fabs(y - 75) < 0.5) return true;
  auto cuadro = [&](double cx, double cy, double l) {
    const double x0 = cx - l / 2, x1 = cx + l / 2, y0 = cy - l / 2, y1 = cy + l / 2;
    bool dentroX = x > x0 - 0.5 && x < x1 + 0.5, dentroY = y > y0 - 0.5 && y < y1 + 0.5;
    return (dentroX && (fabs(y - y0) < 0.5 || fabs(y - y1) < 0.5)) || (dentroY && (fabs(x - x0) < 0.5 || fabs(x - x1) < 0.5));
  };
  for (int i = 0; i < 3; i++) if (cuadro(YAC_CX[i], 55, 20)) return true;
  for (int z = 0; z < 5; z++) {
    if (cuadro(zonaCX(z), ZONA_CY, 15)) return true;
    if (cuadro(130 - zonaCX(z), 110 - ZONA_CY, 15)) return true;
  }
  return false;
}
static bool cuboEnYac(const Cubo& c, int i) {
  return fabs(c.x - YAC_CX[i]) <= 10 + 1.25 && c.y >= 45 - 1.25 && c.y <= 65 + 1.25;
}
static bool brazoAbajo() { return posBrazo > 450; }

static void colocarCubo(int i) {
  Cubo c;
  c.x = YAC_CX[i] + azar(-8.5, 8.5);
  c.y = 55 + azar(-8.5, 8.5);
  c.tipo = tipoYac[i];
  c.cogido = false;
  c.yacOrigen = i;
  c.fueraYac = false;
  c.vivo = true;
  cubos.push_back(c);
}

// ---------------------------------------------------------------------------
// Paso de física (1 ms)
// ---------------------------------------------------------------------------
static double velOruga(int pwm) {
  if (abs(pwm) < ZONA_MUERTA) return 0;
  const double pilas = 1.0 - 0.12 * min(T / 360000.0, 1.0);   // las pilas se descargan
  return (pwm > 0 ? 1 : -1) * (abs(pwm) - ZONA_MUERTA) / double(255 - ZONA_MUERTA) * VMAX * pilas;
}

static int yacPrevio = -1;
static uint32_t tEntradaYac = 0;

static void paso() {
  const double dt = 0.001;
  // Orugas: la izquierda avanza con PWM bruto NEGATIVO (montaje en espejo)
  // Inercia (constante de tiempo 120 ms) y rozamiento estático al arrancar
  auto dinamica = [&](double& v, int pwm, double factor) {
    double obj = velOruga(pwm) * factor;
    if (fabs(v) < 0.3 && abs(pwm) < ARRANQUE) obj = 0;
    v += (obj - v) * dt / 0.12;
  };
  dinamica(vRealI, -pwmR[R_IZQ], 1.0);
  dinamica(vRealD, pwmR[R_DER], FACTOR_DER);
  const double vI = vRealI, vD = vRealD;
  pulsosR[R_IZQ] += -vI * dt / CM_REAL;
  pulsosR[R_DER] += vD * dt / CM_REAL;
  const double v = (vI + vD) / 2 * DESLIZ;
  // las orugas patinan en los giros: 15 % de media, variable (±4 %) según el suelo
  static double desliz = 0.85;
  static uint32_t tDesliz = 0;
  if (T - tDesliz > 2000) { tDesliz = T; { const double var = getenv("SIM_DESLIZ_VAR") ? atof(getenv("SIM_DESLIZ_VAR")) : 0.04; desliz = 0.85 * (1 + azar(-var, var)); } }
  const double w = (vD - vI) / VIA * desliz * 180 / M_PI;
  H += w * dt;
  X += v * dt * cos(H * M_PI / 180);
  Y += v * dt * sin(H * M_PI / 180);
  giroDeriva += DERIVA_GIRO * dt;

  // Pinza y brazo (topes mecánicos)
  auto actuador = [](int pwm, double vmax) { return abs(pwm) < 50 ? 0.0 : (pwm > 0 ? 1 : -1) * (abs(pwm) - 50) / 205.0 * vmax; };
  posBrazo = constrain(posBrazo + actuador(pwmR[R_BRAZO], 1100) * dt, 0.0, 700.0);
  pulsosR[R_BRAZO] = posBrazo - offBrazo;
  double gx, gy;
  delante(DIST_CUBO_CM, 0, gx, gy);
  Cubo* enPinza = nullptr;
  for (auto& c : cubos) if (c.vivo && c.cogido) enPinza = &c;
  double nuevaP = constrain(posPinza + actuador(pwmR[R_PINZA], 2000) * dt, 0.0, 1000.0);
  if (!enPinza && brazoAbajo() && nuevaP > 540) {
    for (auto& c : cubos) {
      // ¿cubo entre las mandíbulas? (4 cm a cada lado, 1.5 cm de profundidad)
      const double r = H * M_PI / 180;
      const double lon = (c.x - X) * cos(r) + (c.y - Y) * sin(r) - DIST_CUBO_CM;
      const double lat = -(c.x - X) * sin(r) + (c.y - Y) * cos(r);
      if (c.vivo && !c.cogido && fabs(lat) < 4.0 && lon > -1.0 && lon < 2.0) {
        c.cogido = true;
        enPinza = &c;
        // ¿se ha cogido desde fuera de un yacimiento? (CDC §3.1)
        Pose p = {(float)X, (float)Y, (float)H};
        if (c.yacOrigen >= 0 && !c.fueraYac && yacimientoTocado(p) != c.yacOrigen) infraccion("cubo cogido sin estar en el yacimiento");
        break;
      }
    }
  }
  if (enPinza && nuevaP > 560) nuevaP = 560;   // el cubo bloquea la pinza
  if (enPinza && nuevaP < 400) {               // se suelta
    enPinza->cogido = false;
    enPinza->x = gx;
    enPinza->y = gy;
    enPinza = nullptr;
  }
  posPinza = nuevaP;
  // Pinza en U abierta y bajada: un cubo que entra entre las mandíbulas es
  // empujado por el fondo de la U
  if (!enPinza && brazoAbajo() && posPinza < 400) {
    const double r = H * M_PI / 180;
    for (auto& c : cubos) {
      if (!c.vivo || c.cogido) continue;
      const double lon = (c.x - X) * cos(r) + (c.y - Y) * sin(r) - DIST_CUBO_CM;
      const double lat = -(c.x - X) * sin(r) + (c.y - Y) * cos(r);
      if (fabs(lat) < 4.0 && lon < -0.8 && lon > -4.0) {
        c.x += (-0.8 - lon) * cos(r);
        c.y += (-0.8 - lon) * sin(r);
      }
    }
  }
  pulsosR[R_PINZA] = posPinza - offPinza;
  if (enPinza) { enPinza->x = gx; enPinza->y = gy; }

  // Cubos que salen de su yacimiento: estabilidad y reposición
  for (auto& c : cubos) {
    if (!c.vivo || c.yacOrigen < 0 || c.fueraYac) continue;
    if (!cuboEnYac(c, c.yacOrigen)) {
      c.fueraYac = true;
      estab = max(0.0, estab + EFECTO_RECURSO[c.tipo]);
      reponerEn[c.yacOrigen] = T + RETRASO_REPOSICION_S[min(estadoReal(), 4)] * 1000;
    }
  }
  for (int i = 0; i < 3; i++) {
    if (reponerEn[i] && T >= reponerEn[i]) { reponerEn[i] = 0; colocarCubo(i); }
  }

  // Validación de infraestructuras por el árbitro (cada 200 ms)
  if (T % 200 == 0) {
    for (int inf = 0; inf < 4; inf++) {
      const int z = inf + 1;
      std::vector<Cubo*> dentro;
      int n[3] = {0, 0, 0};
      for (auto& c : cubos)
        if (c.vivo && !c.cogido && fabs(c.x - zonaCX(z)) <= 7.5 + 1.25 + 0.5 && fabs(c.y - ZONA_CY) <= 7.5 + 1.25 + 0.5) {
          dentro.push_back(&c);
          n[c.tipo]++;
        }
      if (n[0] >= COSTE[inf][0] && n[1] >= COSTE[inf][1] && n[2] >= COSTE[inf][2]) {
        int quitar[3] = {COSTE[inf][0], COSTE[inf][1], COSTE[inf][2]};
        for (auto* c : dentro) if (quitar[c->tipo] > 0) { quitar[c->tipo]--; c->vivo = false; }
        construidas[inf]++;
        estab = min(100.0, estab + EFECTO_INFRA[inf]);
        printf("[%7.2f s] ÁRBITRO: %s validada (estabilidad real %.0f)\n", T / 1000.0, nombreInfra(inf), estab);
      }
    }
    // degradación provocada por el rival
    estab = max(0.0, estab - 4.0 / 60 * 0.2);
    if (estab <= 0 && !colapso) { colapso = true; printf("[%7.2f s] ÁRBITRO: COLAPSO del territorio\n", T / 1000.0); }
  }

  // Reglas comprobadas con la posición real (cada 20 ms)
  if (T % 20 == 0) {
    Pose p = {(float)X, (float)Y, (float)H};
    if (huellaFueraDeLimites(p, 0.0f)) infraccion("robot sobre la línea exterior o en la colonia rival");
    int y = yacimientoTocado(p);
    if (y == -2) infraccion("robot en dos yacimientos a la vez");
    if (y != yacPrevio) { yacPrevio = y; tEntradaYac = T; }
    if (y >= 0 && T - tEntradaYac > 20000) infraccion("más de 20 s en un yacimiento");
  }
}

// Guion de órdenes del gobernador: se envía "en paralelo" al firmware, como la
// interfaz real (el latido PING sale cada 500 ms aunque el robot esté ocupado).
static const std::vector<std::pair<uint32_t, std::string>>* guionActual = nullptr;
static size_t iGuion = 0;
static uint32_t tLimite = 0;
static bool finAutomatico = true;   // enviar FIN al agotar el tiempo de una etapa
static uint32_t tPing = 0;
static bool enviarPing = true;
static void gobernador() {
  if (!guionActual) return;
  while (iGuion < guionActual->size() && T >= (*guionActual)[iGuion].first) {
    printf("[%7.2f s] >>> %s\n", T / 1000.0, (*guionActual)[iGuion].second.c_str());
    Serial3.inyectar((*guionActual)[iGuion].second);   // por el Bluetooth
    iGuion++;
  }
  if (enviarPing && T - tPing >= 500) { tPing = T; Serial3.inyectar("PING"); }
  if (finAutomatico && tLimite && T == tLimite) { printf("[%7.2f s] >>> FIN (límite de la simulación)\n", T / 1000.0); Serial3.inyectar("FIN"); }
}

uint32_t millis() {
  T++;
  paso();
  gobernador();
  return T;
}
void delay(uint32_t ms) { while (ms--) millis(); }

// ---------------------------------------------------------------------------
// Sensores
// ---------------------------------------------------------------------------
long simPulsos(int r) {
  if (r == R_BRAZO && getenv("SIM_BRAZO_SIN_COD")) return 0;   // codificador que no cuenta
  if (r == R_IZQ && getenv("SIM_COD_IZQ_AL_REVES")) return -lround(pulsosR[r]);   // montaje distinto
  return lround(pulsosR[r]);
}
void simFijarPulsos(int r, long p) {   // poner a cero cambia la referencia del codificador
  if (r == R_PINZA) offPinza = posPinza - p;
  if (r == R_BRAZO) offBrazo = posBrazo - p;
  pulsosR[r] = p;
}
static int cortesBrazo = 0;   // veces que el motor del brazo pasa a 0 (tirones)
void simPwm(int r, int pwm) {
  if (r == R_BRAZO && pwm == 0 && pwmR[r] != 0) cortesBrazo++;
  if (r >= 1 && r <= 4) pwmR[r] = pwm;
}
double simRumboGiroscopio() {
  double a = fmod(H + giroDeriva, 360.0);
  if (a > 180) a -= 360;
  if (a < -180) a += 360;
  return a;
}
bool simGiroscopioPresente() { return giroscopioPresente; }
// Robot rival simulado (caja de 20x20 cm) para la ecolocalización: SIM_RIVAL="x,y"
static bool rivalActivo = false;
static double rivalX = 0, rivalY = 0;
double simUltrasonido() {
  if (getenv("SIM_US_BLOQUEADO")) return 10;   // brazo delante del sensor
  if (!rivalActivo) return 400;
  // haz de ±12°: tres rayos desde la parte delantera del robot
  double mejor = 400;
  for (double da : {-12.0, 0.0, 12.0}) {
    const double a = (H + da) * M_PI / 180, ox = X + 10 * cos(H * M_PI / 180), oy = Y + 10 * sin(H * M_PI / 180);
    for (double t = 0; t < 200; t += 0.5) {
      const double px = ox + t * cos(a), py = oy + t * sin(a);
      if (fabs(px - rivalX) <= 10 && fabs(py - rivalY) <= 10) { mejor = min(mejor, t); break; }
    }
  }
  return mejor;
}
uint8_t simSigueLineas() {
  double ax, ay, bx, by;
  delante(DIST_LINEA_CM, 0.7, ax, ay);
  delante(DIST_LINEA_CM, -0.7, bx, by);
  return (enLinea(ax, ay) ? 0 : 2) | (enLinea(bx, by) ? 0 : 1);
}
static int ultimaClaseVista = -1;   // lo que el sensor tiene delante de verdad
void simColor(uint16_t& r, uint16_t& g, uint16_t& b, uint16_t& c) {
  static const uint16_t REF[][4] = {
    {420, 470, 400, 1300}, {900, 980, 860, 2700}, {60, 65, 60, 190},
    {120, 260, 520, 900}, {1000, 850, 260, 2100}, {800, 200, 170, 1150},
    {220, 520, 260, 1000}, {1000, 880, 300, 2200}, {1000, 450, 200, 1650}, {780, 210, 190, 1180}, {70, 75, 70, 220},
  };
  int clase;
  double sx, sy;
  delante(DIST_COLOR_CM, 0, sx, sy);
  int cubo = -1;
  for (auto& k : cubos)
    if (k.vivo && (k.cogido || (fabs(k.x - sx) < 1.5 && fabs(k.y - sy) < 1.5))) cubo = k.tipo;
  if (!brazoAbajo() && cubo < 0) clase = 0;
  else if (cubo >= 0) clase = 3 + cubo;
  else if (sx > 12.5 && sx < 27.5 && sy > 10 && sy < 25) clase = 6 + min(estadoReal(), 4);
  else if (enLinea(sx, sy)) clase = 2;
  else if (sy > 35 && sy < 75) clase = 1;
  else clase = 0;
  if (getenv("SIM_COLOR") && sx > 10 && sx < 30 && sy > 8 && sy < 27)
    printf("[%7.2f s]   sensor color en (%.1f, %.1f) brazo=%.0f -> clase %d\n", T / 1000.0, sx, sy, posBrazo, clase);
  auto ruido = [](uint16_t v) { return (uint16_t)max(0.0, v * azar(0.95, 1.05)); };
  r = ruido(REF[clase][0]); g = ruido(REF[clase][1]); b = ruido(REF[clase][2]); c = ruido(REF[clase][3]);
  if (getenv("SIM_COLOR_LEJOS")) {   // sensor a 3-4 cm: 8 veces menos luz reflejada
    r /= 8; g /= 8; b /= 8; c /= 8;
  }
  if (getenv("SIM_COLOR_SESGO")) {   // sensor real «tintado»: más rojo, mucho menos azul
    r = (uint16_t)(r * 1.30); b = (uint16_t)(b * 0.55); c = (uint16_t)(c * 1.1);
  }
  ultimaClaseVista = clase;
}

// ---------------------------------------------------------------------------
// Salida del robot: se muestran los eventos y, de vez en cuando, la telemetría
// ---------------------------------------------------------------------------
static std::string lineaSalida;
static std::vector<std::string> eventos;
static std::vector<std::string> lineasEco;
size_t HardwareSerial::write(uint8_t c) {
  if (id_ != 0) return 1;   // el mismo texto sale por los 3 puertos: se muestra una vez
  if (c != '\n') { lineaSalida += (char)c; return 1; }
  static uint32_t tTel = 0;
  if (lineaSalida.rfind("ECO ", 0) == 0) lineasEco.push_back(lineaSalida);
  if (lineaSalida.rfind("EV ", 0) == 0) {
    printf("[%7.2f s] %s\n", T / 1000.0, lineaSalida.c_str());
    eventos.push_back(lineaSalida);
  } else if (lineaSalida.rfind("TEL", 0) == 0 && getenv("SIM_TRAZA")) {
    static std::string accPrev;
    const char* a = strstr(lineaSalida.c_str(), " a=");
    std::string acc = a ? std::string(a + 3, strcspn(a + 3, " ")) : "";
    printf("[%7.2f s]   %s real(%.1f,%.1f,%.0f) brazo=%.0f pinza=%.0f\n", T / 1000.0, lineaSalida.c_str() + 4, X, Y, H, posBrazo, posPinza);
    accPrev = acc;
  } else if (lineaSalida.rfind("TEL", 0) == 0 && T - tTel >= 15000) {
    tTel = T;
    float ex = 0, ey = 0, eh = 0;
    sscanf(strstr(lineaSalida.c_str(), " x=") + 3, "%f", &ex);
    sscanf(strstr(lineaSalida.c_str(), " y=") + 3, "%f", &ey);
    sscanf(strstr(lineaSalida.c_str(), " h=") + 3, "%f", &eh);
    const double errH = fmod(eh - H + 540.0 + 3600.0, 360.0) - 180;
    printf("[%7.2f s]     pose estimada (%.1f, %.1f) / real (%.1f, %.1f) -> error %.1f cm, rumbo %+.1f° | estab real %.0f\n",
           T / 1000.0, ex, ey, X, Y, hypot(ex - X, ey - Y), errH, estab);
  }
  lineaSalida.clear();
  return 1;
}
static bool hayEvento(const char* txt) {
  for (auto& e : eventos) if (e.find(txt) != std::string::npos) return true;
  return false;
}

// ---------------------------------------------------------------------------
// Escenarios
// ---------------------------------------------------------------------------
static bool terminado(const char* finTxt) {
  return (finTxt && guionActual && iGuion >= guionActual->size() && hayEvento(finTxt)) || colapso;
}
static void ejecutar(uint32_t hasta, const std::vector<std::pair<uint32_t, std::string>>& guion, const char* finTxt) {
  guionActual = &guion;
  iGuion = 0;
  tPing = 0;
  tLimite = hasta;
  while (T < hasta && !terminado(finTxt)) loop();
  guionActual = nullptr;
}

static void reiniciarMundo(double estabInicial, bool autotest) {
  T = 0;
  cubos.clear();
  eventos.clear();
  infracciones = 0;
  for (int i = 0; i < 3; i++) reponerEn[i] = 0;
  for (int i = 0; i < 4; i++) construidas[i] = 0;
  memset(pwmR, 0, sizeof pwmR);
  memset(pulsosR, 0, sizeof pulsosR);
  // al encender, la pinza y el brazo están en una posición cualquiera
  posPinza = azar(0, 450);
  posBrazo = azar(0, 250);
  offPinza = posPinza;
  offBrazo = posBrazo;
  vRealI = vRealD = 0;
  giroDeriva = 0;
  estab = estabInicial;
  colapso = false;
  // el mantenedor coloca el robot en la marca de salida (con un poco de error)
  parametrosDefecto();
  X = POSE_INICIAL_X + azar(-0.5, 0.5);
  Y = POSE_INICIAL_Y + azar(-0.5, 0.5);
  H = 90 + azar(-1.5, 1.5);
  if (autotest) { colocarCubo(1); cubos.back().tipo = R_AGUA; tipoYac[1] = R_AGUA; }
  else for (int i = 0; i < 3; i++) colocarCubo(i);
  setup();
  if (getenv("SIM_SIN_TARJETA")) CFG.leerTarjeta = 0;   // el sensor de color no ve el suelo
  if (getenv("SIM_SIN_GIRO")) {
    CFG.giroscopio = 0;
    CFG.anchoVia = VIA / 0.85f;   // calibrado con el giro de 360° del asistente
  } else {
    CFG.giroscopio = 1;           // robot con giroscopio montado
    hwGiroCalibrar();
    reiniciarPose(POSE_INICIAL_X, POSE_INICIAL_Y, POSE_INICIAL_RUMBO);
  }
}

static int puntos() {
  const int e = min(estadoReal(), 4);
  int p = 0;
  for (int i = 0; i < 4; i++) p += construidas[i] * PUNTOS[i][e];
  return p;
}

int main(int argc, char** argv) {
  std::string modo = argc > 1 ? argv[1] : "todo";
  if (argc > 2) rng.seed(atoi(argv[2]));
  int fallos = 0;

  if (modo == "autotest" || modo == "todo") {
    printf("\n================ ESCENARIO AUTO-TEST ================\n");
    reiniciarMundo(100, true);
    ejecutar(3000 + 125000, {{1000, "CONF DUR=360 EST=-1 ESTR=EQUILIBRADA YAC=???"}, {3000, "INICIO AUTOTEST"}}, "AUTOTEST_FIN");
    bool enHabitat = false;
    for (auto& c : cubos)
      if (c.vivo && !c.cogido && fabs(c.x - zonaCX(Z_HABITAT)) <= 9.25 && fabs(c.y - ZONA_CY) <= 9.25) enHabitat = true;
    const double dur = (T - 3000) / 1000.0;
    const bool ok = hayEvento("AUTOTEST_FIN ok=1") && enHabitat && dur < 120 && infracciones == 0;
    printf("\nRESULTADO AUTO-TEST: %s  (duración %.1f s, cubo en el Hábitat: %s, infracciones: %d)\n",
           ok ? "OK" : "FALLO", dur, enHabitat ? "sí" : "no", infracciones);
    if (!ok) fallos++;
  }

  if (modo == "partida" || modo == "todo") {
    printf("\n================ ESCENARIO PARTIDA (6 min) ================\n");
    reiniciarMundo(80, false);
    ejecutar(3000 + 365000, {{1000, "CONF DUR=360 EST=80 ESTR=EQUILIBRADA YAC=???"}, {3000, "INICIO PARTIDA"},
                             {90000, "PARADA"}, {96000, "REANUDAR"}}, "EV FIN");
    int n = 0;
    for (int i = 0; i < 4; i++) n += construidas[i];
    printf("\nRESULTADO PARTIDA: %d infraestructuras (H=%d G=%d I=%d R=%d), estabilidad real %.0f (%s), "
           "prosperidad %d, infracciones %d\n",
           n, construidas[0], construidas[1], construidas[2], construidas[3], estab, nombreEstado(estadoReal()), puntos(), infracciones);
    if (n == 0 || infracciones > 0) fallos++;
  }
  if (modo == "control") {
    printf("\n================ CALIDAD DEL CONTROL ================\n");
    reiniciarMundo(80, true);
    X = 65; Y = 55; H = 90;                 // en medio del terreno, sin obstáculos
    cubos.clear();
    ejecutar(1500, {{500, "CONF DUR=360 EST=-1 ESTR=EQUILIBRADA YAC=???"}}, nullptr);
    ejecutar(T + 4000, {{T + 10, "REFERENCIAR"}}, nullptr);
    printf("referencia: pinza física %.0f -> codificador %ld (debe ser 0), brazo físico %.0f -> %ld\n",
           posPinza, simPulsos(R_PINZA), posBrazo, simPulsos(R_BRAZO));
    double peorGiro = 0, peorPivote = 0;
    const int angulos[] = {90, -90, 180, 90, -180, 45};
    for (int a : angulos) {
      const double x0 = X, y0 = Y, h0 = H;
      ejecutar(T + 4000, {{T + 10, "PRUEBA GIRAR " + std::to_string(a)}}, nullptr);
      double err = fmod(H - h0 - a + 540.0, 360.0) - 180;
      double piv = hypot(X - x0, Y - y0);
      peorGiro = max(peorGiro, fabs(err)); peorPivote = max(peorPivote, piv);
      printf("  giro %+4d°: error real %+5.1f°, el centro se desplaza %.1f cm\n", a, err, piv);
    }
    double peorDist = 0, peorLat = 0;
    for (int d : {50, -50, 50, 30}) {
      const double x0 = X, y0 = Y, h0 = H * M_PI / 180;
      ejecutar(T + 8000, {{T + 10, "PRUEBA AVANZAR " + std::to_string(d)}}, nullptr);
      const double lon = (X - x0) * cos(h0) + (Y - y0) * sin(h0);
      const double lat = -(X - x0) * sin(h0) + (Y - y0) * cos(h0);
      peorDist = max(peorDist, fabs(lon - d)); peorLat = max(peorLat, fabs(lat));
      printf("  avance %+3d cm: real %+5.1f cm, desvío lateral %.1f cm\n", d, lon, lat);
    }
    // pinza con y sin cubo
    ejecutar(T + 3000, {{T + 10, "PRUEBA BRAZO BAJAR"}}, nullptr);
    ejecutar(T + 3000, {{T + 10, "PRUEBA PINZA CERRAR"}}, nullptr);
    const bool vacia = hayEvento("PINZA estado=CERRADA");
    ejecutar(T + 3000, {{T + 10, "PRUEBA PINZA ABRIR"}}, nullptr);
    double gx, gy; delante(DIST_CUBO_CM, 0, gx, gy);
    Cubo c = {gx, gy, R_AGUA, false, -1, true, true}; cubos.push_back(c);
    ejecutar(T + 3000, {{T + 10, "PRUEBA PINZA CERRAR"}}, nullptr);
    const bool conCubo = hayEvento("PINZA estado=CUBO");
    printf("  pinza: cerrada sin cubo detectada=%s, con cubo detectado=%s\n", vacia ? "sí" : "NO", conCubo ? "sí" : "NO");
    const bool ok = peorGiro < 3 && peorPivote < 2 && peorDist < 2 && peorLat < 2 && vacia && conCubo;
    printf("\nRESULTADO CONTROL: %s (giro peor %.1f°, pivote peor %.1f cm, distancia peor %.1f cm, lateral peor %.1f cm)\n",
           ok ? "OK" : "FALLO", peorGiro, peorPivote, peorDist, peorLat);
    if (!ok) fallos++;
  }
  if (modo == "manual") {
    printf("\n================ PILOTAJE MANUAL (mando) ================\n");
    reiniciarMundo(80, true);
    X = 65; Y = 40; H = 90;
    cubos.clear();
    std::vector<std::pair<uint32_t, std::string>> g = {{500, "CONF DUR=360 EST=-1 ESTR=EQUILIBRADA YAC=???"}};
    ejecutar(4000, g, nullptr);
    // 2 s de «palanca adelante» a 15 cm/s (una orden cada 100 ms, como la interfaz)
    std::vector<std::pair<uint32_t, std::string>> adelante;
    for (uint32_t t = T + 10; t < T + 2000; t += 100) adelante.push_back({t, "MANUAL 15 0"});
    const double y0 = Y;
    ejecutar(T + 2000, adelante, nullptr);
    const double recorrido = Y - y0;
    const double yCorte = Y;   // se dejan de enviar órdenes (mando desconectado)
    ejecutar(T + 1000, {}, nullptr);
    const double deriva = Y - yCorte;
    // giro a la izquierda 1 s a 90 °/s
    std::vector<std::pair<uint32_t, std::string>> gira;
    for (uint32_t t = T + 10; t < T + 1000; t += 100) gira.push_back({t, "MANUAL 0 90"});
    const double h0 = H;
    ejecutar(T + 1500, gira, nullptr);
    const double giro = H - h0;
    // durante un partido (aquí, parado por emergencia), MANUAL debe ser rechazado
    finAutomatico = false;
    ejecutar(T + 4000, {{T + 10, "INICIO AUTOTEST"}, {T + 1500, "PARADA"}}, nullptr);
    const double xp = X, yp = Y;
    std::vector<std::pair<uint32_t, std::string>> prohibido;
    for (uint32_t t = T + 10; t < T + 1500; t += 100) prohibido.push_back({t, "MANUAL 15 0"});
    ejecutar(T + 1500, prohibido, nullptr);
    finAutomatico = true;
    const double movido = hypot(X - xp, Y - yp);
    const bool rechazado = hayEvento("RECHAZADO");
    printf("  2 s a 15 cm/s: %.1f cm (esperado ~28) | tras soltar el mando sigue %.1f cm | giro 1 s a 90°/s: %.0f° | MANUAL en partido mueve %.1f cm\n",
           recorrido, deriva, giro, movido);
    const bool ok = recorrido > 20 && recorrido < 34 && fabs(deriva) < 4 && giro > 70 && giro < 115 && movido < 0.5 && rechazado;
    printf("\nRESULTADO MANUAL: %s\n", ok ? "OK" : "FALLO");
    if (!ok) fallos++;
  }
  if (modo == "eco") {
    printf("\n================ ECOLOCALIZACIÓN: BARRIDO DE 360° ================\n");
    reiniciarMundo(80, true);
    cubos.clear();
    rivalActivo = true; rivalX = 100; rivalY = 60;   // rival a la derecha, delante
    ejecutar(3000, {{500, "CONF DUR=360 EST=-1 ESTR=EQUILIBRADA YAC=???"}, {1000, "ECO 1"}}, nullptr);
    lineasEco.clear();
    ejecutar(T + 14000, {{T + 10, "ESCANEO 360"}}, "escaneo=");
    int ecos = 0, bien = 0;
    for (auto& l : lineasEco) {
      float ex, ey, eh; int d;
      if (sscanf(l.c_str(), "ECO x=%f y=%f h=%f d=%d", &ex, &ey, &eh, &d) != 4 || d >= 200) continue;
      ecos++;
      // punto del eco = frente del robot + d en la dirección del rumbo
      const double px = ex + (10 + d) * cos(eh * M_PI / 180), py = ey + (10 + d) * sin(eh * M_PI / 180);
      // el haz mide ±12°: el eco es un ARCO a la distancia d; correcto si toca al rival
      bool toca = false;
      for (double da = -12; da <= 12 && !toca; da += 1) {
        const double qx = ex + 10 * cos(eh * M_PI / 180) + d * cos((eh + da) * M_PI / 180);
        const double qy = ey + 10 * sin(eh * M_PI / 180) + d * sin((eh + da) * M_PI / 180);
        toca = fabs(qx - rivalX) <= 13 && fabs(qy - rivalY) <= 13;
      }
      if (toca) bien++;
      if (getenv("SIM_TRAZA_ECO")) printf("    eco h=%.0f d=%d -> (%.0f, %.0f)\n", eh, d, px, py);
    }
    printf("  %zu líneas ECO, %d ecos de obstáculo, %d cuyo arco toca al robot rival (%.0f %%)\n", lineasEco.size(), ecos, bien, ecos ? 100.0 * bien / ecos : 0);
    const bool ok = lineasEco.size() > 60 && ecos >= 4 && bien >= 0.8 * ecos;
    printf("\nRESULTADO ECO: %s\n", ok ? "OK" : "FALLO");
    if (!ok) fallos++;
    rivalActivo = false;
  }
  if (modo == "colores") {
    printf("\n================ RECONOCIMIENTO DE COLORES ================\n");
    static const char* NOM[] = {"SUELO_GRIS", "SUELO_BLANCO", "NEGRO", "CUBO_AZUL", "CUBO_AMARILLO", "CUBO_ROJO"};
    auto prueba = [&](const char* titulo) {
      int bien = 0, total = 0;
      std::string detalle;
      // suelo gris (colonia) y los tres cubos en la pinza
      for (int k = -1; k < 3; k++) {
        cubos.clear();
        if (k >= 0) { double gx, gy; delante(DIST_CUBO_CM, 0, gx, gy); cubos.push_back({gx, gy, k, true, -1, true, true}); }
        eventos.clear();
        ejecutar(T + 800, {{T + 10, "COLOR"}}, nullptr);
        std::string vista = "?";
        for (auto& e : eventos) { auto i = e.find("clase="); if (e.find("EV COLOR") == 0 && i != std::string::npos) vista = e.substr(i + 6, e.find(' ', i) - i - 6); }
        const char* esperada = k < 0 ? "SUELO_GRIS" : NOM[3 + k];
        const bool ok = vista == esperada || (k < 0 && (vista == "SUELO_BLANCO"));
        bien += ok; total++;
        detalle += std::string("  ") + esperada + "→" + vista + (ok ? " ✓" : " ✗");
      }
      printf("  %s: %d/%d%s\n", titulo, bien, total, detalle.c_str());
      return bien;
    };
    reiniciarMundo(80, true);
    cubos.clear();
    X = 65; Y = 12; H = 90;   // el sensor mira el suelo gris de la colonia (lejos de las líneas)
    ejecutar(3000, {{500, "CONF DUR=360 EST=-1 ESTR=EQUILIBRADA YAC=???"}}, nullptr);
    ejecutar(T + 3000, {{T + 10, "PRUEBA BRAZO BAJAR"}}, nullptr);
    const int sinCal = prueba("sin calibrar");
    cubos.clear();
    ejecutar(T + 5000, {{T + 10, "CAL SUELO_GRIS"}}, nullptr);
    const int conGris = prueba("solo el suelo gris calibrado");
    printf("\nRESULTADO COLORES: %s (sin calibrar %d/4, con el suelo gris %d/4)\n", conGris == 4 ? "OK" : "FALLO", sinCal, conGris);
    if (conGris != 4) fallos++;
  }
  if (modo == "tirones") {
    printf("\n================ BRAZO: SUAVIDAD CON EL MANDO ================\n");
    reiniciarMundo(80, true);
    ejecutar(4000, {{500, "CONF DUR=360 EST=-1 ESTR=EQUILIBRADA YAC=???"}}, nullptr);
    const char* orden = getenv("SIM_ORDEN_BRAZO") ? getenv("SIM_ORDEN_BRAZO") : "ACTUADOR BRAZO 150";
    if (strchr(orden, '-')) ejecutar(T + 3000, {{T + 10, "PRUEBA BRAZO BAJAR"}}, nullptr);   // para poder subir
    std::vector<std::pair<uint32_t, std::string>> g;
    uint32_t t = T + 10;
    while (t < T + 2000) { g.push_back({t, orden}); t += (uint32_t)azar(90, 180); }
    cortesBrazo = 0;
    const double b0 = posBrazo;
    ejecutar(T + 2000, g, nullptr);
    const int cortes = cortesBrazo;
    const double recorrido = fabs(posBrazo - b0);
    ejecutar(T + 800, {}, nullptr);   // al soltar: debe pararse
    const bool parado = pwmR[R_BRAZO] == 0;
    printf("  2 s mantenido: %d paradas del motor, recorrido %.0f pulsos, parado al soltar: %s\n", cortes, recorrido, parado ? "sí" : "no");
    const bool ok = cortes <= 1 && recorrido > 300 && parado;
    printf("\nRESULTADO TIRONES: %s\n", ok ? "OK" : "FALLO");
    if (!ok) fallos++;
  }
  if (modo == "brazo") {
    printf("\n================ BRAZO (mando mantenido y sin codificador) ================\n");
    reiniciarMundo(80, true);
    ejecutar(4000, {{500, "CONF DUR=360 EST=-1 ESTR=EQUILIBRADA YAC=???"}}, nullptr);
    const double b0 = posBrazo;
    std::vector<std::pair<uint32_t, std::string>> baja;
    for (uint32_t t = T + 10; t < T + 1000; t += 120) baja.push_back({t, "MOVER BRAZO 150 160 S"});
    ejecutar(T + 1300, baja, nullptr);
    const double b1 = posBrazo;
    std::vector<std::pair<uint32_t, std::string>> sube;
    for (uint32_t t = T + 10; t < T + 1000; t += 120) sube.push_back({t, "MOVER BRAZO -190 160 S"});
    ejecutar(T + 1300, sube, nullptr);
    const double b2 = posBrazo;
    const bool silencio = !hayEvento("MOVIDO");
    ejecutar(T + 3000, {{T + 10, "PRUEBA BRAZO BAJAR"}}, nullptr);
    const double b3 = posBrazo;
    ejecutar(T + 3000, {{T + 10, "PRUEBA BRAZO SUBIR"}}, nullptr);
    const double b4 = posBrazo;
    printf("  mando: inicio %.0f -> bajar 1 s %.0f -> subir 1 s %.0f (sin eventos MOVIDO: %s)\n", b0, b1, b2, silencio ? "sí" : "no");
    printf("  orden completa: bajar -> %.0f, subir -> %.0f (0 = tope arriba) | aviso sin codificador: %s\n",
           b3, b4, hayEvento("brazo_sin_codificador") ? "sí" : "no");
    const bool ok = b1 > b0 + 100 && b2 < b1 - 100 && silencio && b3 > 400 && b4 < 30;
    printf("\nRESULTADO BRAZO: %s\n", ok ? "OK" : "FALLO");
    if (!ok) fallos++;
  }
  printf("\n%s\n", fallos ? "HAY FALLOS" : "TODO CORRECTO");
  return fallos ? 1 : 0;
}
