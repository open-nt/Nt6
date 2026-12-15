// MIT License - see LICENSE
//
// Opens the GUI test in headless Chrome and waits for its verdict in the page's title; writes what the canvas showed to
// gui.png. Usage: node run-gui.mjs http://localhost:8000/nt_wasm_gui_tests.html
import puppeteer from 'puppeteer-core';

const browser = await puppeteer.launch({
    executablePath: process.env.CHROME || '/usr/bin/google-chrome',
    args: ['--no-sandbox', '--enable-unsafe-swiftshader'],
});
const page = await browser.newPage();
await page.setViewport({width: 900, height: 600, deviceScaleFactor: 2});
page.on('console', m => console.log('page:', m.text()));
page.on('pageerror', e => console.log('page error:', e.message));
await page.goto(process.argv[2]);
let title = '';
try {
    await page.waitForFunction(() => document.title.startsWith('Nt wasm: P') || document.title.startsWith('Nt wasm: F'),
                               {timeout: 60000});
    title = await page.title();
} catch (e) {
    title = 'timeout, title ' + (await page.title());
}
await page.screenshot({path: 'gui.png'});
// The canvas must show the window: its orange fill at the centre of the page.
const centre = await page.evaluate(() => {
    const c = document.querySelector('canvas');
    const d = c.getContext('2d').getImageData(c.width / 2 - 200, c.height / 2, 1, 1).data;
    return [d[0], d[1], d[2], d[3]];
});
console.log('title:', title, 'pixel:', centre.join(','));
await browser.close();
const orange = Math.abs(centre[0] - 181) < 8 && Math.abs(centre[1] - 72) < 8 && Math.abs(centre[2] - 31) < 8;
process.exit(title === 'Nt wasm: PASS' && orange ? 0 : 1);
