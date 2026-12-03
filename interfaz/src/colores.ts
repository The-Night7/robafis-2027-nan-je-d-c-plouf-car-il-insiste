// =============================================================================
//  Clasificación de colores (idéntica a robot/ColonyAFIS/color.cpp) para el
//  diagnóstico en la interfaz: qué ve el sensor y por qué decide una clase.
// =============================================================================

export const CLASES = [
  "SUELO_GRIS", "SUELO_BLANCO", "NEGRO", "CUBO_AZUL", "CUBO_AMARILLO", "CUBO_ROJO",
  "TARJ_VERDE", "TARJ_AMARILLA", "TARJ_NARANJA", "TARJ_ROJA", "TARJ_NEGRA",
] as const;
export type Clase = (typeof CLASES)[number];

export const NOMBRE: Record<Clase, string> = {
  SUELO_GRIS: "Suelo gris", SUELO_BLANCO: "Suelo blanco", NEGRO: "Línea negra", CUBO_AZUL: "Cubo azul (agua)",
  CUBO_AMARILLO: "Cubo amarillo (energía)", CUBO_ROJO: "Cubo rojo (materiales)", TARJ_VERDE: "Tarjeta verde",
  TARJ_AMARILLA: "Tarjeta amarilla", TARJ_NARANJA: "Tarjeta naranja", TARJ_ROJA: "Tarjeta roja", TARJ_NEGRA: "Tarjeta negra",
};

/** Clases que el robot compara entre sí en cada situación (máscaras del firmware) */
export const GRUPOS: Array<{ nombre: string; clases: Clase[] }> = [
  { nombre: "en un yacimiento", clases: ["SUELO_GRIS", "SUELO_BLANCO", "NEGRO", "CUBO_AZUL", "CUBO_AMARILLO", "CUBO_ROJO"] },
  { nombre: "en la tarjeta", clases: ["TARJ_VERDE", "TARJ_AMARILLA", "TARJ_NARANJA", "TARJ_ROJA", "TARJ_NEGRA"] },
];

/** Clases que tienen el mismo efecto para el robot: confundirlas no importa */
const EQUIVALENTE: Partial<Record<Clase, string>> = { SUELO_GRIS: "suelo", SUELO_BLANCO: "suelo", NEGRO: "suelo" };
export function equivalentes(a: Clase, b: Clase): boolean {
  return !!EQUIVALENTE[a] && EQUIVALENTE[a] === EQUIVALENTE[b];
}

export const UMBRAL = 0.32;
export interface Rgbc { r: number; g: number; b: number; c: number }

/** Valores por defecto del firmware (espacio «neutro») */
export const DEFECTO: Record<Clase, Rgbc> = {
  SUELO_GRIS: { r: 420, g: 470, b: 400, c: 1300 }, SUELO_BLANCO: { r: 900, g: 980, b: 860, c: 2700 },
  NEGRO: { r: 60, g: 65, b: 60, c: 190 }, CUBO_AZUL: { r: 120, g: 260, b: 520, c: 900 },
  CUBO_AMARILLO: { r: 1000, g: 850, b: 260, c: 2100 }, CUBO_ROJO: { r: 800, g: 200, b: 170, c: 1150 },
  TARJ_VERDE: { r: 220, g: 520, b: 260, c: 1000 }, TARJ_AMARILLA: { r: 1000, g: 880, b: 300, c: 2200 },
  TARJ_NARANJA: { r: 1000, g: 450, b: 200, c: 1650 }, TARJ_ROJA: { r: 780, g: 210, b: 190, c: 1180 },
  TARJ_NEGRA: { r: 70, g: 75, b: 70, c: 220 },
};

/** Balance de blancos (como el firmware): ganancias a partir del suelo gris (o blanco) calibrado */
export type Ganancias = [number, number, number, number];
export function ganancias(refs: Map<Clase, Rgbc>, calibradas: Set<Clase>): Ganancias {
  const base: Clase | null = calibradas.has("SUELO_GRIS") ? "SUELO_GRIS" : calibradas.has("SUELO_BLANCO") ? "SUELO_BLANCO" : null;
  const m = base ? refs.get(base) : undefined;
  if (!base || !m) return [1, 1, 1, 1];
  const d = DEFECTO[base];
  return [m.r ? d.r / m.r : 1, m.g ? d.g / m.g : 1, m.b ? d.b / m.b : 1, m.c ? d.c / m.c : 1];
}
export function balancear(l: Rgbc, g: Ganancias): Rgbc {
  return { r: l.r * g[0], g: l.g * g[1], b: l.b * g[2], c: l.c * g[3] };
}

function descriptor(l: Rgbc): number[] {
  const s = l.r + l.g + l.b + 1;
  return [l.r / s, l.g / s, l.b / s, Math.log(l.c + l.r + l.g + l.b + 1) / 10];
}

/** Distancia entre dos colores ya expresados en el espacio neutro */
export function distancia(a: Rgbc, b: Rgbc): number {
  const d = descriptor(a), e = descriptor(b);
  const croma = Math.sqrt(2 * ((d[0] - e[0]) ** 2 + (d[1] - e[1]) ** 2 + (d[2] - e[2]) ** 2));
  return croma + 0.6 * Math.abs(d[3] - e[3]);
}

/** Color aproximado para pintar una muestra en pantalla */
export function colorCss(l: Rgbc): string {
  const m = Math.max(l.r, l.g, l.b, 1);
  const luz = Math.min(1, Math.log(l.r + l.g + l.b + 1) / Math.log(4000));
  const k = (255 * luz) / m;
  return `rgb(${Math.round(l.r * k)}, ${Math.round(l.g * k)}, ${Math.round(l.b * k)})`;
}

/** Referencia de una clase en el espacio neutro (calibrada → balanceada; por defecto → tal cual) */
export function refNeutra(c: Clase, refs: Map<Clase, Rgbc>, calibradas: Set<Clase>, g: Ganancias): Rgbc {
  const r = refs.get(c) ?? DEFECTO[c];
  return calibradas.has(c) ? balancear(r, g) : r;
}

/** Clases ordenadas por parecido con la lectura bruta del sensor */
export function ranking(lectura: Rgbc, refs: Map<Clase, Rgbc>, calibradas: Set<Clase>, clases: readonly Clase[] = CLASES) {
  const g = ganancias(refs, calibradas);
  const l = balancear(lectura, g);
  return clases.map((c) => ({ clase: c, d: distancia(l, refNeutra(c, refs, calibradas, g)) })).sort((a, b) => a.d - b.d);
}
