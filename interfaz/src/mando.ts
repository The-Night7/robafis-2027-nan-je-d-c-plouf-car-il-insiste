// =============================================================================
//  Mando (manette) y teclado
// =============================================================================
//  - En REPOSO, con «Pilotaje manual» activado: la palanca izquierda mueve el
//    robot (arriba/abajo = avanzar/retroceder, izquierda/derecha = girar), A cierra
//    la pinza, X la abre, cruceta ↑/↓ sube/baja el brazo. Flechas del teclado =
//    palanca. Se envía «MANUAL v w» 10 veces por segundo; si se suelta o se pierde
//    el mando, el robot se para solo en 300 ms.
//  - Durante un PARTIDO el reglamento solo permite parada y reanudación: el mando
//    sirve únicamente de PARADA DE EMERGENCIA (botón B / círculo o Select).
// =============================================================================

type Enviar = (linea: string) => Promise<void>;
type Modo = () => string;   // modo actual del robot (REPOSO, MARCHA, PARADA, FIN...)

const $ = <T extends HTMLElement = HTMLElement>(id: string) => document.getElementById(id) as T;

// Índices del «standard gamepad mapping» del W3C (Xbox / PlayStation / genéricos).
// Brazo: subir = cruceta ↑, Y o LB · bajar = cruceta ↓ o RB
const B_A = 0, B_B = 1, B_X = 2, B_Y = 3, B_LB = 4, B_RB = 5, B_SELECT = 8, B_ARRIBA = 12, B_ABAJO = 13;
// Botones «virtuales» para la cruceta cuando el mando la envía como eje (Linux,
// mandos sin «standard mapping»)
const V_ARRIBA = 40, V_ABAJO = 41;

/** Cruceta vertical leída de los ejes: -1 arriba, +1 abajo, 0 nada */
function crucetaEje(pad: Gamepad): number {
  if (pad.mapping === "standard") return 0;
  // a) eje vertical de la cruceta (habitual: ejes 7 o 5)
  for (const i of [7, 5]) {
    const v = pad.axes[i];
    if (v !== undefined && Math.abs(v) > 0.5 && Math.abs(v) <= 1.01) return v > 0 ? 1 : -1;
  }
  // b) «hat switch» en el eje 9: arriba ≈ -1, abajo ≈ 0.14, reposo ≈ 1.28
  const h = pad.axes[9];
  if (h !== undefined) {
    if (Math.abs(h + 1) < 0.1 || Math.abs(h - 1) < 0.1 || Math.abs(h + 0.71) < 0.1) return -1;   // ↑ (o ↑ en diagonal)
    if (Math.abs(h - 0.14) < 0.1 || Math.abs(h + 0.14) < 0.1 || Math.abs(h - 0.43) < 0.1) return 1; // ↓
  }
  return 0;
}
const ZONA_MUERTA = 0.15;

export interface Mando {
  /** true si el mando está conectado */
  conectado(): boolean;
}

export function crearMando(enviar: Enviar, modo: Modo, conectadoRobot: () => boolean, parada: () => void): Mando {
  let indice: number | null = null;
  let previos: boolean[] = [];
  let ultimoEnvio = 0;
  let ultimoBrazo = 0;
  let brazoActivo = false;
  let pinzaActiva = false;
  let enMovimiento = false;
  const teclas = new Set<string>();

  const activo = () => ($<HTMLInputElement>("manual-activo")?.checked ?? false) || $("vista-eco")?.hidden === false;
  const enReposo = () => ["REPOSO", "FIN"].includes(modo());
  const escala = () => Number($<HTMLInputElement>("manual-vel")?.value ?? 60) / 100;

  window.addEventListener("gamepadconnected", (e) => { indice = e.gamepad.index; pintarEstado(); });
  window.addEventListener("gamepaddisconnected", (e) => {
    if (indice === e.gamepad.index) indice = null;
    pintarEstado();
  });

  // Flechas del teclado (solo con el pilotaje manual activado y fuera de un campo)
  const enCampo = (e: KeyboardEvent) => !!(e.target as HTMLElement).closest("input, select, textarea");
  document.addEventListener("keydown", (e) => {
    if (!activo() || enCampo(e)) return;
    if (e.key.startsWith("Arrow")) { teclas.add(e.key); e.preventDefault(); }
  });
  document.addEventListener("keyup", (e) => teclas.delete(e.key));
  window.addEventListener("blur", () => teclas.clear());

  function pintarEstado() {
    if (indice === null || !navigator.getGamepads()[indice]) {
      const primero = [...navigator.getGamepads()].find((g) => g && g.connected);
      indice = primero ? primero.index : null;
    }
    const pad = indice !== null ? navigator.getGamepads()[indice] : null;
    const el = $("mando-estado");
    if (el) {
      el.textContent = pad ? "🎮 Mando conectado" : "Sin mando: conéctalo y pulsa un botón";
      el.title = pad ? pad.id : "";
      el.className = `pastilla ${pad ? "ok" : "apagada"}`;
    }
    const p = $("mando-partido");
    if (p) p.hidden = !pad;
  }

  function leer(): { v: number; w: number; pulsado: (b: number) => boolean; mantenido: (b: number) => boolean } {
    const pad = indice !== null ? navigator.getGamepads()[indice] : null;
    let ax = 0, ay = 0;
    const botones = pad ? pad.buttons.map((b) => b.pressed) : [];
    if (pad) {
      const c = crucetaEje(pad);
      botones[V_ARRIBA] = c < 0;
      botones[V_ABAJO] = c > 0;
      const diag = $("mando-diag");
      if (diag) {
        const pulsados = pad.buttons.map((b, i) => (b.pressed ? i : -1)).filter((i) => i >= 0);
        diag.textContent = `Chrome recibe — botones: ${pulsados.length ? pulsados.join(" ") : "ninguno"} · ejes: ` +
          pad.axes.map((a, i) => `${i}:${a.toFixed(2)}`).join(" ") + (pad.mapping === "standard" ? "" : " · (mapeo no estándar)");
      }
    }
    if (pad) {
      ax = Math.abs(pad.axes[0]) > ZONA_MUERTA ? pad.axes[0] : 0;
      ay = Math.abs(pad.axes[1]) > ZONA_MUERTA ? pad.axes[1] : 0;
    }
    if (teclas.has("ArrowUp")) ay = -1;
    if (teclas.has("ArrowDown")) ay = 1;
    if (teclas.has("ArrowLeft")) ax = -1;
    if (teclas.has("ArrowRight")) ax = 1;
    const antes = previos;   // estado del ciclo anterior (copia antes de actualizar)
    previos = botones;
    const pulsado = (b: number) => !!botones[b] && !antes[b];
    const mantenido = (b: number) => !!botones[b];
    // curva cuadrática: más precisión cerca del centro
    const curva = (x: number) => Math.sign(x) * x * x;
    return { v: -curva(ay) * 25 * escala(), w: -curva(ax) * 140 * escala(), pulsado, mantenido };
  }

  function bucle(t: number) {
    const { v, w, pulsado, mantenido } = leer();
    if (conectadoRobot()) {
      // Parada de emergencia: siempre disponible
      if (pulsado(B_B) || pulsado(B_SELECT)) parada();
      if (enReposo() && activo()) {
        if (pulsado(B_A)) enviar("PRUEBA PINZA CERRAR");
        if (pulsado(B_X)) enviar("PRUEBA PINZA ABRIR");
        // Brazo y pinza: consigna CONTINUA mientras se mantiene (el robot aplica una
        // rampa y no se para entre órdenes; si dejan de llegar, se para en 0,35 s).
        // Brazo: cruceta / Y / LB / RB a velocidad fija, o palanca derecha proporcional.
        // Pinza: gatillos RT (cerrar) / LT (abrir), proporcionales. PWM > 0 = bajar / cerrar.
        const pad = indice !== null ? navigator.getGamepads()[indice] : null;
        const sube = mantenido(B_ARRIBA) || mantenido(V_ARRIBA) || mantenido(B_Y) || mantenido(B_LB);
        const baja = mantenido(B_ABAJO) || mantenido(V_ABAJO) || mantenido(B_RB);
        let brazo = sube && !baja ? -190 : baja && !sube ? 150 : 0;
        if (!brazo && pad && pad.mapping === "standard") {
          const ry = pad.axes[3] ?? 0;
          if (Math.abs(ry) > 0.2) brazo = Math.round(ry > 0 ? ry * 170 : ry * 220);   // ↑ = subir
        }
        let pinza = 0;
        if (pad && pad.mapping === "standard") {
          const rt = pad.buttons[7]?.value ?? 0, lt = pad.buttons[6]?.value ?? 0;
          if (rt > 0.1) pinza = Math.round(80 + rt * 140);
          else if (lt > 0.1) pinza = -Math.round(80 + lt * 140);
        }
        if (t - ultimoBrazo > 100) {
          ultimoBrazo = t;
          if (brazo || brazoActivo) enviar(`ACTUADOR BRAZO ${brazo}`).catch(() => undefined);
          if (pinza || pinzaActiva) enviar(`ACTUADOR PINZA ${pinza}`).catch(() => undefined);
          brazoActivo = brazo !== 0;   // tras soltar se envía un último 0
          pinzaActiva = pinza !== 0;
        }
        const mueve = Math.abs(v) > 0.3 || Math.abs(w) > 2;
        if ((mueve || enMovimiento) && t - ultimoEnvio > 100) {
          ultimoEnvio = t;
          enviar(`MANUAL ${v.toFixed(1)} ${w.toFixed(0)}`).catch(() => undefined);
          enMovimiento = mueve;   // tras soltar se envía un último «MANUAL 0 0»
        }
      }
    }
    const lv = $("manual-lectura");
    if (lv) lv.textContent = `avance ${v.toFixed(1)} cm/s · giro ${w.toFixed(0)} °/s`;
    const punto = $("manual-punto");
    if (punto) {
      punto.style.left = `${50 - (w / (140 * escala() || 1)) * 40}%`;
      punto.style.top = `${50 - (v / (25 * escala() || 1)) * 40}%`;
    }
    requestAnimationFrame(bucle);
  }
  requestAnimationFrame(bucle);
  setInterval(pintarEstado, 1500);   // algunos navegadores no avisan de la conexión
  pintarEstado();

  return { conectado: () => indice !== null };
}
