// Genera manual-gobernador.pdf (A4, 2 caras) a partir de manual.html
//   node captura.cjs   (opcional: rehace la captura con la interfaz en http://localhost:4173)
//   node generar.cjs
const { chromium } = require('playwright');
const path = require('path');
(async () => {
  const b = await chromium.launch();
  const p = await b.newPage();
  await p.goto('file://' + path.join(__dirname, 'manual.html'));
  await p.waitForLoadState('networkidle');
  // comprobación: ningún contenido debe salirse de su página
  const desbordes = await p.$$eval('.pagina', (ps) => ps.map((x) => x.scrollHeight - x.clientHeight));
  console.log('desborde por página (px):', desbordes);
  await p.pdf({ path: path.join(__dirname, 'manual-gobernador.pdf'), format: 'A4', printBackground: true, preferCSSPageSize: true });
  await b.close();
})();
