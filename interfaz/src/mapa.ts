// =============================================================================
//  Dibujo del territorio (130 x 110 cm) con la posición estimada del robot
// =============================================================================
import type { Telemetria } from "./protocolo";

const ANCHO = 130, ALTO = 110;
const YAC_X = [30, 65, 100];
const ZONAS = ["OBS.", "HÁBITAT", "GRANJA", "INDUSTRIA", "RECICLAJE"];
const COLOR_RECURSO: Record<string, string> = { A: "#2f7de1", E: "#f2c230", M: "#d6453d" };
const COLOR_NOMBRE: Record<string, string> = { AGUA: "#2f7de1", ENERGIA: "#f2c230", MATERIAL: "#d6453d" };
const COLOR_ESTADO: Record<string, string> = {
  ESTABLE: "#2e9e57", ALERTA: "#f2c230", CRISIS: "#f08a24", CRITICO: "#d6453d", COLAPSO: "#111", DESCONOCIDO: "#9aa0a6",
};

export class Mapa {
  private ctx: CanvasRenderingContext2D;
  private rastro: Array<[number, number]> = [];
  private ultima: Telemetria | null = null;

  constructor(private readonly lienzo: HTMLCanvasElement) {
    this.ctx = lienzo.getContext("2d")!;
    new ResizeObserver(() => this.dibujar()).observe(lienzo);
    matchMedia("(prefers-color-scheme: dark)").addEventListener("change", () => this.dibujar());
  }

  limpiarRastro() { this.rastro = []; this.dibujar(); }

  actualizar(t: Telemetria) {
    this.ultima = t;
    const u = this.rastro[this.rastro.length - 1];
    if (t.m === "MARCHA" && (!u || Math.hypot(u[0] - t.x, u[1] - t.y) > 1.5)) {
      this.rastro.push([t.x, t.y]);
      if (this.rastro.length > 600) this.rastro.shift();
    }
    this.dibujar();
  }

  private dibujar() {
    const css = getComputedStyle(document.documentElement);
    const v = (n: string) => css.getPropertyValue(n).trim();
    const dpr = window.devicePixelRatio || 1;
    const w = this.lienzo.clientWidth;
    const hpx = (w * ALTO) / ANCHO;
    this.lienzo.style.height = `${hpx}px`;
    this.lienzo.width = Math.round(w * dpr);
    this.lienzo.height = Math.round(hpx * dpr);
    const c = this.ctx;
    const k = (w / ANCHO) * dpr;
    // coordenadas del campo: y hacia arriba, nuestra colonia abajo
    c.setTransform(k, 0, 0, -k, 0, ALTO * k);
    c.clearRect(0, 0, ANCHO, ALTO);

    c.fillStyle = v("--campo");
    c.fillRect(0, 0, ANCHO, ALTO);
    c.fillStyle = v("--colonia");
    c.fillRect(0, 0, ANCHO, 35);
    c.fillRect(0, 75, ANCHO, 35);
    const linea = v("--linea");
    c.strokeStyle = linea;
    c.lineWidth = 1;
    c.strokeRect(0.5, 0.5, ANCHO - 1, ALTO - 1);
    c.beginPath(); c.moveTo(0, 35); c.lineTo(ANCHO, 35); c.moveTo(0, 75); c.lineTo(ANCHO, 75); c.stroke();

    const t = this.ultima;
    // zonas propias (y rivales en espejo)
    for (let i = 0; i < 5; i++) {
      const x0 = 12.5 + i * 22.5;
      c.lineWidth = 0.8;
      c.strokeStyle = linea;
      c.strokeRect(x0, 10, 15, 15);
      c.strokeRect(ANCHO - x0 - 15, 85, 15, 15);
      if (i === 0 && t) {
        c.fillStyle = COLOR_ESTADO[t.te] ?? COLOR_ESTADO.DESCONOCIDO;
        c.globalAlpha = 0.85;
        c.fillRect(x0 + 1.5, 11.5, 12, 12);
        c.globalAlpha = 1;
      }
      if (i > 0 && t) {
        // cubos depositados aún no consumidos
        const d = t.dep[i - 1] ?? [0, 0, 0];
        let n = 0;
        ["AGUA", "ENERGIA", "MATERIAL"].forEach((r, ri) => {
          for (let j = 0; j < (d[ri] ?? 0); j++, n++) {
            c.fillStyle = COLOR_NOMBRE[r];
            c.fillRect(x0 + 2 + (n % 3) * 4.2, 11.5 + Math.floor(n / 3) * 4.2, 2.8, 2.8);
          }
        });
      }
    }
    // yacimientos
    for (let i = 0; i < 3; i++) {
      const letra = t?.yac[i] ?? "?";
      c.fillStyle = COLOR_RECURSO[letra] ?? "transparent";
      c.globalAlpha = 0.18;
      c.fillRect(YAC_X[i] - 10, 45, 20, 20);
      c.globalAlpha = 1;
      c.strokeStyle = linea;
      c.lineWidth = 1;
      c.strokeRect(YAC_X[i] - 10, 45, 20, 20);
    }
    // rastro
    if (this.rastro.length > 1) {
      c.strokeStyle = v("--acento");
      c.globalAlpha = 0.45;
      c.lineWidth = 0.6;
      c.beginPath();
      this.rastro.forEach(([x, y], i) => (i ? c.lineTo(x, y) : c.moveTo(x, y)));
      c.stroke();
      c.globalAlpha = 1;
    }
    // robot
    if (t && t.m !== "DESCONECTADO") {
      c.save();
      c.translate(t.x, t.y);
      c.rotate((t.h * Math.PI) / 180);
      c.fillStyle = t.m === "PARADA" ? "#d6453d" : v("--acento");
      c.globalAlpha = 0.85;
      c.fillRect(-10, -10.5, 21, 21);
      c.globalAlpha = 1;
      c.fillStyle = v("--fondo");
      c.beginPath(); c.moveTo(9, 0); c.lineTo(2, 5); c.lineTo(2, -5); c.closePath(); c.fill();
      if (t.c in COLOR_NOMBRE) {
        c.fillStyle = COLOR_NOMBRE[t.c];
        c.strokeStyle = "#000";
        c.lineWidth = 0.4;
        c.fillRect(13.75, -1.25, 2.5, 2.5);
        c.strokeRect(13.75, -1.25, 2.5, 2.5);
      }
      c.restore();
    }
    // textos (sin espejo)
    c.setTransform(dpr, 0, 0, dpr, 0, 0);
    const esc = w / ANCHO;
    c.fillStyle = v("--texto-suave");
    c.font = `${Math.max(9, esc * 3.4)}px system-ui, sans-serif`;
    c.textAlign = "center";
    ZONAS.forEach((z, i) => c.fillText(z, (20 + i * 22.5) * esc, (ALTO - 4) * esc));
    ["Izq.", "Centro", "Der."].forEach((z, i) => c.fillText(z, YAC_X[i] * esc, (ALTO - 66.5) * esc));
    c.fillText("COLONIA RIVAL", (ANCHO / 2) * esc, 5.5 * esc);
  }
}
