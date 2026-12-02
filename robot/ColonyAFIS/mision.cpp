#include "mision.h"
#include "config.h"
#include "hardware.h"
#include "color.h"
#include "mundo.h"

// ---------------------------------------------------------------------------
// Detección del cubo durante el barrido
// ---------------------------------------------------------------------------
static uint8_t confirmaciones = 0;
static uint8_t claseVista = C_INDEFINIDO;

static bool condCubo() {
  LecturaColor l;
  if (!hwLeerColor(l)) return false;
  uint8_t c = colorClasificar(l, MASCARA_YACIMIENTO);
  if (recursoDeClase(c) == R_NINGUNO) { confirmaciones = 0; return false; }
  if (c == claseVista) confirmaciones++;
  else { claseVista = c; confirmaciones = 1; }
  return confirmaciones >= LECTURAS_CONFIRMACION;
}

// Votación sobre varias lecturas con una máscara dada
static uint8_t leerClase(uint16_t mascara, uint8_t n) {
  uint8_t votos[N_CLASES] = {0};
  uint8_t leidas = 0;
  const uint32_t t0 = millis();
  while (leidas < n && millis() - t0 < 1500) {
    tick();
    if (g_abortar) return C_INDEFINIDO;
    LecturaColor l;
    if (!hwLeerColor(l)) continue;
    uint8_t c = colorClasificar(l, mascara);
    if (c < N_CLASES) votos[c]++;
    leidas++;
  }
  uint8_t mejor = C_INDEFINIDO, max = 0;
  for (uint8_t i = 0; i < N_CLASES; i++)
    if (votos[i] > max) { max = votos[i]; mejor = i; }
  return (max * 2 > leidas) ? mejor : C_INDEFINIDO;
}

// Sale del yacimiento en marcha atrás hasta no tocar su línea
static Res salirDeYacimiento() {
  const float frente = R.pose.y + FRENTE_SUELO_CM;
  const float objetivo = YAC_Y0 - ANCHO_LINEA - 2.5f;
  Res r = RES_OK;
  if (frente > objetivo) r = avanzar(-(frente - objetivo), PWM_LENTO, F_SALIDA | F_IGNORAR_US);
  return r;
}

// ---------------------------------------------------------------------------
// Recoger un cubo en el yacimiento "yac"
//   aceptar: máscara de recursos aceptables (bit = Recurso)
//   recogido: recurso finalmente transportado (R_NINGUNO si nada)
// ---------------------------------------------------------------------------
Res misionRecoger(int8_t yac, uint16_t aceptar, uint8_t& recogido) {
  recogido = R_NINGUNO;
  R.accion = "RECOGER";
  R.zonaObjetivo = -1;
  Res r;
  evento(F("OBJETIVO"));
  OUT.print(F(" yac="));
  OUT.print(yac);
  finLinea();

  for (uint8_t carril = 0; carril < N_CARRILES; carril++) {
    const float x = YAC_CX[yac] + CARRILES_CM[carril];
    // 1) Posicionarse en el pasillo frente al carril, mirando hacia el yacimiento
    r = porPasilloA(x);
    if (r != RES_OK) return r;
    r = girarA(90);
    if (r != RES_OK) return r;
    // 2) Acercarse hasta justo antes de la línea del yacimiento
    const float yEspera = YAC_Y0 - ANCHO_LINEA - 2.0f - FRENTE_SUELO_CM;
    if (R.pose.y < yEspera - 0.5f) {
      r = avanzar(yEspera - R.pose.y, PWM_CRUCERO);
      if (r != RES_OK) return r;
    }
    // 3) ¿Yacimiento ocupado por el otro robot? (el ultrasonido no ve los cubos)
#if USAR_ULTRASONIDO
    const uint32_t t0 = millis();
    while (distanciaObstaculo() < YAC_OCUPADO_CM) {
      if (millis() - t0 > 3000) {
        evento(F("OCUPADO"));
        OUT.print(F(" yac="));
        OUT.print(yac);
        finLinea();
        mundoYacOcupado(yac);
        return RES_OCUPADO;
      }
      if (esperar(100) != RES_OK) return RES_ABORTADO;
    }
#endif
    r = pinzaAbrir();
    if (r != RES_OK) return r;
    r = brazoBajar();
    if (r != RES_OK) return r;

    // 4) Barrido lento hacia el fondo del yacimiento buscando el color de un cubo
    confirmaciones = 0;
    claseVista = C_INDEFINIDO;
    const float yFondo = min(YAC_Y1 - 2.0f - DIST_COLOR_CM, YAC_Y1 - FRENTE_SUELO_CM);
    r = avanzar(max(0.0f, yFondo - R.pose.y), PWM_BUSQUEDA, F_IGNORAR_US, condCubo);
    if (r == RES_ABORTADO) return r;

    if (r == RES_CONDICION) {
      // 5) Identificación y captura
      if (avanzar(AVANCE_TRAS_DETECCION_CM, PWM_BUSQUEDA, F_IGNORAR_US) == RES_ABORTADO) return RES_ABORTADO;
      uint8_t clase = leerClase(MASCARA_YACIMIENTO, 5);
      uint8_t tipo = recursoDeClase(clase);
      if (tipo == R_NINGUNO) tipo = recursoDeClase(claseVista);
      evento(F("DETECTADO"));
      OUT.print(F(" tipo="));
      OUT.print(nombreRecurso(tipo));
      OUT.print(F(" yac="));
      OUT.print(yac);
      finLinea();
      mundoTipoYac(yac, tipo);

      if (tipo < N_RECURSOS && (aceptar & (1u << tipo))) {
        r = pinzaCerrar();
        if (r != RES_OK) return r;
        r = brazoSubir();          // transporte con el cubo levantado
        if (r != RES_OK) return r;
        r = salirDeYacimiento();
        if (r != RES_OK) return r;
        recogido = tipo;
        mundoRecogido(tipo, yac);   // el cubo ha salido del yacimiento
        return RES_OK;
      }
      // Cubo no útil: se deja donde está
      r = brazoSubir();
      if (r == RES_OK) r = salirDeYacimiento();
      return r == RES_OK ? RES_RECHAZADO : r;
    }

    // 6) Nada en este carril (o límite de tiempo): salir y probar el siguiente
    r = brazoSubir();
    if (r != RES_OK) return r;
    r = salirDeYacimiento();
    if (r != RES_OK) return r;
  }
  evento(F("VACIO"));
  OUT.print(F(" yac="));
  OUT.print(yac);
  finLinea();
  mundoYacVacio(yac);
  return RES_VACIO;
}

// ---------------------------------------------------------------------------
// Depositar el cubo transportado en una zona de construcción
// ---------------------------------------------------------------------------
Res misionDepositar(uint8_t zona) {
  R.accion = "DEPOSITAR";
  R.zonaObjetivo = zona;
  const uint8_t tipo = M.carga;
  evento(F("OBJETIVO"));
  OUT.print(F(" zona="));
  OUT.print(nombreZona(zona));
  OUT.print(F(" tipo="));
  OUT.print(nombreRecurso(tipo));
  finLinea();

  // Posición del cubo dentro de la zona: huecos distintos para no empujar los
  // cubos ya depositados (ver HUECOS_DX / ZONA_CUBO_Y en config.h).
  const uint8_t hueco = M.cubosEnZona[zona] % 3;
  float tx, ty;
  Res r = acercarA(zonaCX(zona) + HUECOS_DX[hueco], ZONA_CUBO_Y, DIST_CUBO_CM, zona, tx, ty);
  if (r != RES_OK) return r;
  r = brazoBajar();
  if (r != RES_OK) return r;
  r = pinzaAbrir();
  if (r != RES_OK) return r;
  mundoDepositado(zona, tipo);
  r = brazoSubir();
  if (r != RES_OK) return r;
  return volverA(tx, ty);   // marcha atrás hasta el punto de giro
}

// ---------------------------------------------------------------------------
// Ir a la zona de observación y leer la tarjeta de estado del territorio
// ---------------------------------------------------------------------------
Res misionLeerTarjeta() {
  R.accion = "OBSERVAR";
  R.zonaObjetivo = Z_OBS;
  float tx, ty;
  Res r = acercarA(zonaCX(Z_OBS), ZONA_CY, DIST_COLOR_CM, Z_OBS, tx, ty);
  if (r != RES_OK) return r;
#if TARJETA_CON_BRAZO_BAJADO
  r = brazoBajar();
  if (r != RES_OK) return r;
#endif
  if (esperar(150) != RES_OK) return RES_ABORTADO;
  uint8_t clase = leerClase(MASCARA_TARJETA, 7);
  uint8_t estado = estadoDeClase(clase);
  if (estado == T_DESCONOCIDO) {
    aviso(F("tarjeta_ilegible"));
    M.tTarjeta = millis();   // no insistir enseguida
  } else {
    mundoTarjeta(estado);
  }
  r = brazoSubir();
  if (r != RES_OK) return r;
  return volverA(tx, ty);
}

// ---------------------------------------------------------------------------
// Escenario "Partida estándar"
// ---------------------------------------------------------------------------
void ejecutarPartida() {
  while (!g_abortar && R.modo == M_MARCHA) {
    Accion a = planificar();
    Res r = RES_OK;
    switch (a.tipo) {
      case A_DEPOSITAR:
        r = misionDepositar(a.zona);
        break;
      case A_LEER_TARJETA:
        r = misionLeerTarjeta();
        break;
      case A_RECOGER: {
        uint8_t recogido;
        r = misionRecoger(a.yac, a.aceptar, recogido);
        if (r == RES_OBSTACULO) mundoYacOcupado(a.yac);
        break;
      }
      case A_ESPERAR:
        R.accion = "ESPERAR";
        if (a.yac >= 0 && fabs(R.pose.y - Y_PASILLO) < 3) {
          r = porPasilloA(YAC_CX[a.yac]);   // esperar delante del yacimiento
          if (r == RES_OK) r = girarA(90);
        }
        if (r != RES_ABORTADO) r = esperar(a.esperaMs);
        break;
      default:
        R.accion = "NADA";
        r = esperar(1000);
        break;
    }
    if (r == RES_ABORTADO) return;
    if (r == RES_OBSTACULO) {
      // Bloqueado (probablemente por el robot rival): retroceder un poco y replanificar
      avanzar(-6, PWM_LENTO, F_SALIDA | F_IGNORAR_US);
      esperar(800);
    }
  }
}

// ---------------------------------------------------------------------------
// Escenario "Auto-test" (CDC §3.1): agua del yacimiento central -> Hábitat
// ---------------------------------------------------------------------------
void ejecutarAutotest() {
  uint8_t recogido = R_NINGUNO;
  Res r = RES_VACIO;
  for (uint8_t intento = 0; intento < 2 && recogido == R_NINGUNO; intento++) {
    r = misionRecoger(1, 1u << R_AGUA, recogido);
    if (r == RES_ABORTADO) return;
  }
  if (recogido != R_AGUA) {
    evento(F("AUTOTEST_FIN"));
    OUT.print(F(" ok=0"));
    finLinea();
    finEjecucion(F("AUTOTEST_FALLIDO"));
    return;
  }
  if (misionDepositar(Z_HABITAT) != RES_OK) return;
  R.accion = "FIN";
  evento(F("AUTOTEST_FIN"));
  OUT.print(F(" ok=1 t="));
  OUT.print(msTranscurridos() / 1000.0f, 1);
  finLinea();
  finEjecucion(F("AUTOTEST_OK"));
}
