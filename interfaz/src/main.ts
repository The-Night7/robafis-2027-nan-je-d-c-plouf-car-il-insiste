// =============================================================================
//  Interfaz del gobernador ColonyAFIS
// =============================================================================
import { conectarBle, conectarSerie, UUIDS_BLE_DEFECTO, type Enlace, type UuidsBle } from "./conexion";
import { crearSimulador } from "./simulador";
import { Mapa } from "./mapa";
import { crearPuesta, senalColor } from "./puesta";
import { crearMando } from "./mando";
import { crearEcolocalizacion } from "./eco";
import {
  analizarLinea, describirEvento, prosperidad, COSTE, INFRAS, NOMBRE_ESTADO, NOMBRE_INFRA, NOMBRE_RECURSO,
  PUNTOS, ESTADOS, RECURSOS, type EstadoTerritorio, type Evento, type Modo, type Telemetria,
} from "./protocolo";

const $ = <T extends HTMLElement = HTMLElement>(id: string) => document.getElementById(id) as T;

// -----------------------------------------------------------------------------
// Estado de la interfaz
// -----------------------------------------------------------------------------
let enlace: Enlace | null = null;
let tel: Telemetria | null = null;
let ultimoTel = 0;
let modo: Modo = "DESCONECTADO";
let detectado = "—";
const diario: Array<{ hora: string; t: string; tipo: string; texto: string }> = [];
const bonus = { lanzamiento: false, recogida: false, deposito: false, construccion: false, estado: false };
const mapa = new Mapa($<HTMLCanvasElement>("mapa"));

// -----------------------------------------------------------------------------
// Utilidades
// -----------------------------------------------------------------------------
let temporizadorAviso = 0;
function avisar(txt: string, ms = 4500) {
  const a = $("aviso");
  a.textContent = txt;
  a.hidden = false;
  clearTimeout(temporizadorAviso);
  temporizadorAviso = window.setTimeout(() => (a.hidden = true), ms);
}

function mmss(s: number) {
  s = Math.max(0, Math.round(s));
  return `${String(Math.floor(s / 60)).padStart(2, "0")}:${String(s % 60).padStart(2, "0")}`;
}

async function enviar(linea: string) {
  if (!enlace) { avisar("No hay conexión con el robot"); return; }
  try {
    await enlace.enviar(linea);
    if (linea !== "PING") bruto(`> ${linea}`);
  } catch (e) {
    avisar(`Error de envío: ${(e as Error).message}`);
  }
}

const lineasBrutas: string[] = [];
function bruto(l: string) {
  lineasBrutas.push(l);
  if (lineasBrutas.length > 80) lineasBrutas.shift();
  const pre = $("bruto");
  if (!$("vista-mantenimiento").hidden) {
    pre.textContent = lineasBrutas.join("\n");
    pre.scrollTop = pre.scrollHeight;
  }
}

// -----------------------------------------------------------------------------
// Recepción
// -----------------------------------------------------------------------------
function recibir(linea: string) {
  const m = analizarLinea(linea);
  if (m.clase === "TEL") {
    tel = m.tel;
    ultimoTel = performance.now();
    modo = m.tel.m;
    mapa.actualizar(m.tel);
    eco.ponerYacimientos(m.tel.yac);
    pintar();
    return;
  }
  if (m.clase === "SEN") { puesta.alSensores(m.sen); return; }
  if (m.clase === "ECO") { eco.alEco(m.eco); return; }
  bruto(linea);
  if (m.clase === "EV") alEvento(m.ev);
}

// Problemas de la puesta a punto, mostrados de forma permanente
const problemas = { ajustes: false, giro: false, color: false, coloresFaltan: 0, coloresTotal: 9 };
function pintarProblemas() {
  const l: string[] = [];
  if (problemas.ajustes) l.push("<b>Ajustes por defecto</b>: el robot no ha pasado la puesta a punto (o el firmware acaba de cambiar). Pestaña «Puesta a punto»: asistente pasos 1 a 9 y calibración de las orugas antes de jugar.");
  if (problemas.color) l.push("<b>Sensor de color no detectado</b>: el robot no podrá identificar los cubos ni la tarjeta.");
  else if (problemas.coloresFaltan > 0) l.push(`<b>Colores sin calibrar (faltan ${problemas.coloresFaltan} de ${problemas.coloresTotal})</b>: el robot usa valores aproximados y confundirá los colores. «Puesta a punto» → Calibración de colores, con el brazo abajo y cada muestra bajo el sensor.`);
  const b = $("avisos-robot");
  b.hidden = l.length === 0 || !enlace;
  b.innerHTML = `<ul>${l.map((x) => `<li>${x}</li>`).join("")}</ul>`;
}

function alEvento(ev: Evento) {
  const c = ev.campos;
  if (ev.tipo === "HOLA" || ev.tipo === "ESTADO") {
    if (c.ajustes !== undefined) problemas.ajustes = c.ajustes === "0";
    if (c.giro !== undefined) problemas.giro = c.giro === "0";
    if (c.color !== undefined) problemas.color = c.color === "0";
    if (c.colores !== undefined) {
      // necesarios: los 3 cubos (bits 3-5), una referencia de blanco (gris 0 o blanco 1)
      // y, si el sensor ve el suelo, las 5 tarjetas (bits 6-10)
      const m = Number(c.colores);
      const necesarios = [3, 4, 5, ...(c.tarjeta === "0" ? [] : [6, 7, 8, 9, 10])];
      problemas.coloresFaltan = necesarios.filter((i) => !((m >> i) & 1)).length + ((m & 3) ? 0 : 1);
      problemas.coloresTotal = necesarios.length + 1;
    }
    pintarProblemas();
  }
  eco.alEvento(ev);
  if (ev.tipo === "PARAM_OK") { problemas.ajustes = false; pintarProblemas(); }
  if (ev.tipo === "CAL") setTimeout(() => enviar("ESTADO"), 300);   // actualiza la máscara de colores
  if (puesta.alEvento(ev)) return;   // parámetros: no van al diario
  switch (ev.tipo) {
    case "INICIO":
      Object.keys(bonus).forEach((k) => (bonus[k as keyof typeof bonus] = false));
      bonus.lanzamiento = true;
      detectado = "—";
      mapa.limpiarRastro();
      break;
    case "DETECTADO": detectado = NOMBRE_RECURSO[c.tipo] ?? c.tipo; break;
    case "RECOGIDO": bonus.recogida = true; break;
    case "DEPOSITADO": bonus.deposito = true; break;
    case "CONSTRUIDO": bonus.construccion = true; break;
    case "TERRITORIO": if (c.fuente === "TARJETA") bonus.estado = true; break;
    case "CONF_OK": $("conf-estado").textContent = "✔ Configuración recibida por el robot"; break;
    case "PARADA": if (c.motivo && c.motivo !== "GOBERNADOR") avisar(`Parada automática: ${describirEvento(ev).replace(/^PARADA DE EMERGENCIA /, "")}`, 12000); break;
    case "AUTOTEST_FIN": avisar(c.ok === "1" ? `Auto-test terminado en ${c.t} s ✔` : "Auto-test fallido"); break;
    case "ENLACE_PERDIDO": avisar("El robot ha perdido el enlace: pausa de seguridad"); break;
  }
  const texto = describirEvento(ev);
  diario.unshift({
    hora: new Date().toLocaleTimeString("es-ES"),
    t: tel ? mmss(tel.t) : "00:00",
    tipo: ev.tipo,
    texto,
  });
  if (diario.length > 500) diario.pop();
  pintarDiario();
  pintar();
}

// -----------------------------------------------------------------------------
// Pintado
// -----------------------------------------------------------------------------
function pintarDiario() {
  const ol = $("diario");
  ol.replaceChildren(...diario.slice(0, 120).map((e) => {
    const li = document.createElement("li");
    li.className = e.tipo;
    const time = document.createElement("time");
    time.textContent = e.t;
    time.title = e.hora;
    const span = document.createElement("span");
    span.textContent = e.texto;
    li.append(time, span);
    return li;
  }));
}

function pintar() {
  const conectado = enlace !== null;
  const sinDatos = conectado && performance.now() - ultimoTel > 2500;
  const m: Modo = conectado ? (tel ? modo : "REPOSO") : "DESCONECTADO";

  // Conexión
  const p = $("pastilla-enlace");
  p.textContent = !conectado ? "Desconectado" : sinDatos ? "Sin datos del robot" : enlace!.nombre;
  p.className = `pastilla ${!conectado ? "apagada" : sinDatos ? "mal" : "ok"}`;
  $("btn-serie").hidden = $("btn-ble").hidden = $("btn-sim").hidden = conectado;
  $("btn-desconectar").hidden = !conectado;

  // Botones según el modo (CDC: tras el inicio solo parada / reanudación / fin)
  const antes = conectado && (m === "REPOSO" || m === "FIN");
  document.querySelectorAll<HTMLInputElement | HTMLSelectElement | HTMLButtonElement>(
    "#tarjeta-prep select, #tarjeta-prep input, #tarjeta-prep button",
  ).forEach((el) => (el.disabled = !antes));
  if (antes) $<HTMLInputElement>("est-inicial").disabled = !$<HTMLInputElement>("est-conocida").checked;
  $<HTMLButtonElement>("btn-parada").disabled = !conectado;
  $<HTMLButtonElement>("btn-reanudar").disabled = m !== "PARADA";
  $<HTMLButtonElement>("btn-reanudar-col").disabled = m !== "PARADA";
  $<HTMLButtonElement>("btn-fin").disabled = !conectado || m === "REPOSO";
  document.querySelectorAll<HTMLButtonElement>("#vista-mantenimiento button:not(#btn-p-parar)")
    .forEach((b) => (b.disabled = !antes));
  $<HTMLButtonElement>("btn-p-parar").disabled = !conectado;

  // Marcador
  const modoEl = $("modo");
  const NOMBRE_MODO: Record<Modo, string> = {
    DESCONECTADO: "DESCONECTADO", REPOSO: "EN REPOSO", MARCHA: tel?.p ? "PAUSA (ENLACE)" : "EN MARCHA",
    PARADA: "PARADA", FIN: "TERMINADO",
  };
  modoEl.textContent = NOMBRE_MODO[m];
  modoEl.className = `modo ${m}`;
  $("crono").textContent = tel ? mmss(tel.r) : "--:--";

  const te: EstadoTerritorio = tel?.te ?? "DESCONOCIDO";
  const tep = $("te-pastilla");
  tep.textContent = NOMBRE_ESTADO[te];
  tep.className = `te ${te}`;
  $("barra-est").style.width = `${tel && te !== "DESCONOCIDO" ? tel.est : 0}%`;
  $("est-valor").textContent = tel && te !== "DESCONOCIDO" ? `≈ ${tel.est}` : "—";

  // Robot
  const ACCION: Record<string, string> = {
    REPOSO: "En reposo", RECOGER: "Recoger un recurso", DEPOSITAR: "Depositar", OBSERVAR: "Leer el estado del territorio",
    ESPERAR: "Esperar la reposición", NADA: "Sin acción útil", FIN: "Terminado",
  };
  $("d-accion").textContent = tel ? ACCION[tel.a] ?? tel.a : "—";
  $("d-detectado").textContent = detectado;
  $("d-carga").textContent = tel ? NOMBRE_RECURSO[tel.c] ?? tel.c : "—";
  const PINZA: Record<string, string> = { A: "Abierta", C: "Cerrada, sin cubo", K: "Sujeta un cubo", M: "Moviéndose…", "?": "Desconocida (se referencia al iniciar)" };
  const BRAZO: Record<string, string> = { U: "Arriba", D: "Abajo", M: "Moviéndose…", "?": "Desconocido (se referencia al iniciar)" };
  const dp = $("d-pinza"), db = $("d-brazo");
  if (tel) {
    const cubo = tel.pz === "K" && tel.c !== "NINGUNO" ? `<span class="cubo ${tel.c}"></span> ` : "";
    dp.innerHTML = `<span class="chip">${cubo}${PINZA[tel.pz] ?? tel.pz} <small>${tel.pp}</small></span>`;
    db.innerHTML = `<span class="chip">${BRAZO[tel.br] ?? tel.br} <small>${tel.bp}</small></span>`;
    dp.classList.toggle("alerta", tel.pz === "?");
    db.classList.toggle("alerta", tel.br === "?");
  } else {
    dp.textContent = db.textContent = "—";
  }
  const zonas: Record<string, string> = { ...NOMBRE_INFRA, OBSERVACION: "Observación", NINGUNA: "—" };
  $("d-zona").textContent = tel ? zonas[tel.z] ?? tel.z : "—";
  $("d-territorio").textContent = NOMBRE_ESTADO[te];
  const LET: Record<string, string> = { A: "Agua", E: "Energía", M: "Mat.", "?": "?" };
  $("d-yac").textContent = tel ? [...tel.yac].map((l) => LET[l] ?? l).join(" · ") : "? · ? · ?";
  $("d-ty").textContent = tel && tel.ty > 0 ? `${tel.ty} s / 20 s` : "—";
  $("d-us").textContent = tel ? (tel.us >= 999 ? "libre" : `${tel.us} cm`) : "—";

  // Colonia
  const inf = tel?.inf ?? [0, 0, 0, 0];
  const iEstado = Math.max(0, ESTADOS.indexOf(te === "DESCONOCIDO" ? "ESTABLE" : te));
  const filas = INFRAS.map((k, i) => {
    const d = tel?.dep[i] ?? [0, 0, 0];
    const cubos = RECURSOS.map((r, ri) =>
      `<span class="cubo ${r}"></span>`.repeat(Math.min(d[ri] ?? 0, 6))).join("");
    const coste = RECURSOS.map((r, ri) => `<span class="cubo ${r}" style="opacity:.35"></span>`.repeat(COSTE[k][ri])).join("");
    return `<tr><td>${NOMBRE_INFRA[k]}<br><small title="coste">${coste}</small></td><td>${inf[i] ?? 0}</td><td>${cubos || "—"}</td><td>${(inf[i] ?? 0) * PUNTOS[k][iEstado]}</td></tr>`;
  });
  const total = prosperidad(inf, te);
  $("tabla-infras").innerHTML = filas.join("") + `<tr><td><b>Total</b></td><td></td><td></td><td><b>${total}</b></td></tr>`;
  $("puntos").textContent = String(total);

  const B: Array<[keyof typeof bonus, string]> = [
    ["lanzamiento", "Lanzamiento sin intervención física (+1)"],
    ["recogida", "Recogida informada (+2)"],
    ["deposito", "Depósito informado (+2)"],
    ["construccion", "Construcción informada (+2)"],
    ["estado", "Estado del territorio detectado (+2)"],
  ];
  $("bonus").innerHTML = B.map(([k, t]) => `<li class="${bonus[k] ? "ok" : ""}">${t}</li>`).join("");
}

// -----------------------------------------------------------------------------
// Conexión
// -----------------------------------------------------------------------------
function alCerrar(motivo: string) {
  enlace = null;
  $("avisos-robot").hidden = true;
  tel = null;
  modo = "DESCONECTADO";
  avisar(motivo);
  pintar();
}

async function conectar(tipo: "serie" | "ble" | "sim") {
  try {
    if (tipo === "serie") enlace = await conectarSerie(recibir, alCerrar);
    else if (tipo === "ble") enlace = await conectarBle(leerUuids(), recibir, alCerrar);
    else enlace = crearSimulador(recibir);
    ultimoTel = performance.now();
    avisar(`Conectado: ${enlace.nombre}`);
    setTimeout(() => enviar("ESTADO"), 400);
    puesta.alConectar();
    eco.alConectar();
    // Diagnóstico: conectado pero sin telemetría
    const enlaceActual = enlace;
    setTimeout(() => {
      if (enlace === enlaceActual && performance.now() - ultimoTel > 4000 && !tel) {
        avisar("Conectado, pero el robot no envía datos. Comprueba: firmware cargado, robot encendido, " +
          "Monitor serie de Arduino cerrado, y para Bluetooth: módulo enchufado en la MegaPi.", 12000);
      }
    }, 4500);
  } catch (e) {
    const err = e as Error;
    if (err.name !== "NotFoundError") avisar(`No se pudo conectar: ${err.message}`, 15000);
  }
  pintar();
}

const puesta = crearPuesta(enviar, avisar, () => enlace !== null && (modo === "REPOSO" || modo === "FIN"));

const eco = crearEcolocalizacion(enviar, () => enlace !== null && (modo === "REPOSO" || modo === "FIN"), () => enlace !== null);
$("eco-parar").addEventListener("click", () => {
  if (modo === "MARCHA") parada();
  else { enviar("MANUAL 0 0"); enviar("ACTUADOR BRAZO 0"); enviar("ACTUADOR PINZA 0"); }
});

crearMando(enviar, () => modo, () => enlace !== null, () => parada());

// Latido: el robot se pone en pausa si no recibe nada durante 3 s (FAQ 18)
setInterval(() => { if (enlace) enlace.enviar("PING").catch(() => undefined); }, 500);
setInterval(pintar, 1000);

// -----------------------------------------------------------------------------
// BLE avanzado (guardado en el navegador)
// -----------------------------------------------------------------------------
function leerUuids(): UuidsBle {
  return {
    servicio: $<HTMLInputElement>("ble-serv").value.trim() || UUIDS_BLE_DEFECTO.servicio,
    escritura: $<HTMLInputElement>("ble-esc").value.trim() || UUIDS_BLE_DEFECTO.escritura,
    notificacion: $<HTMLInputElement>("ble-not").value.trim() || UUIDS_BLE_DEFECTO.notificacion,
  };
}
function cargarPreferencias() {
  let u = UUIDS_BLE_DEFECTO;
  try { u = { ...u, ...JSON.parse(localStorage.getItem("colonyafis.ble") ?? "{}") }; } catch { /* nada */ }
  $<HTMLInputElement>("ble-serv").value = u.servicio;
  $<HTMLInputElement>("ble-esc").value = u.escritura;
  $<HTMLInputElement>("ble-not").value = u.notificacion;
}
["ble-serv", "ble-esc", "ble-not"].forEach((id) =>
  $(id).addEventListener("change", () => {
    try { localStorage.setItem("colonyafis.ble", JSON.stringify(leerUuids())); } catch { /* nada */ }
  }));

// -----------------------------------------------------------------------------
// Acciones del gobernador
// -----------------------------------------------------------------------------
function ordenConf() {
  const est = $<HTMLInputElement>("est-conocida").checked ? Number($<HTMLInputElement>("est-inicial").value) : -1;
  if (est !== -1 && (est < 0 || est > 100 || Number.isNaN(est))) { avisar("Estabilidad inicial no válida"); return null; }
  const yac = [0, 1, 2].map((i) => $<HTMLSelectElement>(`yac${i}`).value).join("");
  return `CONF DUR=${$<HTMLSelectElement>("duracion").value} EST=${est} ESTR=${$<HTMLSelectElement>("estrategia").value} YAC=${yac}`;
}

async function iniciar(escenario: "PARTIDA" | "AUTOTEST") {
  const conf = ordenConf();
  if (!conf) return;
  await enviar(conf);                  // siempre se reenvía la configuración visible
  setTimeout(() => enviar(`INICIO ${escenario}`), 1500);   // tras la calibración del giroscopio
  $("conf-estado").textContent = "Calibrando el giroscopio… no tocar el robot";
}

function parada() { if (enlace) enviar("PARADA"); }

for (let i = 0; i < 3; i++) {
  const s = $<HTMLSelectElement>(`yac${i}`);
  s.innerHTML = `<option value="?">¿?</option><option value="A">Agua</option><option value="E">Energía</option><option value="M">Materiales</option>`;
}

$("btn-serie").addEventListener("click", () => conectar("serie"));
$("btn-ble").addEventListener("click", () => conectar("ble"));
$("btn-sim").addEventListener("click", () => conectar("sim"));
$("btn-desconectar").addEventListener("click", async () => { await enlace?.cerrar(); alCerrar("Desconectado"); });
$("est-conocida").addEventListener("change", pintar);
$("btn-conf").addEventListener("click", () => { const c = ordenConf(); if (c) enviar(c); });
$("btn-partida").addEventListener("click", () => iniciar("PARTIDA"));
$("btn-autotest").addEventListener("click", () => iniciar("AUTOTEST"));
$("btn-parada").addEventListener("click", parada);
$("btn-reanudar").addEventListener("click", () => enviar("REANUDAR"));
$("btn-reanudar-col").addEventListener("click", () => enviar("REANUDAR COLONIA"));
$("btn-fin").addEventListener("click", () => {
  if (modo !== "MARCHA" || confirm("¿Detener definitivamente la ejecución?")) enviar("FIN");
});

document.addEventListener("keydown", (e) => {
  const enCampo = (e.target as HTMLElement).closest("input, select, textarea");
  if (e.key === "Escape" || (e.code === "Space" && !enCampo)) {
    e.preventDefault();
    parada();
  }
});

// Pestañas
document.querySelectorAll<HTMLButtonElement>(".pestana").forEach((b) =>
  b.addEventListener("click", () => {
    document.querySelectorAll(".pestana").forEach((x) => x.classList.toggle("activa", x === b));
    $("vista-partido").hidden = b.dataset.pestana !== "partido";
    $("vista-mantenimiento").hidden = b.dataset.pestana !== "mantenimiento";
    $("vista-eco").hidden = b.dataset.pestana !== "eco";
    if (enlace) puesta.alMostrar(b.dataset.pestana === "mantenimiento");
    eco.alMostrar(b.dataset.pestana === "eco");
    $("bruto").textContent = lineasBrutas.join("\n");
  }));

// Mantenimiento
const CLASES: Array<[string, string, string]> = [
  ["SUELO_GRIS", "Suelo gris", "#c9ccd1"], ["SUELO_BLANCO", "Suelo blanco", "#ffffff"], ["NEGRO", "Línea negra", "#111"],
  ["CUBO_AZUL", "Cubo azul (agua)", "#2f7de1"], ["CUBO_AMARILLO", "Cubo amarillo (energía)", "#f2c230"],
  ["CUBO_ROJO", "Cubo rojo (materiales)", "#d6453d"], ["TARJ_VERDE", "Tarjeta verde", "#2e9e57"],
  ["TARJ_AMARILLA", "Tarjeta amarilla", "#e0b020"], ["TARJ_NARANJA", "Tarjeta naranja", "#f08a24"],
  ["TARJ_ROJA", "Tarjeta roja", "#c0392b"], ["TARJ_NEGRA", "Tarjeta negra", "#000"],
];
$("botones-cal").replaceChildren(...CLASES.map(([id, nombre, color]) => {
  const b = document.createElement("button");
  b.className = "sec";
  b.innerHTML = `<span class="muestra" style="background:${color}"></span>${nombre}`;
  b.dataset.clase = id;
  b.addEventListener("click", () => {
    const s = senalColor();
    if ((s === "D" || s === "S") && !confirm(`El sensor está ${s === "D" ? "demasiado LEJOS" : "demasiado CERCA"} de la muestra: la calibración será mala. ¿Calibrar de todos modos?`)) return;
    enviar(`CAL ${id}`);
  });
  return b;
}));
$("btn-refs").addEventListener("click", () => enviar("REFS"));
$("btn-borrar-cal").addEventListener("click", () => { if (confirm("¿Borrar la calibración de colores?")) enviar("BORRAR_CAL"); });
$("form-terminal").addEventListener("submit", (e) => {
  e.preventDefault();
  const i = $<HTMLInputElement>("terminal");
  if (i.value.trim()) enviar(i.value.trim());
  i.value = "";
});

// Exportación del diario (útil para el dossier de V&V)
$("btn-csv").addEventListener("click", () => {
  const filas = [["hora", "tiempo_partido", "evento", "descripcion"], ...[...diario].reverse().map((e) => [e.hora, e.t, e.tipo, e.texto])];
  const csv = filas.map((f) => f.map((c) => `"${c.replace(/"/g, '""')}"`).join(";")).join("\r\n");
  const a = document.createElement("a");
  a.href = URL.createObjectURL(new Blob(["﻿" + csv], { type: "text/csv;charset=utf-8" }));
  a.download = `colonyafis-diario-${new Date().toISOString().slice(0, 19).replace(/[:T]/g, "-")}.csv`;
  a.click();
  URL.revokeObjectURL(a.href);
});

cargarPreferencias();
pintar();
