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

export async function conectarBle(uuids: UuidsBle, alRecibir: AlRecibir, alCerrar: AlCerrar): Promise<Enlace> {
  if (!("bluetooth" in navigator)) throw new Error("Este navegador no admite Web Bluetooth (usar Chrome o Edge).");
  const disp = await navigator.bluetooth.requestDevice({
    acceptAllDevices: true,
    optionalServices: [uuids.servicio],
  });
  const servidor = await disp.gatt!.connect();
  const servicio = await servidor.getPrimaryService(uuids.servicio);
  const esc = await servicio.getCharacteristic(uuids.escritura);
  const not = await servicio.getCharacteristic(uuids.notificacion);
  const lineas = new Lineas(alRecibir);
  const dec = new TextDecoder();
  not.addEventListener("characteristicvaluechanged", () => {
    if (not.value) lineas.empujar(dec.decode(not.value));
  });
  await not.startNotifications();
  let cerrandoYo = false;
  disp.addEventListener("gattserverdisconnected", () => { if (!cerrandoYo) alCerrar("Bluetooth desconectado"); });
  const cod = new TextEncoder();
  // Cola: las escrituras GATT no pueden solaparse
  let cola: Promise<void> = Promise.resolve();
  return {
    nombre: `Bluetooth BLE (${disp.name ?? "robot"})`,
    enviar(linea: string) {
      const datos = cod.encode(linea + "\n");
      cola = cola.then(async () => {
        for (let i = 0; i < datos.length; i += 20) await esc.writeValueWithoutResponse(datos.slice(i, i + 20));
      }).catch(() => undefined);
      return cola;
    },
    async cerrar() {
      cerrandoYo = true;
      disp.gatt?.disconnect();
    },
  };
}
