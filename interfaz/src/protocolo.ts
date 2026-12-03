// =============================================================================
//  Protocolo de texto robot <-> gobernador y modelo de reglas del CDC
// =============================================================================

export type Recurso = "AGUA" | "ENERGIA" | "MATERIAL";
export type EstadoTerritorio = "ESTABLE" | "ALERTA" | "CRISIS" | "CRITICO" | "COLAPSO" | "DESCONOCIDO";
export type Infra = "HABITAT" | "GRANJA" | "INDUSTRIA" | "RECICLAJE";
export type Modo = "REPOSO" | "MARCHA" | "PARADA" | "FIN" | "DESCONECTADO";

export const INFRAS: Infra[] = ["HABITAT", "GRANJA", "INDUSTRIA", "RECICLAJE"];
export const RECURSOS: Recurso[] = ["AGUA", "ENERGIA", "MATERIAL"];
export const ESTADOS: EstadoTerritorio[] = ["ESTABLE", "ALERTA", "CRISIS", "CRITICO", "COLAPSO"];

export const NOMBRE_INFRA: Record<Infra, string> = {
  HABITAT: "Hábitat",
  GRANJA: "Granja",
  INDUSTRIA: "Industria",
  RECICLAJE: "Centro de reciclaje",
};
export const NOMBRE_RECURSO: Record<string, string> = {
  AGUA: "Agua",
  ENERGIA: "Energía",
  MATERIAL: "Materiales",
  NINGUNO: "—",
  DESCONOCIDO: "?",
};
export const NOMBRE_ESTADO: Record<EstadoTerritorio, string> = {
  ESTABLE: "Territorio estable",
  ALERTA: "Territorio en alerta",
  CRISIS: "Territorio en crisis",
  CRITICO: "Territorio crítico",
  COLAPSO: "Colapso del territorio",
  DESCONOCIDO: "Estado desconocido",
};

/** Coste de cada infraestructura [agua, energía, material] (CDC §2.2) */
export const COSTE: Record<Infra, [number, number, number]> = {
  HABITAT: [1, 0, 1],
  GRANJA: [2, 0, 0],
  INDUSTRIA: [0, 1, 2],
  RECICLAJE: [1, 1, 1],
};
/** Prosperidad según el estado al final del partido (CDC §2.4) */
export const PUNTOS: Record<Infra, number[]> = {
  HABITAT: [5, 5, 5, 5, 5],
  GRANJA: [3, 3, 3, 3, 3],
  INDUSTRIA: [12, 11, 9, 6, 3],
  RECICLAJE: [1, 1, 2, 3, 4],
};

export function estadoDeEstabilidad(s: number): EstadoTerritorio {
  if (s >= 71) return "ESTABLE";
  if (s >= 51) return "ALERTA";
  if (s >= 31) return "CRISIS";
  if (s >= 1) return "CRITICO";
  return "COLAPSO";
}

export function prosperidad(inf: number[], estado: EstadoTerritorio): number {
  const i = Math.max(0, ESTADOS.indexOf(estado === "DESCONOCIDO" ? "ESTABLE" : estado));
  return INFRAS.reduce((s, k, n) => s + (inf[n] ?? 0) * PUNTOS[k][i], 0);
}

// -----------------------------------------------------------------------------
// Mensajes recibidos
// -----------------------------------------------------------------------------
export interface Telemetria {
  t: number;          // s desde el inicio
  r: number;          // s restantes
  m: Modo;
  p: boolean;         // pausa por pérdida de enlace
  x: number; y: number; h: number;
  est: number;        // estabilidad estimada
  te: EstadoTerritorio;
  c: string;          // recurso transportado
  z: string;          // zona objetivo
  a: string;          // acción en curso
  yac: string;        // tipos de los yacimientos, p. ej. "A?M"
  inf: number[];      // infraestructuras construidas
  dep: number[][];    // cubos depositados por infraestructura [agua, energía, material]
  pts: number;
  us: number;
  lin: number;
  ty: number;         // s dentro del yacimiento
  pz: string;         // pinza: A abierta, C cerrada vacía, K con cubo, M moviéndose, ? desconocida
  pp: number;         // posición de la pinza (pulsos, 0 = abierta)
  br: string;         // brazo: U arriba, D abajo, M moviéndose, ? desconocido
  bp: number;         // posición del brazo (pulsos, 0 = arriba)
}

export interface Evento {
  tipo: string;
  campos: Record<string, string>;
}

export type Mensaje =
  | { clase: "TEL"; tel: Telemetria }
  | { clase: "EV"; ev: Evento }
  | { clase: "SEN"; sen: Record<string, string> }
  | { clase: "ECO"; eco: { x: number; y: number; h: number; d: number; l: number; c: string } }
  | { clase: "TXT"; texto: string };

function pares(tokens: string[]): Record<string, string> {
  const r: Record<string, string> = {};
  for (const t of tokens) {
    const i = t.indexOf("=");
    if (i > 0) r[t.slice(0, i)] = t.slice(i + 1);
  }
  return r;
}

export function analizarLinea(linea: string): Mensaje {
  const tokens = linea.trim().split(/\s+/);
  if (tokens[0] === "TEL") {
    const k = pares(tokens.slice(1));
    const num = (s: string | undefined, d = 0) => (s === undefined || s === "" ? d : Number(s));
    const tel: Telemetria = {
      t: num(k.t), r: num(k.r),
      m: (k.m as Modo) ?? "REPOSO",
      p: k.p === "1",
      x: num(k.x), y: num(k.y), h: num(k.h),
      est: num(k.est),
      te: (k.te as EstadoTerritorio) ?? "DESCONOCIDO",
      c: k.c ?? "NINGUNO",
      z: k.z ?? "NINGUNA",
      a: k.a ?? "",
      yac: k.yac ?? "???",
      inf: (k.inf ?? "0,0,0,0").split(",").map(Number),
      dep: (k.dep ?? "0.0.0/0.0.0/0.0.0/0.0.0").split("/").map((g) => g.split(".").map(Number)),
      pts: num(k.pts),
      us: num(k.us, 999),
      lin: num(k.lin),
      ty: num(k.ty),
      pz: k.pz ?? "?",
      pp: num(k.pp),
      br: k.br ?? "?",
      bp: num(k.bp),
    };
    return { clase: "TEL", tel };
  }
  if (tokens[0] === "ECO") {
    const k = pares(tokens.slice(1));
    return { clase: "ECO", eco: { x: Number(k.x ?? 0), y: Number(k.y ?? 0), h: Number(k.h ?? 0), d: Number(k.d ?? 999), l: Number(k.l ?? 0), c: k.c ?? "-" } };
  }
  if (tokens[0] === "SEN") return { clase: "SEN", sen: pares(tokens.slice(1)) };
  if (tokens[0] === "EV" && tokens.length >= 2) {
    return { clase: "EV", ev: { tipo: tokens[1], campos: pares(tokens.slice(2)) } };
  }
  return { clase: "TXT", texto: linea };
}

/** Qué significa cada parada automática y qué hacer */
export const MOTIVOS: Record<string, string> = {
  GOBERNADOR: "pedida desde la interfaz o el mando.",
  LINEA_LIMITE: "llegaba al borde del terreno o a la colonia rival. Recolocar → Reanudar desde la colonia.",
  GEOCERCA: "su posición estimada tocaba el borde. Recolocar → Reanudar desde la colonia.",
  LINEA_INESPERADA: "ve una línea donde no debería: posición perdida. Recolocar → Reanudar desde la colonia.",
  TIEMPO_YACIMIENTO: "casi 20 s en un yacimiento. Recolocar → Reanudar desde la colonia.",
  DOS_YACIMIENTOS: "tocaba dos yacimientos. Recolocar → Reanudar desde la colonia.",
  ORUGA_IZQ_AL_REVES: "la oruga izquierda va al revés de lo pedido: rehacer el paso 1 del asistente (Puesta a punto).",
  ORUGA_DER_AL_REVES: "la oruga derecha va al revés de lo pedido: rehacer el paso 2 del asistente (Puesta a punto).",
  ORUGA_IZQ_NO_SE_MUEVE: "la oruga izquierda no se mueve o su codificador no cuenta: pilas, cable del motor (6 hilos), paso 1 del asistente.",
  ORUGA_DER_NO_SE_MUEVE: "la oruga derecha no se mueve o su codificador no cuenta: pilas, cable del motor (6 hilos), paso 2 del asistente.",
};
const AVISOS: Record<string, string> = {
  ultrasonido_bloqueado: "El ultrasonido ve una pieza del robot en la salida (¿brazo o pinza delante?): se ignora en este partido. Mejor bajarlo o moverlo",
  sin_giroscopio_la_posicion_derivara: "Sin giroscopio: la posición derivará en cada giro (revisar su cable)",
  avance_timeout: "El robot no consigue avanzar (¿bloqueado? ¿orugas?)",
  giro_timeout: "El robot no consigue girar (¿bloqueado? ¿orugas?)",
  tarjeta_ilegible: "Tarjeta de estado ilegible: lo intentará más tarde",
  sin_trayecto_seguro: "No encuentra un trayecto seguro: revisar las medidas del robot",
};

/** Texto legible de un evento para el diario */
export function describirEvento(ev: Evento): string {
  const c = ev.campos;
  const rec = (s?: string) => NOMBRE_RECURSO[s ?? ""] ?? s ?? "?";
  const yac = (s?: string) => (s === undefined ? "?" : ["izquierdo", "central", "derecho"][Number(s)] ?? s);
  switch (ev.tipo) {
    case "HOLA": return `Robot conectado (giroscopio ${c.giro === "1" ? "OK" : "AUSENTE"}, sensor de color ${c.color === "1" ? "OK" : "AUSENTE"}, ajustes ${c.ajustes === "0" ? "POR DEFECTO" : "guardados"})`;
    case "CONF_OK": return `Configuración aceptada: ${c.dur} s, estabilidad ${c.est === "-1" ? "desconocida" : c.est}, estrategia ${c.estr}, yacimientos ${c.yac}`;
    case "CONF_ERR": return `Configuración rechazada (${c.txt})`;
    case "INICIO": return `Inicio: ${c.escenario === "AUTOTEST" ? "auto-test" : "partida estándar"}`;
    case "PARADA": {
      const m = c.motivo ?? c.txt ?? "";
      return `PARADA DE EMERGENCIA (${m})${MOTIVOS[m] ? " — " + MOTIVOS[m] : ""}`;
    }
    case "REANUDADO": return `Reanudación (${c.pos === "COLONIA" ? "desde la colonia" : "en el sitio"})`;
    case "FIN": return `Fin de la ejecución (${c.motivo ?? c.txt ?? ""})`;
    case "OBJETIVO": return c.zona ? `Zona objetivo: ${c.zona} con ${rec(c.tipo)}` : `Objetivo: yacimiento ${yac(c.yac)}`;
    case "DETECTADO": return `Recurso detectado: ${rec(c.tipo)} (yacimiento ${yac(c.yac)})`;
    case "RECOGIDO": return `Recurso recogido: ${rec(c.tipo)} (yacimiento ${yac(c.yac)})`;
    case "DEPOSITADO": return `Recurso depositado: ${rec(c.tipo)} en ${c.zona}`;
    case "CONSTRUIDO": return `Infraestructura construida: ${c.infra} (n.º ${c.n})`;
    case "TERRITORIO": return `Estado del territorio: ${c.estado} (${c.fuente === "TARJETA" ? "leído en la tarjeta" : "estimado"}, estabilidad ≈ ${c.est})`;
    case "VACIO": return `Yacimiento ${yac(c.yac)} vacío`;
    case "OCUPADO": return `Yacimiento ${yac(c.yac)} ocupado por el otro robot`;
    case "OBSTACULO": return "Obstáculo delante: espera";
    case "ENLACE_PERDIDO": return "Enlace perdido: robot en pausa de seguridad";
    case "ENLACE_RECUPERADO": return "Enlace recuperado";
    case "AUTOTEST_FIN": return c.ok === "1" ? `Auto-test TERMINADO con éxito (${c.t} s)` : "Auto-test FALLIDO";
    case "AVISO": return AVISOS[c.txt] ? `⚠ ${AVISOS[c.txt]}${c.d ? ` (${c.d} cm)` : ""}` : `Aviso: ${c.txt}`;
    case "CAL": return `Calibración ${c.clase}: R=${c.r} V=${c.g} A=${c.b} C=${c.c}`;
    case "COLOR": return `Color: ${c.clase} (R=${c.r} V=${c.g} A=${c.b} C=${c.c}, d=${c.d})`;
    case "REF": return `Referencia ${c.clase}: R=${c.r} V=${c.g} A=${c.b} C=${c.c}`;
    case "PRUEBA": return `Prueba: ${Object.entries(c).map(([k, v]) => `${k}=${v}`).join(" ")}`;
    case "ESTADO": return `Estado: ${Object.entries(c).map(([k, v]) => `${k}=${v}`).join(" ")}`;
    case "RECHAZADO": return `Orden rechazada (${c.txt})`;
    case "PARAM_OK": return "Parámetros guardados en el robot";
    case "PINZA": return c.estado === "CUBO" ? `✔ Cubo detectado en la pinza (posición ${c.pos})`
      : c.estado === "CERRADA" ? `Pinza cerrada sin cubo (posición ${c.pos})` : `Pinza: ${c.estado}`;
    case "CUBO_PERDIDO": return "⚠ Cubo perdido durante el transporte";
    case "REFERENCIA": return `Pinza y brazo referenciados contra sus topes (pinza ${c.pinza === "A" ? "abierta" : c.pinza}, brazo ${c.brazo === "U" ? "arriba" : c.brazo})`;
    case "MOTORES_AUTO": return c.ok === "1"
      ? `Motores calibrados: izq. arranque ${c.arranqueIzq} / máx. ${c.vmaxIzq} cm/s, der. arranque ${c.arranqueDer} / máx. ${c.vmaxDer} cm/s`
      : "⚠ Calibración de motores fallida: ¿el robot se ha movido? (revisa sentidos y codificadores)";
    case "PARAM_ERR": return `Parámetro rechazado (${c.nombre ?? c.txt ?? ""})`;
    case "MOVIDO": return `Motor ${c.motor}: ${c.pulsos} pulsos (posición ${c.posicion})`;
    case "GIRO_AUTO": return c.giroscopio === "0" ? "Giroscopio no detectado"
      : `Giroscopio: giro medido ${c.delta}°, signo ${c.signo}${c.cambiado === "1" ? " (corregido)" : ""}${c.fiable === "0" ? " — el robot apenas giró" : ""}`;
    case "CERO_OK": return "Posición de referencia fijada";
    default: return `${ev.tipo} ${Object.entries(c).map(([k, v]) => `${k}=${v}`).join(" ")}`;
  }
}
