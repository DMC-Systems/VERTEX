// Drives the browser version with keyboard, mouse and dropped files:
//   node tests/browser_test.cjs out/browser/VERTEX.html [screenshot folder]
const {chromium} = require('playwright'), path = require('path'), fs = require('fs');
const [page0, shots] = process.argv.slice(2);
let failed = 0, total = 0;
const check = (name, ok) => { total++; if (!ok) failed++; console.log(ok ? 'ok   ' : 'FAIL ', name); };
const [LOGIN, PROFILES, HOME, LIBRARY, DETAILS, ALBUM, STORE, APPS, SETTINGS] = [1, 2, 3, 4, 5, 6, 7, 8, 9];

(async () => {
  const b = await chromium.launch({args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist']});
  const session = async (name, run) => {
    const p = await b.newPage({viewport: {width: 1280, height: 766}, locale: 'de-DE'}), errors = [];
    p.on('pageerror', e => errors.push(e.message));
    p.on('console', m => { if (m.type() === 'error') errors.push(m.text()); });
    // A small picture keeps software rendering fast; the layout is the same.
    await p.addInitScript(() => addEventListener('DOMContentLoaded', () => { const c = document.getElementById('screen'); c.width = 640; c.height = 360; }));
    await p.goto('file://' + path.resolve(page0));
    await p.click('#away button');
    const x = {
      p, screen: () => p.evaluate(() => vx.screen()), mode: () => p.evaluate(() => mode),
      until: (s, ms = 40000) => p.waitForFunction(s => vx.screen() === s, s, {timeout: ms}).then(() => true, () => false),
      // Software rendering is slow, so wait for frames instead of time.
      frames: n => p.evaluate(n => new Promise(r => { const f = () => n-- ? requestAnimationFrame(f) : r(); f(); }), n),
      key: async (...k) => { for (const c of k) { await p.keyboard.press(c); await x.frames(10); } },
      click: async (cx, cy) => { const r = await p.locator('#screen').boundingBox(); await p.mouse.click(r.x + cx / 1920 * r.width, r.y + cy / 1080 * r.height); await x.frames(10); },
      shot: async n => { if (shots) { fs.mkdirSync(shots, {recursive: true}); await x.frames(25); await p.screenshot({path: `${shots}/${n}.png`}); } },
      login: async () => { await x.until(LOGIN); await x.frames(5); await x.key('Enter', 'Enter'); return x.until(HOME, 8000); },
    };
    try { await run(x); } catch (e) { check(name + ': ' + e.message.split('\n')[0], false); }
    check(name + ': no errors on the page ' + errors.join(' | '), !errors.length);
    await p.close();
  };

  await Promise.all([
    session('screens', async x => {
      check('boot animation leads to the login', await x.until(LOGIN)); await x.frames(5);
      await x.key('Enter'); check('profiles', await x.screen() === PROFILES); await x.shot('profiles');
      await x.key('Enter'); check('home', await x.screen() === HOME);
      await x.key('r'); check('library', await x.screen() === LIBRARY); await x.shot('library');
      await x.key('Enter'); check('details', await x.screen() === DETAILS); await x.shot('details');
      await x.key('Escape'); check('back to the library', await x.screen() === LIBRARY);
      await x.key('r'); check('album', await x.screen() === ALBUM);
      await x.key('r'); check('store', await x.screen() === STORE); await x.key('Enter'); await x.shot('store');
      await x.key('r'); check('apps', await x.screen() === APPS); await x.shot('apps');
      await x.key('r'); check('settings', await x.screen() === SETTINGS); await x.shot('settings');
      await x.key('h'); check('HOME leads home', await x.screen() === HOME);
      await x.key('p'); await x.shot('quick-menu'); await x.key('p');
      await x.p.click('#b-help'); check('help opens', await x.p.locator('#help').isVisible()); await x.shot('help'); await x.key('Escape');
      check('Escape closes the help only', !await x.p.locator('#help').isVisible() && await x.screen() === HOME);
    }),
    session('sound', async x => {
      const peak = () => x.p.evaluate(async () => {
        const a = audio.createAnalyser(), d = new Float32Array(a.fftSize); volume.connect(a);
        let top = 0;
        for (let i = 0; i < 40; i++) { await new Promise(r => setTimeout(r, 25)); a.getFloatTimeDomainData(d); for (const v of d) top = Math.max(top, Math.abs(v)); }
        volume.disconnect(a); return top;
      });
      check('sound runs after switching on', await x.p.waitForFunction(() => audio?.state === 'running', null, {timeout: 5000}).then(() => true, () => false));
      check('sign in', await x.login());
      await x.p.waitForTimeout(3000); const loud = await peak(); check('music in the menu ' + loud.toFixed(3), loud > .01);
      await x.key('Enter'); await x.p.waitForFunction(() => mode === 'away'); await x.p.waitForTimeout(400);
      check('silence in a game', await peak() === 0);
      await x.key('h'); await x.until(HOME); await x.p.waitForTimeout(2500); check('music again after the game', await peak() > .01);
    }),
    session('games', async x => {
      check('sign in', await x.login());
      await x.key('Enter'); await x.p.waitForFunction(() => mode === 'away');
      check('a game takes over', (await x.p.locator('#away h1').textContent()) === 'Nova Kart Deluxe');
      await x.key('h'); check('HOME returns to VERTEX', await x.until(HOME) && await x.mode() === 'on');
      await x.shot('paused');
      await x.key('Enter'); await x.p.waitForFunction(() => mode === 'away'); check('resume', true);
      await x.key('h'); await x.until(HOME);
      await x.click(1009, 900); check('a tap opens the details', await x.screen() === DETAILS);   // Block Tower tile
      await x.key('Enter'); await x.p.waitForFunction(() => mode === 'away');
      check('an emulator game takes over', /snes9x/.test(await x.p.locator('#away').textContent())); await x.shot('emulator');
      await x.p.click('#away button'); check('back by mouse', await x.until(HOME) && await x.mode() === 'on');
    }),
    session('import', async x => {
      check('sign in', await x.login());
      const nes = Buffer.alloc(16 + 16384 + 8192, 0x5a); nes.write('NES\x1a', 0, 'latin1'); nes[4] = 1; nes[5] = 1; nes.fill(0, 6, 16);
      const games = () => x.p.evaluate(() => JSON.parse(FS.readFile('/sd/vertex/library.json', {encoding: 'utf8'})).games.map(g => g.title + '/' + g.platform));
      const before = (await games()).length;
      await x.p.setInputFiles('#file', {name: 'My Homebrew (World).nes', mimeType: 'application/octet-stream', buffer: nes});
      await x.frames(30); await x.shot('import');
      let g = await games(); check('NES file imported and recognised', g.length === before + 1 && g.includes('My Homebrew/nes'));
      check('the store shows it', await x.screen() === STORE);
      await x.p.setInputFiles('#file', {name: 'Copy.nes', mimeType: 'application/octet-stream', buffer: nes});
      await x.frames(30); check('duplicate refused', (await games()).length === before + 1);
      await x.p.setInputFiles('#file', {name: 'Riddle.bin', mimeType: 'application/octet-stream', buffer: Buffer.alloc(40000, 7)});
      const asked = await x.p.waitForSelector('#ask[open]', {timeout: 4000}).then(() => true, () => false); check('unknown file asks for the system', asked);
      if (asked) { await x.shot('question'); await x.p.selectOption('#ask-sys', 'md').catch(() => {}); await x.p.click('#ask-ok'); await x.frames(30); g = await games(); check('imported for the chosen system', g.some(t => t.startsWith('Riddle/'))); }
      await x.p.setInputFiles('#file', {name: 'bad.nsp', mimeType: 'application/octet-stream', buffer: Buffer.from('PFS0')});
      await x.frames(30); check('NSP refused', !(await games()).some(t => t.startsWith('bad')) && await x.mode() === 'on');
    }),
    session('power and guest', async x => {
      await x.until(LOGIN);
      await x.p.setInputFiles('#file', {name: 'a.nes', mimeType: 'application/octet-stream', buffer: Buffer.from('x')});
      await x.p.waitForTimeout(300); check('import before the login is refused', /Profil/.test(await x.p.locator('#note').textContent()));
      await x.key('ArrowDown', 'Enter'); check('guest mode', await x.screen() === HOME);
      await x.key('x'); check('details as a guest', await x.screen() === DETAILS); await x.key('Escape');
      await x.key('p'); await x.click(1550, 778); await x.shot('power'); await x.key('Enter'); await x.p.waitForTimeout(400);
      check('sleep', await x.mode() === 'asleep');
      await x.key('Enter'); check('any key wakes', await x.mode() === 'on' && await x.screen() === HOME);
      await x.click(1550, 778); await x.key('ArrowDown', 'Enter'); await x.p.waitForTimeout(1500);
      check('restart shows the boot animation', await x.screen() === 0 && await x.mode() === 'on');
    }),
  ]);
  await b.close();
  console.log(`${total} checks, ${failed} failed`);
  process.exit(failed ? 1 : 0);
})();
