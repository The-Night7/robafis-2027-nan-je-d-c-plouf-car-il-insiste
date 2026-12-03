// =============================================================================
//  Pestaña «Puesta a punto»: sensores en vivo, asistente de motores, medidas,
//  colores y parámetros. Todo se guarda en la EEPROM del robot (orden PARAM).
// =============================================================================
import type { Evento } from "./protocolo";
import { CLASES, GRUPOS, NOMBRE, UMBRAL, colorCss, distancia, equivalentes, ganancias, ranking, refNeutra, type Clase, type Rgbc } from "./colores";

type Enviar = (linea: string) => Promise<void>;
type Avisar = (txt: string) => void;

const $ = <T extends HTMLElement = HTMLElement>(id: string) => document.getElementById(id) as T;

/** Última calidad de señal del sensor de color: D débil, B buena, S saturada */
let senal = "?";
export function senalColor(): string { return senal; }

/** Referencias de color del robot (orden REFS) y clases calibradas de verdad */
const refs = new Map<Clase, Rgbc>();
const calibradas = new Set<Clase>();

function pintarReferencias() {
  document.querySelectorAll<HTMLButtonElement>("#botones-cal button[data-clase]").forEach((b) => {
    const c = b.dataset.clase as Clase;
    b.classList.toggle("calibrado", calibradas.has(c));
    b.classList.toggle("sin-calibrar", !calibradas.has(c));
    b.title = calibradas.has(c) ? "Calibrado con tu sensor" : "Sin calibrar: valor por defecto aproximado";
  });
  // Pares que el robot tiene que distinguir y que se parecen demasiado
  const avisos: string[] = [];
  const sinSuelo = params.get("leerTarjeta") === "0";
  const faltan = CLASES.filter((c) => !calibradas.has(c) && !(sinSuelo && (c.startsWith("TARJ_") || c === "SUELO_GRIS" || c === "NEGRO")));
  if (faltan.length) avisos.push(`Sin calibrar (${faltan.length}): ${faltan.map((c) => NOMBRE[c]).join(", ")}. Con los valores por defecto el robot confunde los colores.`);
  const gan = ganancias(refs, calibradas);
  if (!calibradas.has("SUELO_GRIS") && !calibradas.has("SUELO_BLANCO"))
    avisos.unshift(params.get("leerTarjeta") === "0"
      ? "Empieza por el <b>blanco</b>: pon una <b>hoja de papel blanco</b> delante del sensor (a la distancia del cubo) y pulsa «Suelo blanco». Corrige el tinte de tu sensor para todos los colores."
      : "Empieza por el <b>suelo gris</b>: corrige el tinte de tu sensor para todos los demás colores (balance de blancos). Si el sensor no ve el suelo, usa una hoja blanca como «Suelo blanco».");
  for (const g of GRUPOS) {
    for (let i = 0; i < g.clases.length; i++) for (let j = i + 1; j < g.clases.length; j++) {
      if (equivalentes(g.clases[i], g.clases[j])) continue;
      const a = refNeutra(g.clases[i], refs, calibradas, gan), b = refNeutra(g.clases[j], refs, calibradas, gan);
      const d = distancia(a, b);
      if (d < 0.08) avisos.push(`⚠ ${NOMBRE[g.clases[i]]} y ${NOMBRE[g.clases[j]]} casi iguales (${d.toFixed(3)}) ${g.nombre}: recalibra las dos a la distancia real de trabajo (brazo abajo).`);
    }
  }
  const el = document.getElementById("dc-avisos");
  if (el) el.innerHTML = avisos.map((a) => `<div>${a}</div>`).join("");
}

function pintarDiagnostico(l: Rgbc) {
  const m = document.getElementById("dc-muestra");
  const gan = ganancias(refs, calibradas);
  if (m) m.style.background = colorCss({ r: l.r * gan[0], g: l.g * gan[1], b: l.b * gan[2], c: l.c * gan[3] });
  const ver = document.getElementById("dc-veredicto");
  const lista = document.getElementById("dc-ranking");
  if (!ver || !lista) return;
  // Como en los partidos: dos contextos separados (cubo/suelo en un yacimiento, tarjeta)
  const lineas = GRUPOS.map((g) => {
    const r = ranking(l, refs, calibradas, g.clases);
    const p = r[0];
    const s = r.find((x) => x.clase !== p.clase && !equivalentes(x.clase, p.clase));
    let txt: string, ok: boolean;
    if (p.d > UMBRAL) { txt = `no reconocido (lo más parecido: ${NOMBRE[p.clase]}, ${p.d.toFixed(3)})`; ok = false; }
    else if (s && s.d - p.d < 0.03) { txt = `ambiguo: ${NOMBRE[p.clase]} o ${NOMBRE[s.clase]}`; ok = false; }
    else { txt = `${NOMBRE[p.clase]} (${p.d.toFixed(3)})`; ok = true; }
    return { g, txt, ok, r };
  });
  ver.textContent = `Como cubo / suelo: ${lineas[0].txt}`;
  ver.className = lineas[0].ok ? "ok" : "mal";
  lista.innerHTML =
    `<li>Como tarjeta: <b class="${lineas[1].ok ? "ok" : "mal"}">${lineas[1].txt}</b></li>` +
    lineas[0].r.slice(0, 3).map((x) =>
      `<li>${NOMBRE[x.clase]} ${x.d.toFixed(3)}${calibradas.has(x.clase) ? "" : " <i>(sin calibrar)</i>"}<span class="barra-d" style="width:${Math.max(4, 80 - x.d * 200)}px"></span></li>`).join("");
}

/** Parámetros del robot tal y como los devolvió la orden PARAM */
const params = new Map<string, string>();
const num = (n: string, d = 0) => (params.has(n) ? Number(params.get(n)) : d);
/** Valor de un parámetro del robot (leído al conectar) */
export const parametroRobot = num;

const COLOR_CLASE: Record<string, string> = {
  SUELO_GRIS: "#c9ccd1", SUELO_BLANCO: "#ffffff", NEGRO: "#111", CUBO_AZUL: "#2f7de1", CUBO_AMARILLO: "#f2c230",
  CUBO_ROJO: "#d6453d", TARJ_VERDE: "#2e9e57", TARJ_AMARILLA: "#e0b020", TARJ_NARANJA: "#f08a24",
  TARJ_ROJA: "#c0392b", TARJ_NEGRA: "#000", INDEFINIDO: "transparent",
};
const NOMBRE_CLASE: Record<string, string> = {
  SUELO_GRIS: "Suelo gris", SUELO_BLANCO: "Suelo blanco", NEGRO: "Línea negra", CUBO_AZUL: "Cubo azul",
  CUBO_AMARILLO: "Cubo amarillo", CUBO_ROJO: "Cubo rojo", TARJ_VERDE: "Tarjeta verde", TARJ_AMARILLA: "Tarjeta amarilla",
  TARJ_NARANJA: "Tarjeta naranja", TARJ_ROJA: "Tarjeta roja", TARJ_NEGRA: "Tarjeta negra", INDEFINIDO: "¿?",
};

export interface Puesta {
  alEvento(ev: Evento): boolean;          // true si el evento era para la puesta a punto
  alSensores(s: Record<string, string>): void;
  alMostrar(visible: boolean): void;
  alConectar(): void;
}

export function crearPuesta(enviar: Enviar, avisar: Avisar, puedeMover: () => boolean): Puesta {
  let ultimoMovido: Record<string, string> | null = null;
  let motorProbado = "";
  let visible = false;
  let ultimoSen: Record<string, string> = {};
  let esperandoDist = false;

  const exigir = () => {
    if (!puedeMover()) { avisar("Solo antes del inicio de un partido (robot en reposo)"); return false; }
    return true;
  };
  const guardar = (pares: Record<string, number | string>) => {
    const txt = Object.entries(pares).map(([k, v]) => `${k}=${v}`).join(" ");
    return enviar(`PARAM ${txt}`);
  };
  const sensores = (on: boolean) => enviar(`SENSORES ${on ? 1 : 0}`);

  // ---------------------------------------------------------------------------
  // Asistente de motores
  // ---------------------------------------------------------------------------
  const CAMPOS: Record<string, { sent: string; cod: string }> = {
    IZQ: { sent: "sentIzq", cod: "codIzq" },
    DER: { sent: "sentDer", cod: "codDer" },
    PINZA: { sent: "sentPinza", cod: "codPinza" },
    BRAZO: { sent: "sentBrazo", cod: "codBrazo" },
  };

  document.querySelectorAll<HTMLElement>(".paso[data-motor]").forEach((paso) => {
    const motor = paso.dataset.motor!;
    const resp = paso.querySelector<HTMLElement>(".resp")!;
    const estado = paso.querySelector<HTMLElement>(".estado")!;
    paso.querySelector<HTMLButtonElement>(".probar")!.addEventListener("click", async () => {
      if (!exigir()) return;
      ultimoMovido = null;
      motorProbado = motor;
      paso.classList.remove("ok");
      estado.textContent = "Moviendo…";
      const pwm = motor === "IZQ" || motor === "DER" ? 150 : 160;
      await enviar(`MOVER ${motor} ${pwm} ${motor === "IZQ" || motor === "DER" ? 500 : 350}`);
      resp.hidden = false;
    });
    resp.querySelectorAll<HTMLButtonElement>("button").forEach((b) =>
      b.addEventListener("click", async () => {
        const d = Number(b.dataset.d);
        resp.hidden = true;
        if (d === 0) {
          $("paso-ranuras").hidden = false;
          estado.textContent = "Indica abajo en qué puerto está cada motor y vuelve a probar.";
          return;
        }
        const c = CAMPOS[motor];
        const cambios: Record<string, number> = { [c.sent]: num(c.sent, 1) * d };
        const pulsos = ultimoMovido && ultimoMovido.motor === motor ? Number(ultimoMovido.pulsos) : 0;
        let nota = "";
        if (Math.abs(pulsos) < 15) {
          nota = " ⚠ El codificador no ha contado pulsos: revisa el cable del motor (6 hilos).";
        } else {
          // queremos pulsos > 0 en el sentido «bueno» (avanzar / cerrar / bajar)
          cambios[c.cod] = num(c.cod, 1) * Math.sign(pulsos * d);
        }
        await guardar(cambios);
        paso.classList.add("ok");
        estado.textContent = (d === 1 ? "Correcto, sentido confirmado." : "Sentido invertido y guardado: vuelve a probar para comprobarlo.") + nota;
      }));
  });

  // Puertos
  document.querySelectorAll<HTMLSelectElement>("#paso-ranuras select").forEach((s) => {
    s.innerHTML = [1, 2, 3, 4].map((n) => `<option value="${n}">${n}B</option>`).join("");
  });
  $("btn-ranuras").addEventListener("click", async () => {
    if (!exigir()) return;
    const v: Record<string, number> = {};
    document.querySelectorAll<HTMLSelectElement>("#paso-ranuras select").forEach((s) => (v[s.dataset.p!] = Number(s.value)));
    if (new Set(Object.values(v)).size !== 4) { avisar("Cada motor debe estar en un puerto distinto"); return; }
    await guardar(v);
    $("paso-ranuras").hidden = true;
  });

  // Giroscopio
  $("btn-giro-no").addEventListener("click", async () => {
    if (!exigir()) return;
    await guardar({ giroscopio: 0 });
    $("est-giro").textContent = "✔ Sin giroscopio: rumbo con las orugas, recalibrado en las líneas negras. Haz ahora el paso 7.";
    $("paso-360").hidden = false;
  });
  $("btn-giro-si").addEventListener("click", async () => {
    if (!exigir()) return;
    await guardar({ giroscopio: 1 });
    $("est-giro").textContent = "Girando…";
    enviar("AUTO GIRO");
  });

  // Distancia
  $("btn-dist").addEventListener("click", () => {
    if (!exigir()) return;
    esperandoDist = true;
    $("est-dist").textContent = "El robot avanza 50 cm: mide con una regla cuánto ha avanzado de verdad.";
    enviar("PRUEBA AVANZAR 50");
  });
  $("btn-dist-aplicar").addEventListener("click", async () => {
    const real = Number($<HTMLInputElement>("dist-real").value);
    if (!(real > 5 && real < 150)) { avisar("Escribe la distancia medida en cm"); return; }
    const nuevo = num("cmPorPulso", 0.027) * (real / 50);
    await guardar({ cmPorPulso: nuevo.toFixed(5) });
    $("est-dist").textContent = `Guardado: ${nuevo.toFixed(5)} cm por pulso. Repite la prueba: debería avanzar 50 cm.`;
    esperandoDist = false;
  });

  // Giro de 360° (sin giroscopio)
  $("btn-360").addEventListener("click", () => { if (exigir()) enviar("PRUEBA GIRAR 360"); });
  $("btn-360-aplicar").addEventListener("click", async () => {
    const real = Number($<HTMLInputElement>("giro-real").value);
    if (!(real > 90 && real < 720)) { avisar("Escribe el ángulo girado en grados"); return; }
    await guardar({ anchoVia: (num("anchoVia", 17) * 360 / real).toFixed(2) });
  });

  // Movimientos finos de la pinza y del brazo
  document.querySelectorAll<HTMLButtonElement>("[data-jog]").forEach((b) =>
    b.addEventListener("click", () => {
      if (!exigir()) return;
      enviar(`MOVER ${b.dataset.jog} ${b.dataset.pwm} 120`);
    }));
  $("btn-cero-pinza").addEventListener("click", () => { if (exigir()) enviar("PRUEBA PINZA ABRIR"); });
  $("btn-cero-brazo").addEventListener("click", () => { if (exigir()) enviar("PRUEBA BRAZO SUBIR"); });
  $("btn-auto-motores").addEventListener("click", () => {
    if (!exigir()) return;
    $("est-motores").textContent = "Midiendo… (el robot avanza unos 30 cm)";
    enviar("AUTO MOTORES");
  });
  const posicion = (k: "ep" | "eb") => Number(ultimoSen[k] ?? NaN);
  $("btn-pinza-vacia").addEventListener("click", async () => {
    const p = posicion("ep");
    if (!(p > 50)) { avisar("Cierra la pinza (sin cubo) con «Cerrar un poco» hasta el tope"); return; }
    await guardar({ pinzaPulsos: Math.round(p) });
    $("est-pinza").textContent = `Cerrada sin cubo: ${Math.round(p)} pulsos.`;
  });
  $("btn-pinza-cubo").addEventListener("click", async () => {
    const p = posicion("ep");
    if (!(p > 30)) { avisar("Pon un cubo en la pinza y ciérrala hasta que lo sujete"); return; }
    if (p >= num("pinzaPulsos", 900) - 30) { avisar("Con cubo la pinza debe quedarse antes que sin cubo"); return; }
    await guardar({ pinzaCubo: Math.round(p) });
    $("est-pinza").textContent = `Cerrada con cubo: ${Math.round(p)} pulsos. El robot detectará un cubo por debajo de ${Math.round((p + num("pinzaPulsos", 900)) / 2)}.`;
  });
  $("btn-brazo-abajo").addEventListener("click", async () => {
    const p = posicion("eb");
    if (!(p > 50)) { avisar("Baja el brazo con «Bajar un poco» hasta que la pinza roce el suelo"); return; }
    await guardar({ brazoPulsos: Math.round(p) });
    $("est-brazo").textContent = `Brazo abajo: ${Math.round(p)} pulsos.`;
  });

  // Prueba completa
  const prueba = (o: string) => () => { if (exigir()) enviar(o); };
  $("btn-p-abrir").addEventListener("click", prueba("PRUEBA PINZA ABRIR"));
  $("btn-p-cerrar").addEventListener("click", prueba("PRUEBA PINZA CERRAR"));
  $("btn-p-subir").addEventListener("click", prueba("PRUEBA BRAZO SUBIR"));
  $("btn-p-bajar").addEventListener("click", prueba("PRUEBA BRAZO BAJAR"));
  $("btn-p-girar").addEventListener("click", prueba("PRUEBA GIRAR 90"));
  $("btn-p-parar").addEventListener("click", () => enviar("PARADA"));

  // ---------------------------------------------------------------------------
  // Medidas y tabla de parámetros
  // ---------------------------------------------------------------------------
  const pintarParams = () => {
    document.querySelectorAll<HTMLInputElement>(".medidas input[data-p]").forEach((i) => {
      if (document.activeElement !== i && params.has(i.dataset.p!)) i.value = String(Number(params.get(i.dataset.p!)));
    });
    document.querySelectorAll<HTMLSelectElement>("#paso-ranuras select").forEach((s) => {
      if (params.has(s.dataset.p!)) s.value = params.get(s.dataset.p!)!;
    });
    const t = $("tabla-param");
    t.replaceChildren(...[...params.entries()].flatMap(([k, v]) => {
      const l = document.createElement("label");
      l.textContent = k;
      l.htmlFor = `par-${k}`;
      const i = document.createElement("input");
      i.id = `par-${k}`;
      i.value = String(Number(v));
      i.dataset.p = k;
      i.dataset.orig = i.value;
      i.addEventListener("input", () => i.classList.toggle("cambiado", i.value !== i.dataset.orig));
      return [l, i];
    }));
  };
  $("btn-suelo-no").addEventListener("click", async () => {
    if (!exigir()) return;
    await guardar({ leerTarjeta: 0 });
    avisar("Guardado: el robot no irá a leer la tarjeta (estima el estado del territorio). Calibra el blanco con una hoja de papel y los 3 cubos.");
  });
  $("btn-suelo-si").addEventListener("click", async () => {
    if (!exigir()) return;
    await guardar({ leerTarjeta: 1 });
  });
  $("btn-medidas").addEventListener("click", () => {
    if (!exigir()) return;
    const v: Record<string, string> = {};
    document.querySelectorAll<HTMLInputElement>(".medidas input[data-p]").forEach((i) => {
      if (i.value !== "" && !Number.isNaN(Number(i.value))) v[i.dataset.p!] = i.value;
    });
    guardar(v);
  });
  $("btn-param-leer").addEventListener("click", () => enviar("PARAM"));
  $("btn-param-guardar").addEventListener("click", () => {
    if (!exigir()) return;
    const v: Record<string, string> = {};
    document.querySelectorAll<HTMLInputElement>("#tabla-param input.cambiado").forEach((i) => (v[i.dataset.p!] = i.value));
    if (Object.keys(v).length === 0) { avisar("No hay cambios"); return; }
    guardar(v);
  });
  $("btn-param-defecto").addEventListener("click", () => {
    if (exigir() && confirm("¿Volver a los valores por defecto de config.h? Se pierden los ajustes guardados.")) enviar("PARAM_DEFECTO");
  });
  $<HTMLInputElement>("sen-activo").addEventListener("change", (e) => sensores((e.target as HTMLInputElement).checked && visible));

  // ---------------------------------------------------------------------------
  return {
    alEvento(ev) {
      const c = ev.campos;
      switch (ev.tipo) {
        case "PARAM": {
          const [k, v] = Object.entries(c)[0] ?? [];
          if (k) params.set(k, v);
          return true;
        }
        case "REF": {
          const cl = c.clase as Clase;
          if ((CLASES as readonly string[]).includes(cl)) {
            refs.set(cl, { r: Number(c.r), g: Number(c.g), b: Number(c.b), c: Number(c.c) });
            if (c.cal === "1") calibradas.add(cl); else calibradas.delete(cl);
            pintarReferencias();
          }
          return true;
        }
        case "CAL":
          enviar("REFS").catch(() => undefined);
          return false;
        case "PARAM_FIN":
          pintarParams();
          pintarReferencias();
          return true;
        case "MOVIDO":
          ultimoMovido = c;
          if (c.motor === motorProbado) {
            const paso = document.querySelector<HTMLElement>(`.paso[data-motor="${c.motor}"] .estado`);
            if (paso) paso.textContent = `Pulsos medidos: ${c.pulsos}.`;
          }
          return false;
        case "GIRO_AUTO":
          $("est-giro").textContent = c.giroscopio === "0"
            ? "⚠ No se detecta el giroscopio: revisa su cable, o responde «No» si el robot no tiene."
            : c.fiable === "0"
              ? "⚠ El robot apenas ha girado: completa antes los pasos 1 y 2."
              : `✔ Giroscopio correcto${c.cambiado === "1" ? " (signo corregido y guardado)" : ""}: ${c.delta}° medidos.`;
          $("paso-360").hidden = c.giroscopio !== "0";
          return false;
        case "MOTORES_AUTO": {
          if (c.ok !== "1") { $("est-motores").textContent = "⚠ Fallo: el robot no se ha movido bien. Completa los pasos 1 y 2 y vuelve a intentarlo."; return false; }
          const vi = Number(c.vmaxIzq), vd = Number(c.vmaxDer);
          const dif = Math.abs(vi - vd) / Math.max(vi, vd) * 100;
          $("est-motores").textContent = `✔ Guardado. Velocidad máx.: izq. ${vi} cm/s, der. ${vd} cm/s` +
            (dif > 15 ? ` — un motor es ${dif.toFixed(0)} % más débil: el regulador lo compensa, pero revisa la oruga (¿tensa, rozando?).` : ".");
          enviar("PARAM").catch(() => undefined);
          return false;
        }
        case "PRUEBA":
          if (esperandoDist && c.avanzar_cm) $("est-dist").textContent = "Mide la distancia real y escríbela aquí:";
          return false;
      }
      return false;
    },
    alSensores(s) {
      ultimoSen = s;
      const txt = (id: string, v: string | undefined, suf = "") => ($(id).textContent = v === undefined ? "—" : v + suf);
      txt("s-ei", s.ei); txt("s-ed", s.ed); txt("s-ep", s.ep); txt("s-eb", s.eb);
      txt("s-rum", s.rum, s.giro === "0" ? "° (sin giroscopio)" : "°");
      txt("s-us", s.us === "999" ? "libre" : s.us, s.us === "999" ? "" : " cm");
      txt("j-ep", s.ep); txt("j-eb", s.eb);
      $("paso-360").hidden = s.giro !== "0";
      const lin = Number(s.lin ?? 0);
      $("s-l1").classList.toggle("negro", (lin & 1) !== 0);
      $("s-l2").classList.toggle("negro", (lin & 2) !== 0);
      const cl = s.cl ?? "INDEFINIDO";
      $("s-muestra").style.background = COLOR_CLASE[cl] ?? "transparent";
      const ct = s.ct;
      $("s-clase").textContent = (NOMBRE_CLASE[cl] ?? cl) + (ct ? ` · tarjeta: ${NOMBRE_CLASE[ct] ?? ct}` : "");
      $("s-raw").textContent = `Color bruto: R ${s.cr} · V ${s.cg} · A ${s.cb} · C ${s.cc}`;
      if (s.cr !== undefined) pintarDiagnostico({ r: Number(s.cr), g: Number(s.cg), b: Number(s.cb), c: Number(s.cc) });
      senal = s.csn ?? "?";
      const dist = document.getElementById("dc-distancia");
      if (dist && s.csn) {
        const gan = `ganancia ×${s.cgn ?? 1}`;
        if (s.csn === "D") { dist.textContent = `Distancia del sensor: DEMASIADO LEJOS (señal débil incluso a ${gan}). Acércalo a 0,5-2 cm del objeto.`; dist.className = "dc-distancia mal"; }
        else if (s.csn === "S") { dist.textContent = "Distancia del sensor: DEMASIADO CERCA (saturado). Aléjalo un poco (0,5-2 cm)."; dist.className = "dc-distancia mal"; }
        else { dist.textContent = `Distancia del sensor: bien (${gan}${s.cgn === "16" ? ", algo lejos" : ""}).`; dist.className = "dc-distancia ok"; }
      }
    },
    alMostrar(v) {
      visible = v;
      sensores(v && $<HTMLInputElement>("sen-activo").checked).catch(() => undefined);
      if (v) { enviar("PARAM").catch(() => undefined); enviar("REFS").catch(() => undefined); }
    },
    alConectar() {
      params.clear();
      if (visible) { sensores($<HTMLInputElement>("sen-activo").checked); }
      setTimeout(() => enviar("PARAM").catch(() => undefined), 900);
    },
  };
}
