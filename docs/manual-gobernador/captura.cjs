// Genera la captura numerada de la interfaz para el manual (robot simulado).
// Uso: (interfaz servida en http://localhost:4173)  node captura.cjs
const { chromium } = require('playwright');
(async () => {
  const b = await chromium.launch();
  const p = await b.newPage({ viewport: { width: 1360, height: 1300 }, deviceScaleFactor: 2, colorScheme: 'light' });
  await p.goto('http://localhost:4173/');
  await p.click('#btn-sim');
  await p.waitForTimeout(1000);
  await p.check('#est-conocida');
  await p.fill('#est-inicial', '80');
  await p.click('#btn-partida');
  for (let i = 0; i < 40; i++) { await p.waitForTimeout(500); if ((await p.textContent('#d-pinza')).includes('Sujeta')) break; }
  await p.waitForTimeout(1500);
  const zonas = [
    ['#pastilla-enlace', 1, 'izq'], ['#tarjeta-prep h2', 2], ['#btn-parada', 3], ['.marcador', 4],
    ['#te-pastilla', 5], ['#mapa', 6], ['.tarjeta:has(#d-accion) h2', 7], ['.tarjeta:has(#tabla-infras) h2', 8],
    ['.tarjeta:has(#bonus) h3', 9], ['.tarjeta:has(#diario) h2', 10],
  ];
  await p.evaluate((zonas) => {
    for (const [sel, n, lado] of zonas) {
      const el = document.querySelector(sel);
      if (!el) continue;
      let r = el.getBoundingClientRect();
      if (el.tagName === 'H2' || el.tagName === 'H3') {   // justo después del texto del título
        const rango = document.createRange();
        rango.selectNodeContents(el);
        const t = rango.getBoundingClientRect();
        r = { left: t.left, top: t.top - 2, right: t.right + 26 };
      }
      const d = document.createElement('div');
      d.textContent = n;
      Object.assign(d.style, {
        position: 'absolute', left: `${(lado === 'izq' ? r.left - 34 : r.right - 10) + window.scrollX}px`, top: `${r.top + window.scrollY - 12}px`,
        width: '30px', height: '30px', borderRadius: '50%', background: '#e8590c', color: '#fff', zIndex: 99,
        font: '700 17px Inter, sans-serif', display: 'grid', placeItems: 'center', boxShadow: '0 0 0 3px #fff',
      });
      document.body.appendChild(d);
    }
  }, zonas);
  await p.screenshot({ path: 'captura-interfaz.png', clip: { x: 0, y: 0, width: 1360, height: 1060 } });
  await b.close();
})();
