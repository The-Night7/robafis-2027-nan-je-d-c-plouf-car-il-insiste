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

function descriptor(l: Rgbc): number[] {
  const s = l.r + l.g + l.b + 1;
  return [l.r / s, l.g / s, l.b / s, Math.log(l.c + l.r + l.g + l.b + 1) / 10];
}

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

export function ranking(l: Rgbc, refs: Map<Clase, Rgbc>, clases: readonly Clase[] = CLASES) {
  return clases.filter((c) => refs.has(c)).map((c) => ({ clase: c, d: distancia(l, refs.get(c)!) })).sort((a, b) => a.d - b.d);
}
