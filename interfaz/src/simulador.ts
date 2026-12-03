// =============================================================================
//  Robot simulado: habla el mismo protocolo que el firmware. Sirve para entrenar
//  al gobernador y para probar la interfaz sin el robot (no simula la física).
// =============================================================================
import type { AlRecibir, Enlace } from "./conexion";
import { COSTE, INFRAS, estadoDeEstabilidad, type Infra } from "./protocolo";

type Paso = { x: number; y: number; al?: () => void };

const YAC_X = [30, 65, 100];
const ZONA_X: Record<string, number> = { OBSERVACION: 20, HABITAT: 42.5, GRANJA: 65, INDUSTRIA: 87.5, RECICLAJE: 110 };
const LETRA: Record<string, string> = { A: "AGUA", E: "ENERGIA", M: "MATERIAL" };
const RECURSO_IDX: Record<string, number> = { AGUA: 0, ENERGIA: 1, MATERIAL: 2 };
const COSTE_EST: Record<string, number> = { AGUA: -1, ENERGIA: -2, MATERIAL: -3 };
const EFECTO: Record<Infra, number> = { HABITAT: 0, GRANJA: 4, INDUSTRIA: -4, RECICLAJE: 8 };

export function crearSimulador(alRecibir: AlRecibir): Enlace {
  let modo = "REPOSO";
  let escenario = "";
  let durConf = 360, dur = 360, estIni = -1, estr = "EQUILIBRADA";
  let yacConf = "???";
  let reales = ["A", "M", "E"];
  let conocidos = "???";
  let x = 65, y = 20, h = 90;
  let est = 80;
  let t0 = 0, tPausado = 0;
  let carga = "NINGUNO", zona = "NINGUNA", accion = "REPOSO";
  let inf = [0, 0, 0, 0];
  let dep = [[0, 0, 0], [0, 0, 0], [0, 0, 0], [0, 0, 0]];
  let ruta: Paso[] = [];
  let tarjetaLeida = false;

  const emitir = (l: string) => setTimeout(() => alRecibir(l), 5);
  // Parámetros (los mismos nombres que el firmware)
  const param: Record<string, number> = {
    slotIzq: 2, slotDer: 3, slotPinza: 4, slotBrazo: 1, sentIzq: -1, sentDer: 1, codIzq: -1, codDer: 1,
    sentPinza: 1, codPinza: 1, sentBrazo: 1, codBrazo: 1, signoGiro: 1, cmPorPulso: 0.027, anchoVia: 17,
    frenteSuelo: 11, trasera: 10, medioAncho: 10.5, distCubo: 15, distColor: 15, distLinea: 8,
    poseX: 65, poseY: 20, yPasillo: 29, pwmCrucero: 170, pwmLento: 95, pwmBusqueda: 120,
    pinzaPulsos: 900, pinzaSostener: 45, usarBrazo: 1, brazoPulsos: 600, brazoSostener: 0, tarjetaBrazo: 1,
    pinzaCubo: 560, pinzaMedioAncho: 4, pinzaProfundidad: 3,
  };
  const enc: Record<string, number> = { IZQ: 0, DER: 0, PINZA: 0, BRAZO: 0 };
  let flujo = false;
  const REF_NOMBRES = ["SUELO_GRIS", "SUELO_BLANCO", "NEGRO", "CUBO_AZUL", "CUBO_AMARILLO", "CUBO_ROJO",
    "TARJ_VERDE", "TARJ_AMARILLA", "TARJ_NARANJA", "TARJ_ROJA", "TARJ_NEGRA"];
  const refsSim: number[][] = [[420, 470, 400, 1300], [900, 980, 860, 2700], [60, 65, 60, 190], [120, 260, 520, 900],
    [1000, 850, 260, 2100], [800, 200, 170, 1150], [220, 520, 260, 1000], [1000, 880, 300, 2200], [1000, 450, 200, 1650],
    [780, 210, 190, 1180], [70, 75, 70, 220]];
  let calMask = 0;
  const LECTURA_ACTUAL = [560, 470, 225, 1400];   // suelo gris visto por un sensor «tintado»
  let manualV = 0, manualW = 0, manualT = 0;
  let flujoEco = false;
  let escaneo = 0;   // grados que quedan por girar en un ESCANEO
  // Obstáculo virtual (el otro robot) para probar la ecolocalización
  const RIVAL = { x: 100, y: 62, r: 9 };
  /** Distancia que mediría el ultrasonido (haz de ±12°, paredes del terreno a 4 cm fuera) */
  function ultrasonido(): number {
    let mejor = 999;
    for (let da = -12; da <= 12; da += 2) {
      const a = ((h + da) * Math.PI) / 180, c = Math.cos(a), sn = Math.sin(a);
      const ox = x + 10 * Math.cos((h * Math.PI) / 180), oy = y + 10 * Math.sin((h * Math.PI) / 180);
      for (let d = 2; d < 200 && d < mejor; d += 1) {
        const px = ox + c * d, py = oy + sn * d;
        const pared = px < -4 || px > 134 || py < -4 || py > 114;
        const rival = Math.hypot(px - RIVAL.x, py - RIVAL.y) < RIVAL.r;
        if (pared || rival) { mejor = d; break; }
      }
    }
    return mejor;
  }
  function sueloBajo(dist: number): { l: number; c: string } {
    const a = (h * Math.PI) / 180;
    const px = x + dist * Math.cos(a), py = y + dist * Math.sin(a);
    const negra = (yy: number) => Math.abs(yy - 35) < 1.2 || Math.abs(yy - 75) < 1.2 || px < 1.5 || px > 128.5 || py < 1.5 || py > 108.5;
    const lx = (k: number) => [x + 8 * Math.cos(a) - k * 3 * Math.sin(a), y + 8 * Math.sin(a) + k * 3 * Math.cos(a)];
    const [, yi] = lx(1), [, yd] = lx(-1);
    const l = (negra(yi) ? 1 : 0) | (negra(yd) ? 2 : 0);
    const yacI = [30, 65, 100].findIndex((cx) => Math.abs(px - cx) < 8 && Math.abs(py - 55) < 8);
    const c = yacI >= 0 ? ({ A: "CUBO_AZUL", E: "CUBO_AMARILLO", M: "CUBO_ROJO" } as Record<string, string>)[reales[yacI]] : negra(py) ? "NEGRO" : "SUELO_GRIS";
    return { l, c };
  }
  const listarParam = () => {
    Object.entries(param).forEach(([k, v]) => emitir(`EV PARAM ${k}=${v}`));
    emitir(`EV PARAM_FIN n=${Object.keys(param).length}`);
  };
  const ev = (l: string) => emitir("EV " + l);
  const ahoraS = () => (t0 ? (performance.now() - t0 - tPausado) / 1000 : 0);
  const estado = () => estadoDeEstabilidad(est);

  function planificar() {
    if (modo !== "MARCHA") return;
    const restante = dur - ahoraS();
    if (escenario === "PARTIDA" && !tarjetaLeida) {
      accion = "OBSERVAR"; zona = "OBSERVACION";
      ruta = [{ x: 20, y: 30 }, { x: 20, y: 31, al: () => {
        tarjetaLeida = true;
        ev(`TERRITORIO estado=${estado()} fuente=TARJETA est=${Math.round(est)}`);
      } }, { x: 20, y: 30 }];
      return;
    }
    if (carga !== "NINGUNO") {
      // zona que necesita el recurso
      const r = RECURSO_IDX[carga];
      const infra = INFRAS.find((k, i) => COSTE[k][r] > dep[i][r]) ?? "HABITAT";
      zona = infra;
      accion = "DEPOSITAR";
      ev(`OBJETIVO zona=${infra} tipo=${carga}`);
      ruta = [{ x: ZONA_X[infra], y: 30 }, { x: ZONA_X[infra], y: 27, al: () => depositar(infra) }, { x: ZONA_X[infra], y: 30 }];
      return;
    }
    if (escenario === "AUTOTEST" && inf[0] + dep[0][0] > 0) return;
    if (restante < 30) { accion = "ESPERAR"; return; }
    // infraestructura objetivo según el estado
    const objetivo: Infra = escenario === "AUTOTEST" ? "HABITAT"
      : est >= 60 ? "INDUSTRIA" : est >= 40 ? "HABITAT" : "RECICLAJE";
    const i = INFRAS.indexOf(objetivo);
    const falta = [0, 1, 2].find((r) => COSTE[objetivo][r] > dep[i][r]) ?? 0;
    const letra = "AEM"[falta];
    let yi = escenario === "AUTOTEST" ? 1 : reales.indexOf(letra);
    if (yi < 0) yi = 0;
    accion = "RECOGER"; zona = "NINGUNA";
    ev(`OBJETIVO yac=${yi}`);
    ruta = [{ x: YAC_X[yi], y: 30 }, { x: YAC_X[yi], y: 42, al: () => {
      const tipo = LETRA[reales[yi]];
      conocidos = conocidos.substring(0, yi) + reales[yi] + conocidos.substring(yi + 1);
      ev(`DETECTADO tipo=${tipo} yac=${yi}`);
    } }, { x: YAC_X[yi], y: 30, al: () => {
      carga = LETRA[reales[yi]];
      est = Math.max(0, est + COSTE_EST[carga]);
      ev(`RECOGIDO tipo=${carga} yac=${yi} est=${Math.round(est)}`);
    } }];
  }

  function depositar(infra: Infra) {
    const i = INFRAS.indexOf(infra);
    const r = RECURSO_IDX[carga];
    dep[i][r]++;
    ev(`DEPOSITADO zona=${infra} tipo=${carga}`);
    carga = "NINGUNO";
    if ([0, 1, 2].every((k) => dep[i][k] >= COSTE[infra][k])) {
      for (let k = 0; k < 3; k++) dep[i][k] -= COSTE[infra][k];
      inf[i]++;
      est = Math.min(100, Math.max(0, est + EFECTO[infra]));
      ev(`CONSTRUIDO infra=${infra} n=${inf[i]} est=${Math.round(est)}`);
    }
    if (escenario === "AUTOTEST") {
      ev(`AUTOTEST_FIN ok=1 t=${ahoraS().toFixed(1)}`);
      modo = "FIN";
      ev("FIN motivo=AUTOTEST_OK");
    }
  }

  let estadoPrevio = "";
  const reloj = setInterval(() => {
    if (escaneo > 0 && modo !== "MARCHA") {
      const paso = Math.min(4, escaneo);
      h += paso; escaneo -= paso;
      if (escaneo <= 0) ev("PRUEBA escaneo=360 res=0");
    } else if (modo !== "MARCHA" && performance.now() - manualT < 300) {   // pilotaje manual
      h += manualW * 0.1;
      x += manualV * 0.1 * Math.cos((h * Math.PI) / 180);
      y += manualV * 0.1 * Math.sin((h * Math.PI) / 180);
    }
    if (modo === "MARCHA") {
      est = Math.max(0, est - (4 / 60) * 0.1);     // degradación del rival
      if (ruta.length === 0) planificar();
      const p = ruta[0];
      if (p) {
        const dx = p.x - x, dy = p.y - y, d = Math.hypot(dx, dy);
        const v = 1.8;   // cm por ciclo de 100 ms
        if (d > 0.1) h = (Math.atan2(dy, dx) * 180) / Math.PI;
        if (d <= v) { x = p.x; y = p.y; ruta.shift(); p.al?.(); } else { x += (dx / d) * v; y += (dy / d) * v; }
      }
      if (escenario === "PARTIDA" && ahoraS() >= dur) { modo = "FIN"; ev("FIN motivo=TIEMPO"); }
      if (escenario === "PARTIDA" && estado() !== estadoPrevio) {
        estadoPrevio = estado();
        ev(`TERRITORIO estado=${estado()} fuente=ESTIMACION est=${Math.round(est)}`);
      }
    }
  }, 100);

  const telemetria = setInterval(() => {
    const t = Math.floor(ahoraS());
    const r = modo === "REPOSO" ? dur : Math.max(0, Math.floor(dur - ahoraS()));
    const pts = inf.reduce((s, n, i) => s + n * [[5, 5, 5, 5, 5], [3, 3, 3, 3, 3], [12, 11, 9, 6, 3], [1, 1, 2, 3, 4]][i][["ESTABLE", "ALERTA", "CRISIS", "CRITICO", "COLAPSO"].indexOf(estado())], 0);
    emitir(`TEL t=${t} r=${r} m=${modo} p=0 x=${x.toFixed(1)} y=${y.toFixed(1)} h=${Math.round((h + 360) % 360)} est=${Math.round(est)} te=${tarjetaLeida || escenario === "AUTOTEST" ? estado() : "DESCONOCIDO"} c=${carga} z=${zona} a=${accion} yac=${conocidos} inf=${inf.join(",")} dep=${dep.map((d) => d.join(".")).join("/")} pts=${pts} us=${modo === "MARCHA" ? 60 : 999} lin=0 ty=0 pz=${carga !== "NINGUNO" ? "K" : "A"} pp=${carga !== "NINGUNO" ? 560 : 0} br=U bp=0`);
  }, 400);

  const sensores = setInterval(() => {
    if (!flujo || modo === "MARCHA") return;
    emitir(`SEN ei=${enc.IZQ} ed=${enc.DER} ep=${enc.PINZA} eb=${enc.BRAZO} rum=${h.toFixed(1)} giro=1 us=999 lin=0 cr=${LECTURA_ACTUAL[0]} cg=${LECTURA_ACTUAL[1]} cb=${LECTURA_ACTUAL[2]} cc=${LECTURA_ACTUAL[3]} cl=${calMask & 1 ? "SUELO_GRIS" : "CUBO_AMARILLO"} ct=TARJ_NARANJA cgn=1 csn=B`);
  }, 200);

  const ecos = setInterval(() => {
    if (!flujoEco) return;
    const s = sueloBajo(15);
    emitir(`ECO x=${x.toFixed(1)} y=${y.toFixed(1)} h=${Math.round(((h % 360) + 360) % 360)} d=${ultrasonido()} l=${sueloBajo(8).l} c=${modo === "MARCHA" ? "-" : s.c}`);
  }, 100);

  setTimeout(() => ev(`HOLA robot=SIMULADOR version=1.0 giro=0 color=1 ajustes=0 colores=${calMask}`), 200);

  function procesar(linea: string) {
    const [orden, ...resto] = linea.trim().split(/\s+/);
    const arg = resto.join(" ");
    switch (orden.toUpperCase()) {
      case "PING": return;
      case "CONF": {
        if (modo === "MARCHA" || modo === "PARADA") return ev("CONF_ERR txt=partida_en_curso");
        for (const tok of resto) {
          const [k, v] = tok.split("=");
          if (k === "DUR") durConf = dur = Number(v);
          if (k === "EST") estIni = Number(v);
          if (k === "ESTR") estr = v;
          if (k === "YAC") yacConf = v;
        }
        return ev(`CONF_OK dur=${dur} est=${estIni} estr=${estr} yac=${yacConf} giro=1`);
      }
      case "INICIO": {
        if (modo === "MARCHA" || modo === "PARADA") return ev("RECHAZADO txt=solo_parada_reanudar_fin");
        escenario = arg.toUpperCase().startsWith("AUTOTEST") ? "AUTOTEST" : "PARTIDA";
        dur = escenario === "AUTOTEST" ? 120 : durConf;
        const mezcla = ["A", "E", "M"].sort(() => Math.random() - 0.5);
        reales = [0, 1, 2].map((i) => (yacConf[i] && yacConf[i] !== "?" ? yacConf[i] : mezcla[i]));
        if (escenario === "AUTOTEST") reales[1] = "A";
        conocidos = escenario === "AUTOTEST" ? "?A?" : yacConf.padEnd(3, "?").slice(0, 3);
        est = escenario === "AUTOTEST" ? 100 : estIni >= 0 ? estIni : 40 + Math.round(Math.random() * 60);
        x = 65; y = 20; h = 90;
        inf = [0, 0, 0, 0]; dep = [[0, 0, 0], [0, 0, 0], [0, 0, 0], [0, 0, 0]];
        carga = "NINGUNO"; ruta = []; tarjetaLeida = false; estadoPrevio = "";
        t0 = performance.now(); tPausado = 0;
        modo = "MARCHA";
        return ev(`INICIO escenario=${escenario} dur=${dur} est=${estIni} estr=${estr} yac=${yacConf}`);
      }
      case "PARADA":
        if (modo !== "MARCHA") return ev("PARADA txt=ya_detenido");
        modo = "PARADA";   // el cronómetro NO se detiene (FAQ 26)
        if (carga !== "NINGUNO") carga = "NINGUNO";
        ruta = [];
        return ev("PARADA motivo=GOBERNADOR");
      case "REANUDAR":
        if (modo !== "PARADA") return ev("REANUDAR_ERR txt=no_en_parada");
        if (arg.toUpperCase().startsWith("COLONIA")) { x = 65; y = 20; h = 90; }
        modo = "MARCHA";
        return ev(`REANUDADO pos=${arg.toUpperCase().startsWith("COLONIA") ? "COLONIA" : "SITIO"}`);
      case "FIN":
        modo = "REPOSO"; accion = "REPOSO"; ruta = [];
        return ev("FIN txt=gobernador");
      case "ESTADO":
        return ev(`ESTADO dur=${dur} est=${estIni} estr=${estr} yac=${yacConf} giro=0 color=1 colores=${calMask} version=SIM`);
      case "COLOR":
        return ev("COLOR r=420 g=470 b=400 c=1300 clase=SUELO_GRIS d=0.010");
      case "CAL": {
        const k = REF_NOMBRES.indexOf(arg.toUpperCase());
        if (k < 0) return ev("CAL_ERR txt=clase_desconocida");
        calMask |= 1 << k;
        refsSim[k] = [...LECTURA_ACTUAL];   // lo que «ve» ahora el sensor simulado
        return ev(`CAL clase=${REF_NOMBRES[k]} r=${refsSim[k][0]} g=${refsSim[k][1]} b=${refsSim[k][2]} c=${refsSim[k][3]}`);
      }
      case "REFS":
        REF_NOMBRES.forEach((n, k) => ev(`REF clase=${n} r=${refsSim[k][0]} g=${refsSim[k][1]} b=${refsSim[k][2]} c=${refsSim[k][3]} cal=${(calMask >> k) & 1}`));
        return;
      case "PRUEBA":
        if (resto[0]?.toUpperCase() === "AVANZAR") return ev(`PRUEBA avanzar_cm=${resto[1]} pulsos_izq=1850 pulsos_der=1852 res=0`);
        return ev(`PRUEBA ${arg.replace(/\s+/g, "=")} res=0`);
      case "PARAM":
        for (const tok of resto) {
          const [k, v] = tok.split("=");
          if (!(k in param)) return ev(`PARAM_ERR nombre=${k}`);
          param[k] = Number(v);
        }
        if (resto.length) ev(`PARAM_OK n=${resto.length}`);
        return listarParam();
      case "PARAM_DEFECTO":
        ev("PARAM_OK txt=valores_por_defecto");
        return listarParam();
      case "SENSORES":
        flujo = resto[0] === "1";
        return;
      case "ACTUADOR":
        return;
      case "ECO":
        flujoEco = resto[0] === "1";
        return;
      case "ESCANEO":
        if (modo === "MARCHA" || modo === "PARADA") return ev("RECHAZADO txt=solo_parada_reanudar_fin");
        escaneo = Math.min(720, Math.abs(Number(resto[0] ?? 360)) || 360);
        return;
      case "MOVER": {
        const m = (resto[0] ?? "").toUpperCase();
        const pwm = Number(resto[1] ?? 0), ms = Number(resto[2] ?? 300);
        const pulsos = Math.round((pwm / 255) * ms * (m === "IZQ" || m === "DER" ? 3.5 : 2));
        enc[m] = Math.max(m === "PINZA" || m === "BRAZO" ? 0 : -1e9, (enc[m] ?? 0) + pulsos);
        return setTimeout(() => ev(`MOVIDO motor=${m} pwm=${pwm} pulsos=${pulsos} posicion=${enc[m]} giro=0.0`), ms);
      }
      case "CERO":
        enc[(resto[0] ?? "").toUpperCase()] = 0;
        return ev("CERO_OK");
      case "MANUAL": {
        if (modo === "MARCHA" || modo === "PARADA") return ev("RECHAZADO txt=solo_parada_reanudar_fin");
        manualV = Number(resto[0] ?? 0); manualW = Number(resto[1] ?? 0); manualT = performance.now();
        return;
      }
      case "REFERENCIAR":
        return setTimeout(() => ev("REFERENCIA brazo=U pinza=A"), 800);
      case "AUTO":
        if ((resto[0] ?? "").toUpperCase() === "MOTORES")
          return setTimeout(() => ev("MOTORES_AUTO ok=1 ffIzq=7.90 arranqueIzq=47 ffDer=8.70 arranqueDer=49 vmaxIzq=26.3 vmaxDer=23.7"), 1800);
        return setTimeout(() => ev(`GIRO_AUTO giroscopio=1 delta=31.5 signo=${param.signoGiro} cambiado=0 fiable=1`), 900);
      default:
        return ev("ERROR txt=orden_desconocida");
    }
  }

  return {
    nombre: "Robot simulado",
    async enviar(linea: string) { procesar(linea); },
    async cerrar() { clearInterval(reloj); clearInterval(telemetria); clearInterval(sensores); clearInterval(ecos); },
  };
}
