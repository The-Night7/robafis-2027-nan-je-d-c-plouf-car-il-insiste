// =============================================================================
//  Enlaces con el robot: Web Serial (cable USB o puerto Bluetooth emparejado),
//  Web Bluetooth (módulo BLE de Makeblock) y robot simulado.
// =============================================================================

export interface Enlace {
  readonly nombre: string;
  enviar(linea: string): Promise<void>;
  cerrar(): Promise<void>;
}

export type AlRecibir = (linea: string) => void;
export type AlCerrar = (motivo: string) => void;

/** Corta el flujo de texto en líneas */
class Lineas {
  private resto = "";
  constructor(private readonly cb: AlRecibir) {}
  empujar(txt: string) {
    this.resto += txt;
    let i: number;
    while ((i = this.resto.search(/[\r\n]/)) >= 0) {
      const l = this.resto.slice(0, i).trim();
      this.resto = this.resto.slice(i + 1);
      if (l) this.cb(l);
    }
    if (this.resto.length > 2000) this.resto = "";
  }
}

// -----------------------------------------------------------------------------
export async function conectarSerie(alRecibir: AlRecibir, alCerrar: AlCerrar): Promise<Enlace> {
  if (!("serial" in navigator)) throw new Error("Este navegador no admite Web Serial (usar Chrome o Edge).");
  // También se ofrecen los dispositivos Bluetooth serie (SPP) ya emparejados con el
  // PC: Chrome reciente los abre directamente, sin crear /dev/rfcomm0.
  const SPP = "00001101-0000-1000-8000-00805f9b34fb";
  let puerto: SerialPort;
  try {
    puerto = await navigator.serial.requestPort({ allowedBluetoothServiceClassIds: [SPP] } as SerialPortRequestOptions);
  } catch (e) {
    if ((e as Error).name === "NotFoundError") throw e;   // el usuario ha cancelado
    puerto = await navigator.serial.requestPort();          // Chrome antiguo: sin la opción
  }
  await puerto.open({ baudRate: 115200 });
  const lineas = new Lineas(alRecibir);
  const decodificador = new TextDecoder();
  const codificador = new TextEncoder();
  let abierto = true;
  let lector: ReadableStreamDefaultReader<Uint8Array> | null = null;

  (async () => {
    try {
      while (abierto && puerto.readable) {
        lector = puerto.readable.getReader();
        try {
          for (;;) {
            const { value, done } = await lector.read();
            if (done) break;
            if (value) lineas.empujar(decodificador.decode(value, { stream: true }));
          }
        } finally {
          lector.releaseLock();
        }
      }
    } catch (e) {
      if (abierto) alCerrar(`Puerto serie perdido: ${(e as Error).message}`);
    }
    abierto = false;
  })();

  return {
    nombre: "Puerto serie (USB / Bluetooth)",
    async enviar(linea: string) {
      if (!puerto.writable) throw new Error("Puerto cerrado");
      const w = puerto.writable.getWriter();
      try {
        await w.write(codificador.encode(linea + "\n"));
      } finally {
        w.releaseLock();
      }
    },
    async cerrar() {
      abierto = false;
      try { await lector?.cancel(); } catch { /* nada */ }
      try { await puerto.close(); } catch { /* nada */ }
    },
  };
}

// -----------------------------------------------------------------------------
export interface UuidsBle { servicio: string; escritura: string; notificacion: string }

/** UUID del módulo Bluetooth (BLE) de Makeblock; modificables en Mantenimiento */
export const UUIDS_BLE_DEFECTO: UuidsBle = {
  servicio: "0000ffe1-0000-1000-8000-00805f9b34fb",
  escritura: "0000ffe3-0000-1000-8000-00805f9b34fb",
  notificacion: "0000ffe2-0000-1000-8000-00805f9b34fb",
};

// Servicios serie BLE habituales: Makeblock, HM-10/CC2541 (FFE0), FFE5, FFF0,
// Nordic UART. Se prueban todos y se eligen solas las características.
const SERVICIOS_BLE = [
  "0000ffe1-0000-1000-8000-00805f9b34fb",
  "0000ffe0-0000-1000-8000-00805f9b34fb",
  "0000ffe5-0000-1000-8000-00805f9b34fb",
  "0000fff0-0000-1000-8000-00805f9b34fb",
  "6e400001-b5a3-f393-e0a9-e50e24dcca9e",
];

export async function conectarBle(uuids: UuidsBle, alRecibir: AlRecibir, alCerrar: AlCerrar): Promise<Enlace> {
  if (!("bluetooth" in navigator)) {
    throw new Error("Web Bluetooth desactivado. En Linux: abre chrome://flags/#enable-experimental-web-platform-features, " +
      "ponlo en «Enabled» y reinicia Chrome. (Firefox no lo admite.)");
  }
  const candidatos = [...new Set([uuids.servicio.toLowerCase(), ...SERVICIOS_BLE])];
  const disp = await navigator.bluetooth.requestDevice({ acceptAllDevices: true, optionalServices: candidatos });
  let servidor: BluetoothRemoteGATTServer;
  try {
    servidor = await disp.gatt!.connect();
  } catch (e) {
    throw new Error(`No se pudo abrir la conexión con «${disp.name ?? "robot"}» (${(e as Error).message}). ` +
      "¿Robot encendido con las pilas? Si Linux lo tiene conectado, prueba «bluetoothctl disconnect» y vuelve a intentarlo.");
  }

  // Búsqueda automática de una característica de notificación y otra de escritura
  let esc: BluetoothRemoteGATTCharacteristic | null = null;
  let not: BluetoothRemoteGATTCharacteristic | null = null;
  const vistos: string[] = [];
  for (const uuid of candidatos) {
    let serv: BluetoothRemoteGATTService;
    try { serv = await servidor.getPrimaryService(uuid); } catch { continue; }
    vistos.push(uuid.slice(4, 8));
    const cars = await serv.getCharacteristics();
    const porUuid = (u: string) => cars.find((c) => c.uuid === u.toLowerCase());
    const n = porUuid(uuids.notificacion) ?? cars.find((c) => c.properties.notify || c.properties.indicate);
    const w = porUuid(uuids.escritura) ?? cars.find((c) => c.properties.writeWithoutResponse || c.properties.write);
    if (n && w) { not = n; esc = w; break; }
  }
  if (!esc || !not) {
    disp.gatt?.disconnect();
    throw new Error(`«${disp.name ?? "dispositivo"}» no ofrece un servicio serie BLE conocido` +
      (vistos.length ? ` (servicios vistos: ${vistos.join(", ")})` : "") + ". ¿Es el módulo Bluetooth del robot?");
  }
  const escritura = esc, notificacion = not;
  const sinRespuesta = escritura.properties.writeWithoutResponse;

  const lineas = new Lineas(alRecibir);
  const dec = new TextDecoder();
  notificacion.addEventListener("characteristicvaluechanged", () => {
    if (notificacion.value) lineas.empujar(dec.decode(notificacion.value));
  });
  await notificacion.startNotifications();
  let cerrandoYo = false;
  disp.addEventListener("gattserverdisconnected", () => { if (!cerrandoYo) alCerrar("Bluetooth desconectado"); });
  const cod = new TextEncoder();
  // Cola: las escrituras GATT no pueden solaparse; trozos de 20 bytes (MTU BLE 4.0)
  let cola: Promise<void> = Promise.resolve();
  return {
    nombre: `Bluetooth BLE (${disp.name ?? "robot"})`,
    enviar(linea: string) {
      const datos = cod.encode(linea + "\n");
      cola = cola.then(async () => {
        for (let i = 0; i < datos.length; i += 20) {
          const trozo = datos.slice(i, i + 20);
          if (sinRespuesta) await escritura.writeValueWithoutResponse(trozo);
          else await escritura.writeValue(trozo);
        }
      }).catch(() => undefined);
      return cola;
    },
    async cerrar() {
      cerrandoYo = true;
      disp.gatt?.disconnect();
    },
  };
}
