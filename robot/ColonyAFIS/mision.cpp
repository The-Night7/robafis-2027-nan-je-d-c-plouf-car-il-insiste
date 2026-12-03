#include "mision.h"
#include "config.h"
#include "hardware.h"
#include "color.h"
#include "mundo.h"
#include "control.h"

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
  if (frente > objetivo) r = avanzar(-(frente - objetivo), VEL_CRUCERO, F_SALIDA | F_IGNORAR_US);
  return r;
}

// ---------------------------------------------------------------------------
// Desfases laterales de los carriles: 0, -p, +p, -2p, +2p... hasta cubrir el
// yacimiento entero (centros de cubo posibles: ±8.75 cm)
static uint8_t calcularCarriles(float c[5]) {
  const float paso = max(2.0f, 2 * PINZA_MEDIO_ANCHO - 0.5f);
  uint8_t n = 0;
  c[n++] = 0;
  for (float d = paso; n < 5; d += paso) {
    c[n++] = -min(d, 8.75f - PINZA_MEDIO_ANCHO + 1.0f);
    c[n++] = min(d, 8.75f - PINZA_MEDIO_ANCHO + 1.0f);
    if (d + PINZA_MEDIO_ANCHO >= 8.75f) break;
  }
  return n;
}

// Identifica el cubo que hay en la pinza y decide si se queda con él
static Res identificarYDecidir(int8_t yac, uint16_t aceptar, uint8_t& recogido) {
  uint8_t clase = leerClase(MASCARA_YACIMIENTO, 4);
  uint8_t tipo = recursoDeClase(clase);
  if (tipo == R_NINGUNO) tipo = recursoDeClase(claseVista);
  evento(F("DETECTADO"));
  OUT.print(F(" tipo="));
  OUT.print(nombreRecurso(tipo));
  OUT.print(F(" yac="));
  OUT.print(yac);
  finLinea();
  mundoTipoYac(yac, tipo);
  Res r;
  if (tipo < N_RECURSOS && (aceptar & (1u << tipo))) {
    r = brazoSubir();          // transporte con el cubo levantado
    if (r != RES_OK) return r;
    r = salirDeYacimiento();
    if (r != RES_OK) return r;
    recogido = tipo;
    mundoRecogido(tipo, yac);   // el cubo ha salido del yacimiento
    return RES_OK;
  }
  // Cubo no útil (o color ilegible): se deja donde está
  r = pinzaAbrir();
  if (r == RES_OK) r = brazoSubir();
  if (r == RES_OK) r = salirDeYacimiento();
  return r == RES_OK ? RES_RECHAZADO : r;
}

// ---------------------------------------------------------------------------
// Recoger un cubo en el yacimiento "yac"
//   Búsqueda: en cada carril, la pinza abierta y bajada avanza por pasos y se
//   cierra en cada paso. Si se bloquea antes del final (codificador), hay un
//   cubo dentro: el sensor de color lo identifica. El sensor de color vigila
//   además durante el avance para cerrar en cuanto ve un cubo.
//   aceptar: máscara de recursos aceptables (bit = Recurso)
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

  float carriles[5];
  const uint8_t nCarriles = calcularCarriles(carriles);
  // punto más profundo para el centro de la pinza (cubo totalmente dentro)
  const float gUltima = YAC_Y1 - 1.25f;
  const float yEspera = YAC_Y0 - ANCHO_LINEA - 2.0f - FRENTE_SUELO_CM;

  for (uint8_t carril = 0; carril < nCarriles; carril++) {
    const float x = YAC_CX[yac] + carriles[carril];
    // 1) Frente al carril, mirando al yacimiento. Entre carriles el robot no
    //    vuelve al pasillo: se desplaza justo delante de la línea del yacimiento
    //    (los giros solo barren la mitad superior, lejos de las zonas).
    if (carril == 0) {
      r = porPasilloA(x);
      if (r != RES_OK) return r;
    } else if (fabs(R.pose.x - x) > 1.0f) {
      r = girarA(x > R.pose.x ? 0 : 180);
      if (r != RES_OK) return r;
      r = avanzar(fabs(x - R.pose.x), VEL_LENTA, F_IGNORAR_US);
      if (r != RES_OK) return r;
    }
    r = girarA(90);
    if (r != RES_OK) return r;
    // 1b) Recalibración: el sigue-líneas se coloca justo antes de la línea de la
    //     colonia y la cruza al avanzar -> rumbo e y corregidos antes de entrar.
    if (carril == 0) {
      const float yAntes = LINEA_COLONIA_Y - ANCHO_LINEA - 1.5f - DIST_LINEA_CM;
      if (R.pose.y > yAntes) {
        r = avanzar(-(R.pose.y - yAntes), VEL_LENTA, F_SALIDA | F_IGNORAR_US);
        if (r != RES_OK) return r;
      }
    }
    // 2) Acercarse hasta justo antes de la línea del yacimiento
    if (R.pose.y < yEspera - 0.5f) {
      r = avanzar(yEspera - R.pose.y, VEL_CRUCERO);
      if (r != RES_OK) return r;
    }
    // 3) ¿Yacimiento ocupado por el otro robot? (el ultrasonido no ve los cubos)
    if (USAR_ULTRASONIDO) {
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
    }
    if (R.pinzaCerrada) { r = pinzaAbrir(); if (r != RES_OK) return r; }
    if (!R.brazoBajado) { r = brazoBajar(); if (r != RES_OK) return r; }

    // 4) Una sola pasada con la pinza abierta: un cubo que entra entre las
    //    mandíbulas es empujado por el fondo de la U. Se para en cuanto el sensor
    //    de color lo ve, o al fondo del yacimiento.
    confirmaciones = 0;
    claseVista = C_INDEFINIDO;
    const float yFin = min(gUltima - DIST_CUBO_CM, YAC_Y1 - FRENTE_SUELO_CM);
    r = avanzar(max(0.0f, yFin - R.pose.y), VEL_BUSQUEDA, F_IGNORAR_US, condCubo);
    if (r == RES_ABORTADO) return r;
    if (r == RES_CONDICION) {
      r = avanzar(AVANCE_TRAS_DETECCION_CM, VEL_BUSQUEDA, F_IGNORAR_US);
      if (r == RES_ABORTADO) return r;
    }
    // 5) Cerrar solo si el robot está de verdad en el yacimiento (CDC §3.1)
    if (yacimientoTocado(R.pose) == yac) {
      r = pinzaCerrar();
      if (r != RES_OK) return r;
      if (pinzaTieneCubo()) return identificarYDecidir(yac, aceptar, recogido);
      r = pinzaAbrir();
      if (r != RES_OK) return r;
    }
    // 6) Nada en este carril: salir (pinza abierta y bajada) y probar el siguiente
    r = salirDeYacimiento();
    if (r != RES_OK) return r;
  }
  r = brazoSubir();
  if (r != RES_OK) return r;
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
// Lee la tarjeta aceptando también suelo/línea, para reconocer una mala posición
static uint8_t leerTarjetaAqui() {
  uint8_t c = leerClase(MASCARA_TARJETA | MASCARA(C_SUELO_GRIS) | MASCARA(C_SUELO_BLANCO) | MASCARA(C_NEGRO), 5);
  return estadoDeClase(c);   // T_DESCONOCIDO si es suelo, línea o ilegible
}

Res misionLeerTarjeta() {
  R.accion = "OBSERVAR";
  R.zonaObjetivo = Z_OBS;
  float tx, ty;
  Res r = acercarA(zonaCX(Z_OBS), ZONA_CY, DIST_COLOR_CM, Z_OBS, tx, ty);
  if (r != RES_OK) return r;
  if (TARJETA_CON_BRAZO_BAJADO) {
    r = brazoBajar();
    if (r != RES_OK) return r;
  }
  if (esperar(100) != RES_OK) return RES_ABORTADO;

  // Hasta 3 lecturas en posiciones ligeramente distintas (la tarjeta mide 15 cm)
  static const float AJUSTE[3] = {0.0f, 3.0f, -6.0f};
  uint8_t estado = T_DESCONOCIDO, previo = T_DESCONOCIDO;
  for (uint8_t k = 0; k < 3; k++) {
    if (AJUSTE[k] != 0) {
      r = avanzar(AJUSTE[k], VEL_LENTA, F_IGNORAR_US | (AJUSTE[k] < 0 ? F_SALIDA : 0));
      if (r != RES_OK) return r;
    }
    const uint8_t e = leerTarjetaAqui();
    if (e == T_DESCONOCIDO) continue;
    // Plausibilidad: un salto de 2 estados o más respecto a la estimación
    // (o un colapso) debe confirmarse con una segunda lectura.
    const uint8_t est = estadoEstimado();
    const bool raro = e == T_COLAPSO || (est != T_DESCONOCIDO && abs((int)e - (int)est) >= 2);
    if (!raro || e == previo) { estado = e; break; }
    previo = e;
  }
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
      avanzar(-6, VEL_LENTA, F_SALIDA | F_IGNORAR_US);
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
