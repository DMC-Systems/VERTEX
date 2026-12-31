// Drives the store page in a real browser against tests/web_server_main.cpp.
//   node web_ui_test.cjs <url> <pin> <output dir>
// The sample files it creates stay in the output directory.
const { chromium } = require(process.env.PLAYWRIGHT || 'playwright-core');
const fs = require('fs'), path = require('path');
const [url, pin, out] = process.argv.slice(2);
const check = (ok, what) => { console.log((ok ? 'ok   ' : 'FAIL ') + what); if (!ok) process.exitCode = 1; };
(async () => {
  const dir = path.join(out, 'web-samples');
  fs.mkdirSync(dir, { recursive: true });
  const nes = Buffer.alloc(16 + 16384 + 8192, 7);
  nes.write('NES\x1a', 0, 'latin1'); nes[4] = 1; nes[5] = 1; nes.fill(0, 6, 16);
  const w = (n, b) => { const p = path.join(dir, n); fs.writeFileSync(p, b); return p; };
  const nsp = Buffer.alloc(0x10 + 0x18 + 16 + 64);        // PFS0 container with one entry
  nsp.write('PFS0', 0, 'latin1'); nsp.writeUInt32LE(1, 4); nsp.writeUInt32LE(16, 8); nsp.writeBigUInt64LE(64n, 0x18); nsp.write('00112233.nca', 0x28, 'latin1');
  const files = [w('Test Game (Europe).nes', nes), w('Notes.nsp', nsp), w('Mystery.xyz', Buffer.alloc(100, 3))];
  const cue = [w('Disc.cue', 'FILE "Disc (Track 1).bin" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n'), w('Disc (Track 1).bin', Buffer.alloc(2352 * 40, 5))];
  const b = await chromium.launch({ executablePath: process.env.CHROME, args: ['--no-sandbox'] });
  const page = await b.newPage({ viewport: { width: 1280, height: 900 }, locale: 'de-DE' });
  const errors = [];
  page.on('pageerror', e => errors.push(String(e)));
  const settled = n => page.waitForFunction(n => {
    const s = [...document.querySelectorAll('.up .s')];
    return s.length === n && s.every(x => /\b(ok|bad|warn)\b/.test(x.className));
  }, n, { timeout: 20000 });
  const states = () => page.$$eval('.up .s', n => n.map(x => x.textContent));

  await page.goto(url);
  await page.waitForSelector('#login:not(.hide)');
  await page.screenshot({ path: path.join(out, 'web-login.png') });
  await page.fill('#pin', pin === '0000' ? '1111' : '0000');
  await page.click('#pf button');
  await page.waitForFunction(() => document.getElementById('pe').textContent !== '');
  check(true, 'wrong PIN is refused');
  await page.fill('#pin', pin);
  await page.click('#pf button');
  await page.waitForSelector('#app:not(.hide)');
  check(true, 'login with PIN');

  await page.setInputFiles('#ff', files);
  await settled(3);
  const st = await states();
  console.log(st);
  check(st[0].includes('Hinzugefügt'), 'ROM imported');
  check(st[1].includes('NSP'), 'NSP refused with a reason');

  await page.setInputFiles('#ff', cue);
  await settled(5);
  if (await page.$('.up select')) {
    await page.selectOption('.up select', 'ps1');
    await page.click('.up button.pri');
    await page.waitForFunction(() => !document.querySelector('.up select'));
    await settled(5);
  }
  const disc = (await states()).pop();
  console.log(disc);
  check(disc.includes('Hinzugefügt'), 'cue + bin imported as one disc');

  await page.setInputFiles('#ff', files[0]);
  await settled(6);
  check((await states()).pop().includes('Schon vorhanden'), 'duplicate recognised');
  await page.screenshot({ path: path.join(out, 'web-store.png'), fullPage: true });

  await page.click('.card');
  await page.fill('#e-title', 'Umbenannt <b>x</b>');
  await page.click('#save');
  await page.waitForFunction(() => [...document.querySelectorAll('.card span')].some(s => s.textContent === 'Umbenannt <b>x</b>'));
  check(true, 'title edited, markup stays text');
  await page.click('.card');
  await page.click('#del');
  check((await page.textContent('#del')).includes('Wirklich'), 'delete button asks before it acts');
  check(errors.length === 0, 'no script errors ' + errors.join(' | '));
  await b.close();
})().catch(e => { console.error(String(e)); process.exit(1); });
