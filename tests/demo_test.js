// 網頁 demo 測試: 逐一按下按鈕，確認畫面有變化，並擷取截圖。
//   node tests/demo_test.js                 測本機 demo/ (自帶靜態伺服器)
//   DEMO_URL=https://... node tests/demo_test.js   測線上頁面 (不覆蓋截圖)
// 需要 playwright-core；必要時用 NODE_PATH 指定位置，CHROME 指定瀏覽器。
const { chromium } = require('playwright-core');
const crypto = require('crypto');
const fs = require('fs');
const http = require('http');
const path = require('path');

const root = path.join(__dirname, '..', 'demo');
const live = process.env.DEMO_URL;
const out = live ? fs.mkdtempSync('/tmp/meow-demo-') : path.join(root, 'docs', 'screenshots');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

function serve() {
  const server = http.createServer((req, res) => {
    const file = path.join(root, decodeURIComponent(req.url.split('?')[0]).replace(/\/$/, '/index.html'));
    if (!file.startsWith(root) || !fs.existsSync(file)) { res.writeHead(404); return res.end(); }
    res.writeHead(200, { 'Content-Type': file.endsWith('.html') ? 'text/html; charset=utf-8' : 'application/octet-stream' });
    fs.createReadStream(file).pipe(res);
  });
  return new Promise((r) => server.listen(0, '127.0.0.1', () => r(server)));
}

const click = (id) => async (page) => {
  await page.click('#' + id);
  await page.waitForFunction(() => !window.meow.isBusy(), null, { timeout: 180000 });
};

const STEPS = [
  ['00-boot', '安裝完成，常駐於 UMB', async () => {}],
  ['01-echo', '注音: echo 小貓中文', click('btn-echo')],
  ['02-type', 'type BIG5.TXT', click('btn-big5')],
  ['03-luoshen', '注音: 洛神賦節錄', click('btn-luoshen')],
  ['04-mulan', '注音: 木蘭詩節錄 (全形標點)', click('btn-mulan')],
  ['05-cangjie', '倉頡: echo 中明', click('btn-cangjie')],
  ['06-candidates', '注音選字列: ㄒㄧㄚˋ', async (page) => {
    await click('btn-toggle')(page);
    await page.evaluate(() => window.meow.typeAscii('vu84', 200));
  }],
  ['07-assoc', '選字後列出聯想詞', (page) => page.evaluate(() => window.meow.typeAscii('1', 200))],
  ['08-fullwidth', '全形切換 (Shift+Space)', click('btn-fullhalf')],
];

(async () => {
  const server = live ? null : await serve();
  const url = live || `http://127.0.0.1:${server.address().port}/index.html`;
  const browser = await chromium.launch({ executablePath: process.env.CHROME || undefined });
  const page = await browser.newPage({ viewport: { width: 1000, height: 800 } });
  const errors = [];
  page.on('pageerror', (e) => errors.push(e.message));
  await page.goto(url);
  await page.waitForFunction(() => window.meowCi, null, { timeout: 120000 });
  await sleep(12000);

  const screen = async () => Buffer.from((await page.evaluate(async () => {
    const img = await window.meowCi.screenshot();
    const c = document.createElement('canvas');
    c.width = img.width; c.height = img.height;
    c.getContext('2d').putImageData(img, 0, 0);
    return c.toDataURL();
  })).split(',')[1], 'base64');

  const results = [];
  let prev = '';
  for (const [name, caption, action] of STEPS) {
    await action(page);
    await sleep(2000);
    const raw = await screen();
    const hash = crypto.createHash('sha1').update(raw).digest('hex');
    fs.writeFileSync(path.join(out, name + '.raw.png'), raw);
    await page.screenshot({ path: path.join(out, name + '.page.png') });
    results.push({ name, caption, ok: hash !== prev });
    console.log(hash !== prev ? 'PASS' : 'FAIL', name, caption);
    prev = hash;
  }
  fs.writeFileSync(path.join(out, 'results.json'), JSON.stringify({ errors, results }, null, 2) + '\n');
  await browser.close();
  if (server) server.close();
  console.log('screenshots:', out, errors.length ? errors : '');
  process.exit(results.every((r) => r.ok) && !errors.length ? 0 : 1);
})().catch((e) => { console.error(e.message); process.exit(1); });
