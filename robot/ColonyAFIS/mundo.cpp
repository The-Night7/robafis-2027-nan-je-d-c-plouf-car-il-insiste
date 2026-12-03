#include "mundo.h"
#include "config.h"
#include "nucleo.h"
#include "hardware.h"
#include "control.h"

Mundo M;
static float ultimaPuntuacion[N_INFRAS];

const char* nombreEstrategia(uint8_t e) {
  static const char* const n[] = {"EQUILIBRADA", "AGRESIVA", "ECOLOGICA", "HABITAT"};
  return e < 4 ? n[e] : "EQUILIBRADA";
}
uint8_t estrategiaDeNombre(const char* s) {
  for (uint8_t i = 0; i < 4; i++)
    if (strcasecmp(s, nombreEstrategia(i)) == 0) return i;
  return ES_EQUILIBRADA;
}

void mundoReiniciar(int16_t estabInicial, const uint8_t tipos[N_YAC], uint8_t estrategia) {
  memset(&M, 0, sizeof(M));
  for (uint8_t i = 0; i < N_YAC; i++) M.tipoYac[i] = tipos[i];
  M.estabInicial = estabInicial;
  M.estabConocida = estabInicial >= 0;
  M.estabBase = M.estabConocida ? estabInicial : 70;   // hipótesis hasta leer la tarjeta
  M.tAncla = millis();
  M.estadoTarjeta = T_DESCONOCIDO;
  M.estadoAnunciado = 0xFF;
  M.estrategia = estrategia;
  M.drenajeRival = DRENAJE_RIVAL_DEFECTO;
  if (estrategia == ES_AGRESIVA) M.drenajeRival *= 0.5f;
  if (estrategia == ES_ECOLOGICA) M.drenajeRival *= 1.5f;
  M.carga = R_NINGUNO;
  M.yacCarga = -1;
  for (uint8_t i = 0; i < N_INFRAS; i++) ultimaPuntuacion[i] = 0;
}

static float acotar(float s) { return constrain(s, 0.0f, 100.0f); }

float estabilidadEstimada() {
  float min = (millis() - M.tAncla) / 60000.0f;
  return acotar(M.estabBase - M.drenajeRival * min);
}
uint8_t estadoEstimado() {
  if (!M.estabConocida && M.tTarjeta == 0 && LEER_TARJETA) return T_DESCONOCIDO;
  return estadoDeEstabilidad(estabilidadEstimada());
}

static void reanclar(float valor) {
  M.estabBase = acotar(valor);
  M.tAncla = millis();
}

// ---------------------------------------------------------------------------
// Acontecimientos
// ---------------------------------------------------------------------------
void mundoRecogido(uint8_t recurso, int8_t yac) {
  if (recurso >= N_RECURSOS) return;
  reanclar(estabilidadEstimada() + EFECTO_RECURSO[recurso]);
  M.carga = recurso;
  M.yacCarga = yac;
  if (yac >= 0) {
    M.tipoYac[yac] = recurso;
    uint8_t est = estadoDeEstabilidad(estabilidadEstimada());
    M.libreDesde[yac] = millis() + (RETRASO_REPOSICION_S[min(est, (uint8_t)4)] + 3) * 1000UL;
  }
  M.bonusRecogida = true;
  evento(F("RECOGIDO"));
  OUT.print(F(" tipo="));
  OUT.print(nombreRecurso(recurso));
  OUT.print(F(" yac="));
  OUT.print(yac);
  OUT.print(F(" est="));
  OUT.print((int)estabilidadEstimada());
  finLinea();
}

void mundoDepositado(uint8_t zona, uint8_t recurso) {
  M.carga = R_NINGUNO;
  M.yacCarga = -1;
  if (zona == Z_OBS || zona >= N_ZONAS || recurso >= N_RECURSOS) return;
  const uint8_t inf = zona - 1;
  M.dep[inf][recurso]++;
  M.cubosEnZona[zona]++;
  M.bonusDeposito = true;
  evento(F("DEPOSITADO"));
  OUT.print(F(" zona="));
  OUT.print(nombreZona(zona));
  OUT.print(F(" tipo="));
  OUT.print(nombreRecurso(recurso));
  finLinea();

  // ¿Infraestructura completa? (el árbitro la valida y el mantenedor retira los cubos)
  while (true) {
    for (uint8_t r = 0; r < N_RECURSOS; r++)
      if (M.dep[inf][r] < COSTE[inf][r]) return;
    uint8_t usados = 0;
    for (uint8_t r = 0; r < N_RECURSOS; r++) {
      M.dep[inf][r] -= COSTE[inf][r];
      usados += COSTE[inf][r];
    }
    M.cubosEnZona[zona] = M.cubosEnZona[zona] > usados ? M.cubosEnZona[zona] - usados : 0;
    M.construidas[inf]++;
    reanclar(estabilidadEstimada() + EFECTO_INFRA[inf]);
    M.bonusConstruccion = true;
    evento(F("CONSTRUIDO"));
    OUT.print(F(" infra="));
    OUT.print(nombreInfra(inf));
    OUT.print(F(" n="));
    OUT.print(M.construidas[inf]);
    OUT.print(F(" est="));
    OUT.print((int)estabilidadEstimada());
    finLinea();
  }
}

void mundoTarjeta(uint8_t estado) {
  if (estado >= T_DESCONOCIDO) return;
  const float e = estabilidadEstimada();
  const float lo = ESTADO_MIN[estado], hi = ESTADO_MAX[estado];
  if (!M.estabConocida) {
    reanclar(estado == T_ESTABLE ? 85 : (lo + hi) / 2);
    M.estabConocida = true;
  } else if (e < lo || e > hi) {
    // un poco fuera: se ajusta al límite (con margen); muy fuera: al centro
    float corr = estado == T_COLAPSO ? 0 : constrain(e, lo + 1, hi - 1);
    if (estado != T_COLAPSO && fabs(e - corr) > 10) corr = (lo + hi) / 2;
    // Ajuste del ritmo de degradación atribuido al rival
    const float min = msTranscurridos() / 60000.0f;
    if (min > 0.5f) M.drenajeRival = constrain(M.drenajeRival + 0.5f * (e - corr) / min, 0.0f, 15.0f);
    reanclar(corr);
  }
  M.estadoTarjeta = estado;
  M.tTarjeta = millis();
  M.estadoAnunciado = estado;
  M.bonusEstado = true;
  evento(F("TERRITORIO"));
  OUT.print(F(" estado="));
  OUT.print(nombreEstado(estado));
  OUT.print(F(" fuente=TARJETA est="));
  OUT.print((int)estabilidadEstimada());
  finLinea();
}

void mundoYacVacio(int8_t yac) {
  if (yac < 0) return;
  uint8_t est = estadoDeEstabilidad(estabilidadEstimada());
  M.libreDesde[yac] = millis() + (RETRASO_REPOSICION_S[min(est, (uint8_t)4)] + 2) * 1000UL;
}
void mundoYacOcupado(int8_t yac) {
  if (yac >= 0) M.libreDesde[yac] = millis() + 6000;
}
void mundoTipoYac(int8_t yac, uint8_t recurso) {
  if (yac >= 0 && recurso < N_RECURSOS) M.tipoYac[yac] = recurso;
}
void mundoParadaEmergencia() {
  if (M.carga != R_NINGUNO) {   // el árbitro retira el cubo transportado (CDC §3.1)
    M.carga = R_NINGUNO;
    M.yacCarga = -1;
  }
}

void mundoCuboPerdido() {
  M.carga = R_NINGUNO;
  M.yacCarga = -1;
}

float puntuacionActual() {
  uint8_t e = estadoDeEstabilidad(estabilidadEstimada());
  float p = 0;
  for (uint8_t i = 0; i < N_INFRAS; i++) p += M.construidas[i] * PUNTOS[i][e];
  return p;
}

// ---------------------------------------------------------------------------
// Estrategia
// ---------------------------------------------------------------------------
// Mejor yacimiento conocido para un recurso: devuelve el índice y la espera (ms)
static int8_t mejorYac(uint8_t r, uint32_t& espera) {
  int8_t mejor = -1;
  float costeMin = 1e9;
  const uint32_t ahora = millis();
  for (uint8_t i = 0; i < N_YAC; i++) {
    if (M.tipoYac[i] != r) continue;
    uint32_t w = M.libreDesde[i] > ahora ? M.libreDesde[i] - ahora : 0;
    float c = w / 1000.0f + fabs(YAC_CX[i] - R.pose.x) / 15.0f;
    if (c < costeMin) { costeMin = c; mejor = i; espera = w; }
  }
  return mejor;
}

static int8_t yacDesconocidoMasCercano() {
  int8_t mejor = -1;
  float dmin = 1e9;
  const uint32_t ahora = millis();
  for (uint8_t i = 0; i < N_YAC; i++) {
    if (M.tipoYac[i] != R_DESCONOCIDO) continue;
    float d = fabs(YAC_CX[i] - R.pose.x) + (M.libreDesde[i] > ahora ? 100 : 0);
    if (d < dmin) { dmin = d; mejor = i; }
  }
  return mejor;
}

// Valor marginal (puntos de prosperidad al final) de completar la infraestructura
// "inf", teniendo en cuenta su efecto sobre el valor de lo ya construido.
static float valorMarginal(uint8_t inf, const uint8_t falta[N_RECURSOS], float restanteMin) {
  const float ahora = estabilidadEstimada();
  float propio = EFECTO_INFRA[inf];
  for (uint8_t r = 0; r < N_RECURSOS; r++) propio += falta[r] * EFECTO_RECURSO[r];
  // colapso inmediato provocado por nosotros: catastrófico (fin de la partida)
  if (ahora + propio <= 2) return -100;
  const float sinAccion = acotar(ahora - M.drenajeRival * restanteMin);
  const float conAccion = acotar(sinAccion + propio);
  const uint8_t eNo = estadoDeEstabilidad(max(sinAccion, 1.0f));
  const uint8_t eSi = estadoDeEstabilidad(max(conAccion, 1.0f));
  float v = PUNTOS[inf][eSi];
  for (uint8_t k = 0; k < N_INFRAS; k++) v += M.construidas[k] * ((float)PUNTOS[k][eSi] - PUNTOS[k][eNo]);
  return v;
}

static bool infraPermitida(uint8_t inf) {
  if (M.estrategia == ES_HABITAT) return inf == I_HABITAT || inf == I_GRANJA;
  return true;
}

// Calcula la puntuación (puntos/segundo) de cada infraestructura
static void evaluar(float punt[N_INFRAS], float restanteS) {
  const bool hayDesconocido = yacDesconocidoMasCercano() >= 0;
  const uint8_t est = estadoDeEstabilidad(estabilidadEstimada());
  const float retraso = RETRASO_REPOSICION_S[min(est, (uint8_t)4)];
  for (uint8_t inf = 0; inf < N_INFRAS; inf++) {
    punt[inf] = -1;
    if (!infraPermitida(inf)) continue;
    uint8_t falta[N_RECURSOS];
    uint8_t n = 0;
    float tiempo = 0;
    bool posible = true;
    for (uint8_t r = 0; r < N_RECURSOS; r++) {
      falta[r] = COSTE[inf][r] > M.dep[inf][r] ? COSTE[inf][r] - M.dep[inf][r] : 0;
      if (!falta[r]) continue;
      n += falta[r];
      uint32_t espera = 0;
      if (mejorYac(r, espera) >= 0) {
        tiempo += falta[r] * T_VIAJE_ESTIMADO_S + espera / 1000.0f +
                  (falta[r] - 1) * max(0.0f, retraso - T_VIAJE_ESTIMADO_S);
      } else if (hayDesconocido) {
        tiempo += falta[r] * T_VIAJE_ESTIMADO_S + 15;   // exploración
      } else {
        posible = false;
      }
    }
    if (!posible || n == 0 || tiempo > restanteS - 3) continue;
    float v = valorMarginal(inf, falta, restanteS / 60.0f);
    if (v <= 0) continue;
    float p = v / tiempo;
    switch (M.estrategia) {
      case ES_AGRESIVA:
        if (inf == I_INDUSTRIA) p *= 1.15f;
        break;
      case ES_ECOLOGICA:
        if (inf == I_GRANJA || inf == I_RECICLAJE) p *= 1.3f;
        if (inf == I_INDUSTRIA && estabilidadEstimada() - 12 < 51) p *= 0.4f;
        break;
      default: break;
    }
    punt[inf] = p;
  }
}

uint8_t mejorZonaPara(uint8_t r) {
  int8_t mejor = -1;
  float pm = -1e9;
  // 1) una infraestructura que todavía necesita ese recurso
  for (uint8_t inf = 0; inf < N_INFRAS; inf++) {
    if (COSTE[inf][r] > M.dep[inf][r] && infraPermitida(inf) && ultimaPuntuacion[inf] > pm) {
      pm = ultimaPuntuacion[inf];
      mejor = inf;
    }
  }
  // 2) si no, una que lo usa (servirá para la siguiente unidad)
  if (mejor < 0) {
    for (uint8_t inf = 0; inf < N_INFRAS; inf++)
      if (COSTE[inf][r] > 0 && ultimaPuntuacion[inf] > pm) { pm = ultimaPuntuacion[inf]; mejor = inf; }
  }
  if (mejor < 0) mejor = (r == R_ENERGIA) ? I_INDUSTRIA : I_HABITAT;
  return zonaDeInfra(mejor);
}

Accion planificar() {
  Accion a;
  memset(&a, 0, sizeof(a));
  a.tipo = A_NADA;
  a.yac = -1;
  const float restanteS = msRestantes() / 1000.0f;

  if (M.carga != R_NINGUNO) {
    a.tipo = A_DEPOSITAR;
    a.zona = mejorZonaPara(M.carga);
    return a;
  }

  // Lectura de la tarjeta de estado: al principio y después periódicamente
  const float e = estabilidadEstimada();
  bool cercaUmbral = false;
  for (uint8_t i = 0; i < 4; i++)
    if (fabs(e - (ESTADO_MIN[i] - 0.5f)) < 4) cercaUmbral = true;
  const float desde = (millis() - M.tTarjeta) / 1000.0f;
  if (LEER_TARJETA && restanteS > 25 && (M.tTarjeta == 0 || desde > PERIODO_TARJETA_S || (cercaUmbral && desde > 60))) {
    a.tipo = A_LEER_TARJETA;
    return a;
  }

  float punt[N_INFRAS];
  evaluar(punt, restanteS);
  int8_t mejor = -1;
  for (uint8_t i = 0; i < N_INFRAS; i++) {
    ultimaPuntuacion[i] = punt[i];
    if (punt[i] > 0 && (mejor < 0 || punt[i] > punt[mejor])) mejor = i;
  }
  if (mejor < 0) {
    a.tipo = A_ESPERAR;
    a.esperaMs = 2000;
    return a;
  }

  // Recursos aceptables: los que necesita alguna infraestructura interesante
  uint16_t aceptar = 0;
  for (uint8_t i = 0; i < N_INFRAS; i++) {
    if (punt[i] <= 0) continue;
    for (uint8_t r = 0; r < N_RECURSOS; r++)
      if (COSTE[i][r] > M.dep[i][r]) aceptar |= 1u << r;
  }

  // Recurso que falta para la infraestructura elegida, el más rápido de obtener
  int8_t yacElegido = -1;
  uint8_t rElegido = R_DESCONOCIDO;
  uint32_t esperaElegida = 0;
  bool falta_desconocido = false;
  for (uint8_t r = 0; r < N_RECURSOS; r++) {
    if (COSTE[mejor][r] <= M.dep[mejor][r]) continue;
    uint32_t espera = 0;
    int8_t y = mejorYac(r, espera);
    if (y < 0) { falta_desconocido = true; continue; }
    if (yacElegido < 0 || espera < esperaElegida) { yacElegido = y; rElegido = r; esperaElegida = espera; }
  }
  if (yacElegido < 0 || (falta_desconocido && esperaElegida > 0)) {
    int8_t y = yacDesconocidoMasCercano();
    if (y >= 0) {
      a.tipo = A_RECOGER;
      a.yac = y;
      a.recurso = R_DESCONOCIDO;
      a.aceptar = aceptar;
      return a;
    }
  }
  if (yacElegido < 0) {
    a.tipo = A_ESPERAR;
    a.esperaMs = 2000;
    return a;
  }
  if (esperaElegida > 0) {
    a.tipo = A_ESPERAR;
    a.yac = yacElegido;
    a.esperaMs = min(esperaElegida, (uint32_t)3000);
    return a;
  }
  a.tipo = A_RECOGER;
  a.yac = yacElegido;
  a.recurso = rElegido;
  a.aceptar = aceptar | (1u << rElegido);
  return a;
}

// ---------------------------------------------------------------------------
// Telemetría (una línea compacta cada PERIODO_TELEMETRIA_MS)
// ---------------------------------------------------------------------------
static const char* nombreModo(uint8_t m) {
  static const char* const n[] = {"REPOSO", "MARCHA", "PARADA", "FIN"};
  return m < 4 ? n[m] : "?";
}

void telemetriaEnviar() {
  static uint32_t t = 0;
  if (millis() - t < PERIODO_TELEMETRIA_MS) return;
  t = millis();

  // Anuncio del cambio de estado estimado del territorio
  uint8_t est = estadoEstimado();
  if (R.modo == M_MARCHA && R.escenario == E_PARTIDA && est != T_DESCONOCIDO && est != M.estadoAnunciado) {
    M.estadoAnunciado = est;
    evento(F("TERRITORIO"));
    OUT.print(F(" estado="));
    OUT.print(nombreEstado(est));
    OUT.print(F(" fuente=ESTIMACION est="));
    OUT.print((int)estabilidadEstimada());
    finLinea();
  }

  OUT.print(F("TEL t="));
  OUT.print(msTranscurridos() / 1000);
  OUT.print(F(" r="));
  OUT.print(msRestantes() / 1000);
  OUT.print(F(" m="));
  OUT.print(nombreModo(R.modo));
  OUT.print(F(" p="));
  OUT.print(R.pausaEnlace ? 1 : 0);
  OUT.print(F(" x="));
  OUT.print(R.pose.x, 1);
  OUT.print(F(" y="));
  OUT.print(R.pose.y, 1);
  OUT.print(F(" h="));
  float h = fmod(R.pose.h, 360.0f);
  if (h < 0) h += 360;
  OUT.print((int)h);
  OUT.print(F(" est="));
  OUT.print((int)estabilidadEstimada());
  OUT.print(F(" te="));
  OUT.print(nombreEstado(est));
  OUT.print(F(" c="));
  OUT.print(nombreRecurso(M.carga));
  OUT.print(F(" z="));
  OUT.print(R.zonaObjetivo >= 0 ? nombreZona(R.zonaObjetivo) : "NINGUNA");
  OUT.print(F(" a="));
  OUT.print(R.accion);
  OUT.print(F(" yac="));
  for (uint8_t i = 0; i < N_YAC; i++) {
    const uint8_t ty = M.tipoYac[i];
    OUT.print(ty == R_AGUA ? 'A' : ty == R_ENERGIA ? 'E' : ty == R_MATERIAL ? 'M' : '?');
  }
  OUT.print(F(" inf="));
  for (uint8_t i = 0; i < N_INFRAS; i++) { if (i) OUT.print(','); OUT.print(M.construidas[i]); }
  OUT.print(F(" dep="));
  for (uint8_t i = 0; i < N_INFRAS; i++) {
    if (i) OUT.print('/');
    for (uint8_t r = 0; r < N_RECURSOS; r++) { if (r) OUT.print('.'); OUT.print(M.dep[i][r]); }
  }
  OUT.print(F(" pts="));
  OUT.print((int)puntuacionActual());
  OUT.print(F(" us="));
  OUT.print((int)min(hwDistanciaUS(), 999.0f));
  OUT.print(F(" lin="));
  OUT.print(hwLinea());
  OUT.print(F(" ty="));
  OUT.print(msEnYacimiento() / 1000);
  OUT.print(F(" pz="));
  OUT.print(estadoPinza);
  OUT.print(F(" pp="));
  OUT.print(hwPulsosPinza());
  OUT.print(F(" br="));
  OUT.print(estadoBrazo);
  OUT.print(F(" bp="));
  OUT.print(hwPulsosBrazo());
  finLinea();
}
