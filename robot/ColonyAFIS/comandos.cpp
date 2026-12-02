// =============================================================================
//  Protocolo de texto con la interfaz del gobernador (una orden por línea)
// =============================================================================
//  Antes del inicio (modo REPOSO o FIN):
//    CONF DUR=<s> EST=<0..100|-1> ESTR=<EQUILIBRADA|AGRESIVA|ECOLOGICA|HABITAT> YAC=<AEM?>
//    INICIO PARTIDA | INICIO AUTOTEST
//    ESTADO | COLOR | REFS | CAL <CLASE> | BORRAR_CAL
//    PRUEBA AVANZAR <cm> | PRUEBA GIRAR <grados> | PRUEBA PINZA ABRIR|CERRAR
//    PRUEBA BRAZO SUBIR|BAJAR | PRUEBA GIROSCOPIO
//  Durante la ejecución (las ÚNICAS órdenes aceptadas, CDC §3.1):
//    PARADA                  parada de emergencia
//    REANUDAR [COLONIA]      reanudación (COLONIA = el mantenedor lo ha recolocado
//                            en la marca de salida de la colonia)
//    FIN                     el gobernador detiene la ejecución
//  En cualquier momento: PING (latido del enlace Bluetooth)
// =============================================================================
#include "comandos.h"
#include "config.h"
#include "nucleo.h"
#include "hardware.h"
#include "color.h"
#include "mundo.h"

Pendiente P;

static struct {
  uint16_t duracionS = DURACION_DEFECTO_S;
  int16_t estab = -1;
  uint8_t estrategia = ES_EQUILIBRADA;
  uint8_t yac[N_YAC] = {R_DESCONOCIDO, R_DESCONOCIDO, R_DESCONOCIDO};
} conf;

static void respuesta(const __FlashStringHelper* tipo, const __FlashStringHelper* txt) {
  evento(tipo);
  if (txt) { OUT.print(F(" txt=")); OUT.print(txt); }
  finLinea();
}

static bool antesDelInicio() { return R.modo == M_REPOSO || R.modo == M_FIN; }

static void imprimirConf() {
  OUT.print(F(" dur="));
  OUT.print(conf.duracionS);
  OUT.print(F(" est="));
  OUT.print(conf.estab);
  OUT.print(F(" estr="));
  OUT.print(nombreEstrategia(conf.estrategia));
  OUT.print(F(" yac="));
  for (uint8_t i = 0; i < N_YAC; i++) {
    const uint8_t t = conf.yac[i];
    OUT.print(t == R_AGUA ? 'A' : t == R_ENERGIA ? 'E' : t == R_MATERIAL ? 'M' : '?');
  }
}

static void ordenConf(char* args) {
  if (!antesDelInicio()) { respuesta(F("CONF_ERR"), F("partida_en_curso")); return; }
  for (char* tok = strtok(args, " "); tok; tok = strtok(nullptr, " ")) {
    char* eq = strchr(tok, '=');
    if (!eq) continue;
    *eq = 0;
    const char* v = eq + 1;
    if (!strcasecmp(tok, "DUR")) conf.duracionS = constrain(atoi(v), 30, 1200);
    else if (!strcasecmp(tok, "EST")) conf.estab = constrain(atoi(v), -1, 100);
    else if (!strcasecmp(tok, "ESTR")) conf.estrategia = estrategiaDeNombre(v);
    else if (!strcasecmp(tok, "YAC")) {
      for (uint8_t i = 0; i < N_YAC; i++) conf.yac[i] = v[i] ? recursoDeLetra(v[i]) : R_DESCONOCIDO;
    }
  }
  // El robot está inmóvil en su colonia: buen momento para calibrar el giroscopio
  hwGiroCalibrar();
  evento(F("CONF_OK"));
  imprimirConf();
  OUT.print(F(" giro="));
  OUT.print(hwGiroPresente() ? 1 : 0);
  finLinea();
}

static void ordenEstado() {
  evento(F("ESTADO"));
  imprimirConf();
  OUT.print(F(" giro="));
  OUT.print(hwGiroPresente() ? 1 : 0);
  OUT.print(F(" color="));
  OUT.print(hwColorPresente() ? 1 : 0);
  OUT.print(F(" version=1.0"));
  finLinea();
}

static void ordenColor() {
  LecturaColor l;
  const uint32_t t0 = millis();
  while (!hwLeerColor(l)) if (millis() - t0 > 500) { respuesta(F("COLOR_ERR"), F("sin_sensor")); return; }
  float d;
  uint8_t c = colorClasificar(l, 0xFFFF, &d);
  evento(F("COLOR"));
  OUT.print(F(" r=")); OUT.print(l.r);
  OUT.print(F(" g=")); OUT.print(l.g);
  OUT.print(F(" b=")); OUT.print(l.b);
  OUT.print(F(" c=")); OUT.print(l.c);
  OUT.print(F(" clase=")); OUT.print(nombreClase(c));
  OUT.print(F(" d=")); OUT.print(d, 3);
  finLinea();
}

static void ordenRefs() {
  for (uint8_t i = 0; i < N_CLASES; i++) {
    LecturaColor l;
    colorReferencia(i, l);
    evento(F("REF"));
    OUT.print(F(" clase=")); OUT.print(nombreClase(i));
    OUT.print(F(" r=")); OUT.print(l.r);
    OUT.print(F(" g=")); OUT.print(l.g);
    OUT.print(F(" b=")); OUT.print(l.b);
    OUT.print(F(" c=")); OUT.print(l.c);
    finLinea();
  }
}

static void ordenCal(const char* nombre) {
  uint8_t c = claseDeNombre(nombre);
  if (c == C_INDEFINIDO) { respuesta(F("CAL_ERR"), F("clase_desconocida")); return; }
  LecturaColor m;
  if (!colorCalibrar(c, m)) { respuesta(F("CAL_ERR"), F("sin_sensor")); return; }
  evento(F("CAL"));
  OUT.print(F(" clase=")); OUT.print(nombreClase(c));
  OUT.print(F(" r=")); OUT.print(m.r);
  OUT.print(F(" g=")); OUT.print(m.g);
  OUT.print(F(" b=")); OUT.print(m.b);
  OUT.print(F(" c=")); OUT.print(m.c);
  finLinea();
}

static void procesar(char* linea) {
  marcarEnlace();
  // mayúsculas para la palabra clave
  char* orden = strtok(linea, " \r\n");
  if (!orden) return;
  char* resto = strtok(nullptr, "\r\n");
  if (!resto) resto = (char*)"";
  for (char* p = orden; *p; p++) *p = toupper(*p);

  if (!strcmp(orden, "PING")) return;
  if (!strcmp(orden, "PARADA")) {
    if (R.modo == M_MARCHA || R.escenario == E_PRUEBA) paradaEmergencia(F("GOBERNADOR"));
    else respuesta(F("PARADA"), F("ya_detenido"));
    return;
  }
  if (!strcmp(orden, "REANUDAR")) {
    if (R.modo != M_PARADA) { respuesta(F("REANUDAR_ERR"), F("no_en_parada")); return; }
    P.reanudar = true;
    P.reanudarColonia = strncasecmp(resto, "COLONIA", 7) == 0;
    return;
  }
  if (!strcmp(orden, "FIN")) {
    hwParar();
    hwPinzaPwm(0);
    hwBrazoPwm(0);
    g_abortar = true;
    R.modo = M_REPOSO;
    R.escenario = E_NINGUNO;
    R.accion = "REPOSO";
    respuesta(F("FIN"), F("gobernador"));
    return;
  }
  // ---- A partir de aquí: solo antes del inicio --------------------------------
  if (!antesDelInicio()) { respuesta(F("RECHAZADO"), F("solo_parada_reanudar_fin")); return; }
  if (!strcmp(orden, "CONF")) ordenConf(resto);
  else if (!strcmp(orden, "INICIO")) {
    if (!strncasecmp(resto, "AUTOTEST", 8)) P.inicio = E_AUTOTEST;
    else P.inicio = E_PARTIDA;
  }
  else if (!strcmp(orden, "ESTADO")) ordenEstado();
  else if (!strcmp(orden, "COLOR")) ordenColor();
  else if (!strcmp(orden, "REFS")) ordenRefs();
  else if (!strcmp(orden, "CAL")) ordenCal(resto);
  else if (!strcmp(orden, "BORRAR_CAL")) { colorBorrarCalibracion(); respuesta(F("CAL_BORRADA"), F("reiniciar_robot")); }
  else if (!strcmp(orden, "PRUEBA")) {
    char* tipo = strtok(resto, " ");
    char* arg = strtok(nullptr, " ");
    if (!tipo) return;
    for (char* p = tipo; *p; p++) *p = toupper(*p);
    P.prueba = 0;
    if (!strcmp(tipo, "AVANZAR")) P.prueba = 1;
    else if (!strcmp(tipo, "GIRAR")) P.prueba = 2;
    else if (!strcmp(tipo, "PINZA")) P.prueba = 3;
    else if (!strcmp(tipo, "GIROSCOPIO")) P.prueba = 4;
    else if (!strcmp(tipo, "BRAZO")) P.prueba = 5;
    if (!P.prueba) { respuesta(F("PRUEBA_ERR"), F("desconocida")); return; }
    P.arg = arg ? atof(arg) : 0;
    if (P.prueba == 3) P.arg = (arg && toupper(arg[0]) == 'C') ? 1 : 0;
    if (P.prueba == 5) P.arg = (arg && toupper(arg[0]) == 'B') ? 1 : 0;
  }
  else respuesta(F("ERROR"), F("orden_desconocida"));
}

// Un búfer por puerto (USB, Bluetooth en Serial2 y Serial3)
static char buf[3][96];
static uint8_t lon[3] = {0, 0, 0};

static void leerPuerto(Stream& s, uint8_t i) {
  while (s.available()) {
    char c = s.read();
    if (c == '\n' || c == '\r') {
      if (lon[i]) {
        buf[i][lon[i]] = 0;
        procesar(buf[i]);
        lon[i] = 0;
      }
    } else if (lon[i] < sizeof(buf[i]) - 1) {
      buf[i][lon[i]++] = c;
    }
  }
}

void comandosLeer() {
  leerPuerto(Serial, 0);
#if USAR_SERIAL2
  leerPuerto(Serial2, 1);
#endif
  leerPuerto(Serial3, 2);
}

void comandosIniciarEscenario(uint8_t escenario) {
  mundoReiniciar(escenario == E_PARTIDA ? conf.estab : 100, conf.yac, conf.estrategia);
  if (escenario == E_AUTOTEST) {   // CDC: estabilidad 100, tarjeta verde, agua en el centro
    M.estabConocida = true;
    M.tipoYac[1] = R_AGUA;
  }
  reiniciarPose(POSE_INICIAL_X, POSE_INICIAL_Y, POSE_INICIAL_RUMBO);
  R.tInicio = millis();
  if (!R.tInicio) R.tInicio = 1;
  R.duracionMs = escenario == E_PARTIDA ? (uint32_t)conf.duracionS * 1000UL : 120000UL;
  R.escenario = (Escenario)escenario;
  R.modo = M_MARCHA;
  R.pausaEnlace = false;
  R.yacActual = -1;
  R.zonaObjetivo = -1;
  g_abortar = false;
  marcarEnlace();
  evento(F("INICIO"));
  OUT.print(F(" escenario="));
  OUT.print(escenario == E_PARTIDA ? F("PARTIDA") : F("AUTOTEST"));
  imprimirConf();
  finLinea();
}
