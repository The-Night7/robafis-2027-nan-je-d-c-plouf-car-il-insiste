// =============================================================================
//  Protocolo de texto con la interfaz del gobernador (una orden por línea)
// =============================================================================
//  Antes del inicio (modo REPOSO o FIN):
//    CONF DUR=<s> EST=<0..100|-1> ESTR=<EQUILIBRADA|AGRESIVA|ECOLOGICA|HABITAT> YAC=<AEM?>
//    INICIO PARTIDA | INICIO AUTOTEST
//    ESTADO | COLOR | REFS | CAL <CLASE> | BORRAR_CAL
//    PRUEBA AVANZAR <cm> | PRUEBA GIRAR <grados> | PRUEBA PINZA ABRIR|CERRAR
//    PRUEBA BRAZO SUBIR|BAJAR | PRUEBA GIROSCOPIO
//  Puesta a punto (antes del inicio):
//    PARAM                        lista todos los parámetros (EV PARAM n=... v=...)
//    PARAM nombre=valor ...       modifica y GUARDA en la EEPROM
//    PARAM_DEFECTO                vuelve a los valores de config.h (y guarda)
//    SENSORES 1|0                 flujo de lecturas en vivo (líneas SEN)
//    MOVER IZQ|DER|PINZA|BRAZO <pwm> <ms>   movimiento manual de un motor
//    CERO PINZA|BRAZO             la posición actual pasa a ser 0 (abierta / arriba)
//    AUTO GIRO                    giro corto para detectar el signo del giroscopio
//    AUTO MOTORES                 mide el modelo de cada oruga (el robot avanza ~30 cm)
//    REFERENCIAR                  brazo arriba y pinza abierta contra sus topes (posición 0)
//    ECO 1|0                      flujo de ecolocalización (también en partido)
//    ESCANEO <grados>             barrido: el robot gira despacio midiendo con el ultrasonido
//    MANUAL <v cm/s> <w °/s>      pilotaje con mando (repetir cada <300 ms, si no se para)
//    ACTUADOR PINZA|BRAZO <pwm>   pinza / brazo con el mando (repetir cada <350 ms; + = cerrar / bajar)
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
#include "control.h"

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
  // (las referencias de la pinza y del brazo se toman en el bucle principal)
  hwGiroCalibrar();
  reiniciarSesgoGiro();
  P.prueba = 9;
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
  OUT.print(F(" ajustes="));
  OUT.print(parametrosGuardados ? 1 : 0);
  OUT.print(F(" colores="));
  OUT.print(colorCalibradas());
  OUT.print(F(" tarjeta="));
  OUT.print(LEER_TARJETA ? 1 : 0);
  OUT.print(F(" version=1.0"));
  finLinea();
}

static void ordenColor() {
  LecturaColor l;
  const uint32_t t0 = millis();
  while (!hwLeerColor(l)) if (millis() - t0 > 500) { respuesta(F("COLOR_ERR"), F("sin_sensor")); return; }
  // Como en los partidos: en un yacimiento se compara con suelo y cubos, en la
  // zona de observación solo con las tarjetas (cubo amarillo y tarjeta amarilla
  // son casi iguales: mezclarlas no tiene sentido)
  float d, dt;
  uint8_t c = colorClasificar(l, MASCARA_YACIMIENTO, &d);
  uint8_t ct = colorClasificar(l, MASCARA_TARJETA, &dt);
  evento(F("COLOR"));
  OUT.print(F(" r=")); OUT.print(l.r);
  OUT.print(F(" g=")); OUT.print(l.g);
  OUT.print(F(" b=")); OUT.print(l.b);
  OUT.print(F(" c=")); OUT.print(l.c);
  OUT.print(F(" clase=")); OUT.print(nombreClase(c));
  OUT.print(F(" d=")); OUT.print(d, 3);
  OUT.print(F(" tarjeta=")); OUT.print(nombreClase(ct));
  OUT.print(F(" dt=")); OUT.print(dt, 3);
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
    OUT.print(F(" cal=")); OUT.print((colorCalibradas() >> i) & 1);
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

static bool flujoSensores = false;

static int8_t motorDeNombre(const char* s) {
  if (!s) return -1;
  if (!strncasecmp(s, "IZQ", 3)) return MOT_IZQ;
  if (!strncasecmp(s, "DER", 3)) return MOT_DER;
  if (!strncasecmp(s, "PINZA", 5)) return MOT_PINZA;
  if (!strncasecmp(s, "BRAZO", 5)) return MOT_BRAZO;
  return -1;
}

static void ordenParamListar() {
  for (uint8_t i = 0; i < N_PARAMS; i++) {
    evento(F("PARAM"));
    OUT.print(' ');
    parametroImprimir(OUT, &PARAMS[i]);
    finLinea();
  }
  evento(F("PARAM_FIN"));
  OUT.print(F(" n="));
  OUT.print(N_PARAMS);
  finLinea();
}

static void ordenParam(char* args) {
  if (!*args) { ordenParamListar(); return; }
  const Parametros copia = CFG;
  uint8_t n = 0;
  for (char* tok = strtok(args, " "); tok; tok = strtok(nullptr, " ")) {
    char* eq = strchr(tok, '=');
    if (!eq) continue;
    *eq = 0;
    const DescParam* d = parametroPorNombre(tok);
    if (!d || !parametroAsignar(d, eq + 1)) {
      CFG = copia;
      evento(F("PARAM_ERR"));
      OUT.print(F(" nombre="));
      OUT.print(tok);
      finLinea();
      return;
    }
    n++;
  }
  if (copia.slotIzq != CFG.slotIzq || copia.slotDer != CFG.slotDer ||
      copia.slotPinza != CFG.slotPinza || copia.slotBrazo != CFG.slotBrazo) {
    if (!hwConfigurarRanuras()) {
      CFG = copia;
      respuesta(F("PARAM_ERR"), F("ranuras_repetidas_o_fuera_de_1_4"));
      return;
    }
  }
  if (copia.giroscopio != CFG.giroscopio) hwGiroCalibrar();   // activar / desactivar el giroscopio
  parametrosGuardar();
  reiniciarPose(R.pose.x, R.pose.y, R.pose.h);
  evento(F("PARAM_OK"));
  OUT.print(F(" n="));
  OUT.print(n);
  finLinea();
  ordenParamListar();
}

// Flujo «ECO» (ecolocalización): 10 líneas por segundo, cortas, con la posición,
// el rumbo, la distancia del ultrasonido, el sigue-líneas y lo que ve el sensor de
// color. Funciona también durante un partido (solo observación).
static bool flujoEco = false;
static void ecoEnviar() {
  static uint32_t t = 0;
  static uint8_t claseVista = C_INDEFINIDO;
  if (!flujoEco || millis() - t < 100) return;
  t = millis();
  // el sensor de color se lee solo fuera de partido (en partido lo usa la misión)
  if (R.modo != M_MARCHA) {
    LecturaColor l;
    if (hwLeerColor(l)) claseVista = colorClasificar(l, MASCARA_YACIMIENTO);
  }
  OUT.print(F("ECO x="));
  OUT.print(R.pose.x, 1);
  OUT.print(F(" y="));
  OUT.print(R.pose.y, 1);
  OUT.print(F(" h="));
  float h = fmod(R.pose.h, 360.0f);
  if (h < 0) h += 360;
  OUT.print(h, 1);
  OUT.print(F(" d="));
  OUT.print((int)min(hwDistanciaUS(), 999.0f));
  OUT.print(F(" l="));
  OUT.print(hwLinea());
  OUT.print(F(" c="));
  OUT.print(R.modo == M_MARCHA ? "-" : nombreClase(claseVista));
  finLinea();
}

void sensoresEnviar() {
  ecoEnviar();
  static uint32_t t = 0;
  if (!flujoSensores || !antesDelInicio() || millis() - t < 200) return;
  t = millis();
  OUT.print(F("SEN ei="));
  OUT.print(hwPulsosIzq());
  OUT.print(F(" ed="));
  OUT.print(hwPulsosDer());
  OUT.print(F(" ep="));
  OUT.print(hwPulsosPinza());
  OUT.print(F(" eb="));
  OUT.print(hwPulsosBrazo());
  OUT.print(F(" rum="));
  OUT.print(R.pose.h, 1);
  OUT.print(F(" giro="));
  OUT.print(hwGiroPresente() ? 1 : 0);
  OUT.print(F(" us="));
  OUT.print((int)min(hwDistanciaUS(), 999.0f));
  OUT.print(F(" lin="));
  OUT.print(hwLinea());
  static LecturaColor l = {0, 0, 0, 0};
  hwLeerColor(l);
  float d;
  OUT.print(F(" cr="));
  OUT.print(l.r);
  OUT.print(F(" cg="));
  OUT.print(l.g);
  OUT.print(F(" cb="));
  OUT.print(l.b);
  OUT.print(F(" cc="));
  OUT.print(l.c);
  OUT.print(F(" cl="));
  OUT.print(nombreClase(colorClasificar(l, MASCARA_YACIMIENTO, &d)));
  OUT.print(F(" ct="));
  OUT.print(nombreClase(colorClasificar(l, MASCARA_TARJETA, &d)));
  OUT.print(F(" cgn="));
  OUT.print(hwColorGanancia());
  OUT.print(F(" csn="));
  OUT.print(hwColorSenal());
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
  if (!strcmp(orden, "ECO")) { flujoEco = resto[0] == '1'; return; }
  if (!strcmp(orden, "PARADA")) {
    if (R.modo == M_MARCHA || R.escenario == E_PRUEBA || manualActivo()) paradaEmergencia(F("GOBERNADOR"));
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
    orugasParar();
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
  else if (!strcmp(orden, "PARAM")) ordenParam(resto);
  else if (!strcmp(orden, "PARAM_DEFECTO")) {
    parametrosDefecto();
    hwConfigurarRanuras();
    parametrosGuardar();
    respuesta(F("PARAM_OK"), F("valores_por_defecto"));
    ordenParamListar();
  }
  else if (!strcmp(orden, "SENSORES")) flujoSensores = resto[0] == '1';
  else if (!strcmp(orden, "ESCANEO")) { P.prueba = 10; P.arg = resto[0] ? atof(resto) : 360; }
  else if (!strcmp(orden, "CERO")) {
    int8_t m = motorDeNombre(resto);
    if (m < 0) { respuesta(F("ERROR"), F("motor_desconocido")); return; }
    hwCero(m);
    if (m == MOT_PINZA) R.pinzaCerrada = 0;
    if (m == MOT_BRAZO) R.brazoBajado = 0;
    respuesta(F("CERO_OK"), nullptr);
  }
  else if (!strcmp(orden, "MOVER")) {
    char* nom = strtok(resto, " ");
    char* spwm = strtok(nullptr, " ");
    char* sms = strtok(nullptr, " ");
    int8_t m = motorDeNombre(nom);
    if (m < 0 || !spwm) { respuesta(F("ERROR"), F("MOVER_motor_pwm_ms")); return; }
    P.motor = m;
    P.pwm = constrain(atoi(spwm), -255, 255);
    P.ms = constrain(sms ? atoi(sms) : 300, 20, 3000);
    char* ssil = strtok(nullptr, " ");
    P.silencio = ssil && toupper(ssil[0]) == 'S';
    P.prueba = 6;
  }
  else if (!strcmp(orden, "AUTO")) P.prueba = !strncasecmp(resto, "MOTORES", 7) ? 8 : 7;
  else if (!strcmp(orden, "REFERENCIAR")) P.prueba = 9;
  else if (!strcmp(orden, "ACTUADOR")) {
    char* nom = strtok(resto, " ");
    char* spwm = strtok(nullptr, " ");
    const int8_t m = motorDeNombre(nom);
    if (m == MOT_PINZA || m == MOT_BRAZO) manualActuador(m, spwm ? atoi(spwm) : 0);
  }
  else if (!strcmp(orden, "MANUAL")) {
    char* sv = strtok(resto, " ");
    char* sw = strtok(nullptr, " ");
    manualVel(sv ? atof(sv) : 0, sw ? atof(sw) : 0);
  }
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
  manualDetener();
  R.modo = M_MARCHA;
  flujoSensores = false;
  R.pausaEnlace = false;
  R.yacActual = -1;
  R.zonaObjetivo = -1;
  g_abortar = false;
  marcarEnlace();
  if (TIENE_GIROSCOPIO && !hwGiroPresente() && escenario == E_PARTIDA) aviso(F("giroscopio_no_responde"));
  evento(F("INICIO"));
  OUT.print(F(" escenario="));
  OUT.print(escenario == E_PARTIDA ? F("PARTIDA") : F("AUTOTEST"));
  imprimirConf();
  finLinea();
}
