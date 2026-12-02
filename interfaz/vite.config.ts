import { defineConfig } from "vite";

// base relativa: el resultado de "npm run build" (carpeta dist) se puede abrir
// sin servidor o copiar en una memoria USB.
export default defineConfig({ base: "./" });
