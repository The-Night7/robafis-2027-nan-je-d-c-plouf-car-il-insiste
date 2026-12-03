// =============================================================================
//  Ecolocalización: pilotar el robot mirando solo la pantalla (y escuchando)
// =============================================================================
//  - Vista del terreno (130 x 110 cm) con el robot en su posición estimada.
//  - Ecos del ultrasonido dibujados como ARCOS: el haz mide unos ±12°, un eco
//    solo dice «hay algo a d cm en algún punto del haz». Los arcos de varias
//    medidas se cruzan y dibujan el contorno del obstáculo. Se desvanecen en 20 s.
//  - Líneas negras pisadas por el sigue-líneas y cubos vistos por el sensor de
//    color, marcados en el mapa.
//  - Radar centrado en el robot (adelante = arriba) y sónar sonoro tipo sensor
//    de aparcamiento.
// =============================================================================

import { parametroRobot } from "./puesta";
import type { Evento } from "./protocolo";

type Enviar = (linea: string) => Promise<void>;

export interface MuestraEco { x: number; y: number; h: number; d: number; l: number; c: string }

const $ = <T extends HTMLElement = HTMLElement>(id: string) => document.getElementById(id) as T;

const ANCHO = 130, ALTO = 110;
const HAZ = 12;              // semiapertura del haz del ultrasonido (°)
const FRENTE_US = 10;        // el ultrasonido está ~10 cm delante del centro del robot
const DIST_COLOR = 15;       // punto que ve el sensor de color
const DIST_LINEA = 8;        // sigue-líneas
const SIN_ECO = 400;         // el ultrasonido mide hasta 4 m; 999 = ningún eco
const VIDA_ECO = 20000, VIDA_LINEA = 40000, VIDA_COLOR = 90000;
const COLOR_CUBO: Record<string, string> = { CUBO_AZUL: "#3d8bff", CUBO_AMARILLO: "#ffd23f", CUBO_ROJO: "#ff4d4d" };
const NOMBRE_COLOR: Record<string, string> = {
  CUBO_AZUL: "Cubo azul (agua)", CUBO_AMARILLO: "Cubo amarillo (energía)", CUBO_ROJO: "Cubo rojo (materiales)",
  SUELO_GRIS: "Suelo", SUELO_BLANCO: "Suelo", NEGRO: "Línea negra", INDEFINIDO: "—", "-": "— (en partido)",
};

/** Color según la distancia: rojo muy cerca → verde lejos */
export function colorDistancia(d: number): string {
  if (d < 12) return "#ff3b3b";
  if (d < 25) return "#ff8a1f";
  if (d < 50) return "#ffd23f";
  if (d < 100) return "#7ddc5a";
  return "#2fd1a8";
}

interface Eco { ox: number; oy: number; h: number; d: number; t: number }
interface Marca { x: number; y: number; t: number; color: string }

export interface Ecolocalizacion {
  alEco(m: MuestraEco): void;
  alMostrar(visible: boolean): void;
  alConectar(): void;
  alEvento(ev: Evento): void;
  ponerYacimientos(yac: string): void;
}

export function crearEcolocalizacion(enviar: Enviar, enReposo: () => boolean, conectado: () => boolean): Ecolocalizacion {
  const lienzo = $<HTMLCanvasElement>("eco-mapa");
  const radar = $<HTMLCanvasElement>("eco-radar");
  const ctx = lienzo.getContext("2d")!;
  const rctx = radar.getContext("2d")!;
  const ecos: Eco[] = [];
  const lineas: Marca[] = [];
  const colores: Marca[] = [];
  const rastro: Array<[number, number]> = [];
  let ultima: MuestraEco | null = null;
  let visible = false;
  let yacimientos = "???";

  // ---------------------------------------------------------------------------
  // Sonido (Web Audio): pitidos más rápidos y agudos al acercarse
  // ---------------------------------------------------------------------------
  let audio: AudioContext | null = null;
  let tono: OscillatorNode | null = null;
  let ganancia: GainNode | null = null;
  let proximoPitido = 0;
  const sonidoActivo = () => $<HTMLInputElement>("eco-sonido").checked;
  function pitido(freq: number, dur: number, vol = 0.15, tipo: OscillatorType = "sine") {
    if (!audio) return;
    const o = audio.createOscillator(), g = audio.createGain();
    o.type = tipo;
    o.frequency.value = freq;
    g.gain.setValueAtTime(vol, audio.currentTime);
    g.gain.exponentialRampToValueAtTime(0.0001, audio.currentTime + dur);
    o.connect(g).connect(audio.destination);
    o.start();
    o.stop(audio.currentTime + dur);
  }
  function tonoContinuo(on: boolean, freq = 1400) {
    if (!audio) return;
    if (on && !tono) {
      tono = audio.createOscillator();
      ganancia = audio.createGain();
      tono.type = "square";
      ganancia.gain.value = 0.06;
      tono.connect(ganancia).connect(audio.destination);
      tono.start();
    }
    if (tono) tono.frequency.value = freq;
    if (!on && tono) { tono.stop(); tono = null; ganancia = null; }
  }
  function sonar(t: number) {
    if (!sonidoActivo() || !visible || !ultima || !conectado()) { tonoContinuo(false); return; }
    const d = ultima.d;
    if (d < 8) { tonoContinuo(true, 1500); return; }
    tonoContinuo(false);
    if (d >= 100) return;
    if (t >= proximoPitido) {
      pitido(1300 - d * 7, 0.07);
      proximoPitido = t + 70 + (d / 100) * 650;
    }
  }
  $<HTMLInputElement>("eco-sonido").addEventListener("change", (e) => {
    if ((e.target as HTMLInputElement).checked && !audio) audio = new AudioContext();
    if (audio?.state === "suspended") audio.resume();
    if (!(e.target as HTMLInputElement).checked) tonoContinuo(false);
  });

  // ---------------------------------------------------------------------------
  // Mandos en pantalla (mantener pulsado) y botones
  // ---------------------------------------------------------------------------
  let mando: { v: number; w: number } | null = null;
  let tMando = 0;
  const escala = () => Number($<HTMLInputElement>("manual-vel")?.value ?? 60) / 100;
  document.querySelectorAll<HTMLButtonElement>("[data-eco-mov]").forEach((b) => {
    const [v, w] = b.dataset.ecoMov!.split(",").map(Number);
    const empezar = (e: Event) => {
      e.preventDefault();
      if (!enReposo()) return;
      mando = { v: v * 22 * escala(), w: w * 110 * escala() };
      b.classList.add("pulsado");
    };
    const parar = () => {
      if (mando) enviar("MANUAL 0 0").catch(() => undefined);
      mando = null;
      b.classList.remove("pulsado");
    };
    b.addEventListener("pointerdown", empezar);
    b.addEventListener("pointerup", parar);
    b.addEventListener("pointerleave", parar);
    b.addEventListener("pointercancel", parar);
  });
  document.querySelectorAll<HTMLButtonElement>("[data-eco-act]").forEach((b) => {
    const [motor, pwm] = b.dataset.ecoAct!.split(",");
    let intervalo = 0;
    const empezar = (e: Event) => {
      e.preventDefault();
      if (!enReposo()) return;
      enviar(`ACTUADOR ${motor} ${pwm}`).catch(() => undefined);
      intervalo = window.setInterval(() => enviar(`ACTUADOR ${motor} ${pwm}`).catch(() => undefined), 100);
      b.classList.add("pulsado");
    };
    const parar = () => {
      if (intervalo) { clearInterval(intervalo); intervalo = 0; enviar(`ACTUADOR ${motor} 0`).catch(() => undefined); }
      b.classList.remove("pulsado");
    };
    b.addEventListener("pointerdown", empezar);
    b.addEventListener("pointerup", parar);
    b.addEventListener("pointerleave", parar);
  });
  $("eco-escanear").addEventListener("click", () => {
    if (!enReposo()) return;
    $("eco-cal").hidden = true;
    enviar("ESCANEO 360");
  });

  // Calibración del giro sin giroscopio: las orugas patinan al pivotar, así que
  // el robot cree haber girado más de lo que gira. Se corrige la anchura de vía
  // efectiva (parámetro anchoVia), lo que arregla también los giros del partido.
  let giradoCalculado = 360;
  $("eco-cal-ok").addEventListener("click", () => { $("eco-cal").hidden = true; });
  $("eco-cal-aplicar").addEventListener("click", async () => {
    const real = Number($<HTMLInputElement>("eco-cal-real").value);
    const txt = $("eco-cal-res");
    if (!(real >= 90 && real <= 720)) { txt.textContent = "Escribe el ángulo real girado, en grados (por ejemplo 300)."; return; }
    const antes = parametroRobot("anchoVia", 17);
    const nuevo = (antes * giradoCalculado) / real;
    await enviar(`PARAM anchoVia=${nuevo.toFixed(2)}`);
    txt.textContent = `Corregido: anchura de vía ${antes.toFixed(2)} → ${nuevo.toFixed(2)} cm. Vuelve a escanear: ahora debería dar la vuelta completa.`;
    setTimeout(() => enviar("PARAM").catch(() => undefined), 500);
  });
  $("eco-borrar").addEventListener("click", () => { ecos.length = 0; lineas.length = 0; colores.length = 0; rastro.length = 0; });

  // ---------------------------------------------------------------------------
  // Dibujo
  // ---------------------------------------------------------------------------
  function dimensionar(c: HTMLCanvasElement, proporcion: number) {
    const dpr = window.devicePixelRatio || 1;
    const w = c.clientWidth;
    const h = w * proporcion;
    c.style.height = `${h}px`;
    if (c.width !== Math.round(w * dpr) || c.height !== Math.round(h * dpr)) {
      c.width = Math.round(w * dpr);
      c.height = Math.round(h * dpr);
    }
    return { w, h, dpr };
  }

  function dibujarMapa(ahora: number) {
    const { w, dpr } = dimensionar(lienzo, ALTO / ANCHO);
    const k = (w / ANCHO) * dpr;
    const c = ctx;
    c.setTransform(k, 0, 0, -k, 0, ALTO * k);   // y hacia arriba, nuestra colonia abajo
    c.fillStyle = "#07131f";
    c.fillRect(0, 0, ANCHO, ALTO);
    // rejilla de 10 cm
    c.strokeStyle = "rgba(80, 160, 200, 0.10)";
    c.lineWidth = 0.2;
    for (let x = 10; x < ANCHO; x += 10) { c.beginPath(); c.moveTo(x, 0); c.lineTo(x, ALTO); c.stroke(); }
    for (let y = 10; y < ALTO; y += 10) { c.beginPath(); c.moveTo(0, y); c.lineTo(ANCHO, y); c.stroke(); }
    // terreno conocido
    c.strokeStyle = "rgba(170, 210, 235, 0.55)";
    c.lineWidth = 0.6;
    c.strokeRect(0.5, 0.5, ANCHO - 1, ALTO - 1);
    c.beginPath(); c.moveTo(0, 35); c.lineTo(ANCHO, 35); c.moveTo(0, 75); c.lineTo(ANCHO, 75); c.stroke();
    c.fillStyle = "rgba(255, 80, 80, 0.07)";
    c.fillRect(0, 75, ANCHO, 35);   // colonia rival: prohibida
    const LETRA: Record<string, string> = { A: "#3d8bff", E: "#ffd23f", M: "#ff4d4d" };
    [30, 65, 100].forEach((cx, i) => {
      const col = LETRA[yacimientos[i]];
      if (col) { c.fillStyle = col; c.globalAlpha = 0.12; c.fillRect(cx - 10, 45, 20, 20); c.globalAlpha = 1; }
      c.strokeRect(cx - 10, 45, 20, 20);
    });
    for (let i = 0; i < 5; i++) c.strokeRect(12.5 + i * 22.5, 10, 15, 15);
    // rastro del robot
    if (rastro.length > 1) {
      c.strokeStyle = "rgba(120, 180, 255, 0.35)";
      c.lineWidth = 0.4;
      c.beginPath();
      rastro.forEach(([x, y], i) => (i ? c.lineTo(x, y) : c.moveTo(x, y)));
      c.stroke();
    }
    // ecos (arcos)
    for (const e of ecos) {
      const edad = (ahora - e.t) / VIDA_ECO;
      if (edad >= 1) continue;
      const a = (e.h * Math.PI) / 180;
      c.strokeStyle = colorDistancia(e.d);
      c.globalAlpha = 0.85 * (1 - edad);
      c.lineWidth = 0.9;
      c.beginPath();
      c.arc(e.ox, e.oy, Math.max(e.d, 0.5), a - (HAZ * Math.PI) / 180, a + (HAZ * Math.PI) / 180);
      c.stroke();
    }
    c.globalAlpha = 1;
    // líneas negras pisadas
    for (const m of lineas) {
      const edad = (ahora - m.t) / VIDA_LINEA;
      if (edad >= 1) continue;
      c.fillStyle = `rgba(235, 240, 255, ${0.8 * (1 - edad)})`;
      c.fillRect(m.x - 0.5, m.y - 0.5, 1, 1);
    }
    // cubos vistos
    for (const m of colores) {
      const edad = (ahora - m.t) / VIDA_COLOR;
      if (edad >= 1) continue;
      c.globalAlpha = 1 - edad * 0.7;
      c.fillStyle = m.color;
      c.fillRect(m.x - 1.25, m.y - 1.25, 2.5, 2.5);
      c.strokeStyle = "#fff";
      c.lineWidth = 0.25;
      c.strokeRect(m.x - 1.25, m.y - 1.25, 2.5, 2.5);
    }
    c.globalAlpha = 1;
    // robot + haz en directo
    if (ultima) {
      const u = ultima, a = (u.h * Math.PI) / 180;
      const ox = u.x + FRENTE_US * Math.cos(a), oy = u.y + FRENTE_US * Math.sin(a);
      const alcance = u.d < SIN_ECO ? u.d : 150;
      const g = c.createRadialGradient(ox, oy, 0, ox, oy, alcance);
      const col = u.d < SIN_ECO ? colorDistancia(u.d) : "#2fd1a8";
      g.addColorStop(0, col + "55");
      g.addColorStop(1, col + (u.d < SIN_ECO ? "22" : "05"));
      c.fillStyle = g;
      c.beginPath();
      c.moveTo(ox, oy);
      c.arc(ox, oy, alcance, a - (HAZ * Math.PI) / 180, a + (HAZ * Math.PI) / 180);
      c.closePath();
      c.fill();
      c.save();
      c.translate(u.x, u.y);
      c.rotate(a);
      c.fillStyle = "#3d6bff";
      c.fillRect(-10, -10.5, 21, 21);
      c.fillStyle = "#cfe0ff";
      c.beginPath(); c.moveTo(9, 0); c.lineTo(1, 5); c.lineTo(1, -5); c.closePath(); c.fill();
      // pinza
      c.strokeStyle = "#cfe0ff"; c.lineWidth = 0.8;
      c.beginPath(); c.moveTo(11, 4); c.lineTo(17, 4); c.moveTo(11, -4); c.lineTo(17, -4); c.stroke();
      c.restore();
    }
    // texto
    c.setTransform(dpr, 0, 0, dpr, 0, 0);
    c.fillStyle = "rgba(170, 210, 235, 0.7)";
    c.font = "11px system-ui, sans-serif";
    c.fillText("COLONIA RIVAL", 8, 16);
    c.fillText("NUESTRA COLONIA", 8, (lienzo.clientHeight || 0) - 8);
  }

  function dibujarRadar(ahora: number) {
    const { w, dpr } = dimensionar(radar, 1);
    const c = rctx;
    c.setTransform(dpr, 0, 0, dpr, 0, 0);
    const cx = w / 2, cy = w / 2, R = w / 2 - 6, MAX = 150;
    c.fillStyle = "#07131f";
    c.fillRect(0, 0, w, w);
    c.strokeStyle = "rgba(80, 200, 170, 0.25)";
    c.lineWidth = 1;
    c.fillStyle = "rgba(170, 210, 235, 0.6)";
    c.font = "10px system-ui, sans-serif";
    for (const r of [25, 50, 100, 150]) {
      c.beginPath(); c.arc(cx, cy, (r / MAX) * R, 0, 2 * Math.PI); c.stroke();
      c.fillText(`${r}`, cx + 3, cy - (r / MAX) * R + 11);
    }
    c.beginPath(); c.moveTo(cx, cy - R); c.lineTo(cx, cy + R); c.moveTo(cx - R, cy); c.lineTo(cx + R, cy); c.stroke();
    if (!ultima) return;
    const h0 = ultima.h, x0 = ultima.x, y0 = ultima.y;
    // ecos en coordenadas del robot (adelante = arriba)
    for (const e of ecos) {
      const edad = (ahora - e.t) / VIDA_ECO;
      if (edad >= 1) continue;
      for (let da = -HAZ; da <= HAZ; da += 3) {
        const a = ((e.h + da) * Math.PI) / 180;
        const px = e.ox + e.d * Math.cos(a) - x0, py = e.oy + e.d * Math.sin(a) - y0;
        const rel = Math.atan2(py, px) - (h0 * Math.PI) / 180;
        const dist = Math.hypot(px, py);
        if (dist > MAX) continue;
        c.fillStyle = colorDistancia(e.d);
        c.globalAlpha = 0.8 * (1 - edad);
        c.fillRect(cx - Math.sin(rel) * (dist / MAX) * R - 1.5, cy - Math.cos(rel) * (dist / MAX) * R - 1.5, 3, 3);
      }
    }
    c.globalAlpha = 1;
    // haz en directo
    const d = Math.min(ultima.d, MAX);
    const col = ultima.d < SIN_ECO ? colorDistancia(ultima.d) : "#2fd1a8";
    c.fillStyle = col + "40";
    c.beginPath();
    c.moveTo(cx, cy);
    c.arc(cx, cy, (d / MAX) * R, -Math.PI / 2 - (HAZ * Math.PI) / 180, -Math.PI / 2 + (HAZ * Math.PI) / 180);
    c.closePath();
    c.fill();
    // barrido animado
    const ang = ((ahora / 1200) % 1) * 2 * Math.PI;
    c.strokeStyle = "rgba(47, 209, 168, 0.35)";
    c.beginPath(); c.moveTo(cx, cy); c.lineTo(cx + Math.sin(ang) * R, cy - Math.cos(ang) * R); c.stroke();
    c.fillStyle = "#3d6bff";
    c.fillRect(cx - 6, cy - 6, 12, 12);
  }

  // ---------------------------------------------------------------------------
  // Diagnóstico: ¿llegan los datos? ¿el ultrasonido responde?
  // ---------------------------------------------------------------------------
  const historia: Array<[number, number]> = [];   // [instante, distancia] de los últimos 5 s
  let tUltimaEco = 0, tMostrado = 0;
  function diagnostico(ahora: number) {
    const el = $("eco-diag");
    let txt: string, clase: string;
    while (historia.length && ahora - historia[0][0] > 5000) historia.shift();
    if (!conectado()) { txt = "Sin conexión con el robot."; clase = ""; }
    else if (ahora - tUltimaEco > 1500) {
      txt = ahora - tMostrado < 2500 ? "Esperando los datos del robot…"
        : "⚠ El robot no envía datos de ecolocalización: su firmware es antiguo. Desconectar → subir ColonyAFIS.ino con Arduino → volver a conectar.";
      clase = ahora - tMostrado < 2500 ? "" : "mal";
    } else {
      const ds = historia.map(([, d]) => d);
      const conEco = ds.filter((d) => d < SIN_ECO);
      const porSeg = (historia.length / 5).toFixed(0);
      if (historia.length >= 20 && conEco.length === 0) {
        txt = "⚠ El ultrasonido no recibe ningún eco (nada delante a menos de 4 m, o sensor sin respuesta). Prueba: pon la mano a 20 cm delante del sensor; si no cambia, revisa el cable del puerto 7.";
        clase = "mal";
      } else if (historia.length >= 20 && conEco.length === ds.length && Math.max(...ds) - Math.min(...ds) < 2 && ds[0] < 15) {
        txt = `⚠ El ultrasonido ve siempre ${ds[0]} cm: una pieza del robot (brazo, pinza, cable) está delante del sensor. Sube el brazo o despeja el sensor.`;
        clase = "mal";
      } else {
        txt = `✔ Ultrasonido OK · ${porSeg} medidas/s · ${conEco.length ? `eco entre ${Math.min(...conEco)} y ${Math.max(...conEco)} cm` : "nada delante ahora"}`;
        clase = "ok";
      }
    }
    if (el.textContent !== txt) el.textContent = txt;
    el.className = `eco-diag ${clase}`;
  }

  function hud() {
    const u = ultima;
    const dist = $("eco-distancia");
    if (!u) { dist.textContent = "—"; return; }
    if (u.d >= SIN_ECO) { dist.textContent = "Sin eco"; dist.style.color = "#2fd1a8"; }
    else { dist.textContent = `${u.d} cm`; dist.style.color = colorDistancia(u.d); }
    $("eco-aviso").hidden = !(u.d < 15);
    $("eco-linea-i").classList.toggle("negro", (u.l & 1) !== 0);
    $("eco-linea-d").classList.toggle("negro", (u.l & 2) !== 0);
    $("eco-color").textContent = NOMBRE_COLOR[u.c] ?? u.c;
    $("eco-color-muestra").style.background = COLOR_CUBO[u.c] ?? (u.c === "NEGRO" ? "#000" : "transparent");
    $("eco-pose").textContent = `x ${u.x.toFixed(0)} · y ${u.y.toFixed(0)} cm · rumbo ${u.h.toFixed(0)}°`;
    $("eco-brujula").style.transform = `rotate(${90 - u.h}deg)`;
  }

  function bucle(t: number) {
    if (visible) {
      const ahora = performance.now();
      dibujarMapa(ahora);
      dibujarRadar(ahora);
      hud();
      diagnostico(ahora);
      if (mando && t - tMando > 100 && conectado()) {
        tMando = t;
        enviar(`MANUAL ${mando.v.toFixed(1)} ${mando.w.toFixed(0)}`).catch(() => undefined);
      }
    }
    sonar(t);
    requestAnimationFrame(bucle);
  }
  requestAnimationFrame(bucle);

  return {
    alEco(m) {
      const ahora = performance.now();
      const a = (m.h * Math.PI) / 180;
      if (m.d < SIN_ECO) ecos.push({ ox: m.x + FRENTE_US * Math.cos(a), oy: m.y + FRENTE_US * Math.sin(a), h: m.h, d: m.d, t: ahora });
      if (m.l) {
        const lx = m.x + DIST_LINEA * Math.cos(a), ly = m.y + DIST_LINEA * Math.sin(a);
        lineas.push({ x: lx, y: ly, t: ahora, color: "#fff" });
        if (sonidoActivo() && visible && (!ultima || !ultima.l)) pitido(220, 0.05, 0.12, "triangle");
      }
      if (COLOR_CUBO[m.c]) {
        const cx = m.x + DIST_COLOR * Math.cos(a), cy = m.y + DIST_COLOR * Math.sin(a);
        const nuevo = !ultima || ultima.c !== m.c;
        const prev = colores[colores.length - 1];
        if (!prev || prev.color !== COLOR_CUBO[m.c] || Math.hypot(prev.x - cx, prev.y - cy) > 2) colores.push({ x: cx, y: cy, t: ahora, color: COLOR_CUBO[m.c] });
        else prev.t = ahora;
        if (nuevo && sonidoActivo() && visible) { pitido(660, 0.12, 0.12); setTimeout(() => pitido(990, 0.15, 0.12), 110); }
      }
      const u = rastro[rastro.length - 1];
      if (!u || Math.hypot(u[0] - m.x, u[1] - m.y) > 1) { rastro.push([m.x, m.y]); if (rastro.length > 800) rastro.shift(); }
      while (ecos.length && ahora - ecos[0].t > VIDA_ECO) ecos.shift();
      while (lineas.length > 600 || (lineas.length && ahora - lineas[0].t > VIDA_LINEA)) lineas.shift();
      while (colores.length > 300) colores.shift();
      tUltimaEco = ahora;
      historia.push([ahora, m.d]);
      ultima = m;
    },
    alMostrar(v) {
      if (v && !visible) tMostrado = performance.now();
      visible = v;
      if (conectado()) enviar(v ? "ECO 1" : "ECO 0").catch(() => undefined);
      if (!v) tonoContinuo(false);
    },
    alConectar() {
      tMostrado = performance.now();
      if (visible) setTimeout(() => enviar("ECO 1").catch(() => undefined), 600);
    },
    ponerYacimientos(v) { yacimientos = v; },
    alEvento(ev) {
      // fin de un ESCANEO: ¿ha dado de verdad la vuelta completa?
      if (ev.tipo !== "PRUEBA" || ev.campos.escaneo === undefined) return;
      giradoCalculado = Number(ev.campos.escaneo) || 360;
      $("eco-cal-calc").textContent = `${giradoCalculado}°`;
      $("eco-cal").hidden = false;
    },
  };
}
