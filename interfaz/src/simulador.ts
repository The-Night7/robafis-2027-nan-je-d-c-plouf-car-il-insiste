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
    emitir(`TEL t=${t} r=${r} m=${modo} p=0 x=${x.toFixed(1)} y=${y.toFixed(1)} h=${Math.round((h + 360) % 360)} est=${Math.round(est)} te=${tarjetaLeida || escenario === "AUTOTEST" ? estado() : "DESCONOCIDO"} c=${carga} z=${zona} a=${accion} yac=${conocidos} inf=${inf.join(",")} dep=${dep.map((d) => d.join(".")).join("/")} pts=${pts} us=${modo === "MARCHA" ? 60 : 999} lin=0 ty=0 pz=${carga !== "NINGUNO" ? 1 : 0}`);
  }, 400);

  setTimeout(() => ev("HOLA robot=SIMULADOR version=1.0 giro=1 color=1"), 200);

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
        return ev(`ESTADO dur=${dur} est=${estIni} estr=${estr} yac=${yacConf} giro=1 color=1 version=SIM`);
      case "COLOR":
        return ev("COLOR r=420 g=470 b=400 c=1300 clase=SUELO_GRIS d=0.010");
      case "CAL":
        return ev(`CAL clase=${arg} r=500 g=500 b=500 c=1500`);
      case "REFS":
        return ev("REF clase=SUELO_GRIS r=420 g=470 b=400 c=1300");
      case "PRUEBA":
        return ev(`PRUEBA ${arg.replace(/\s+/g, "=")} res=0`);
      default:
        return ev("ERROR txt=orden_desconocida");
    }
  }

  return {
    nombre: "Robot simulado",
    async enviar(linea: string) { procesar(linea); },
    async cerrar() { clearInterval(reloj); clearInterval(telemetria); },
  };
}
