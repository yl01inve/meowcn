#!/usr/bin/env node
/*
 * Headless proof for 小貓中文系統 (Meow CN) js-dos demo.
 *
 * Serves demo/ locally, opens demo/index.html in headless Chrome via
 * puppeteer, waits for the DOS program to boot, then clicks every button in
 * the verification bar and asserts that the emulator framebuffer changes.
 * PNG screenshots of each state are written to demo/docs/screenshots/.
 *
 * Run (puppeteer is resolved through NODE_PATH):
 *   NODE_PATH=/path/to/node_modules node demo/test/headless_test.js
 */
"use strict";

const http = require("http");
const fs = require("fs");
const path = require("path");

let puppeteer;
try {
  puppeteer = require("puppeteer");
} catch (e) {
  console.error("Cannot require puppeteer. Set NODE_PATH to a node_modules that has it.");
  console.error(e.message);
  process.exit(2);
}

const DEMO_DIR = path.resolve(__dirname, "..");
const SHOT_DIR = path.join(DEMO_DIR, "docs", "screenshots");
fs.mkdirSync(SHOT_DIR, {recursive: true});

// If MEOW_DEMO_URL is set (e.g. https://yl01inve.github.io/meowcn/demo/),
// drive that published URL instead of starting a local static server.
const LIVE_URL = process.env.MEOW_DEMO_URL || null;
const RESULTS_NAME = process.env.MEOW_RESULTS ||
  (LIVE_URL ? "results-live.json" : "results.json");

const MIME = {
  ".html": "text/html; charset=utf-8",
  ".js": "text/javascript",
  ".mjs": "text/javascript",
  ".css": "text/css",
  ".png": "image/png",
  ".json": "application/json",
  ".jsdos": "application/zip",
  ".zip": "application/zip",
  ".wasm": "application/wasm",
  ".ico": "image/x-icon",
};

function startServer() {
  return new Promise((resolve) => {
    const server = http.createServer((req, res) => {
      let rel = decodeURIComponent(req.url.split("?")[0]);
      if (rel === "/") rel = "/index.html";
      const file = path.normalize(path.join(DEMO_DIR, rel));
      if (!file.startsWith(DEMO_DIR) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) {
        res.writeHead(404, {"Content-Type": "text/plain"});
        res.end("not found");
        return;
      }
      res.writeHead(200, {
        "Content-Type": MIME[path.extname(file).toLowerCase()] || "application/octet-stream",
        "Cache-Control": "no-store, no-cache, must-revalidate",
        "Content-Length": fs.statSync(file).size,
      });
      fs.createReadStream(file).pipe(res);
    });
    server.listen(0, "127.0.0.1", () => resolve(server));
  });
}

const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

/* FNV-1a hash of the emulator RGB framebuffer. */
function hashExpr() {
  return `(async () => {
    const d = await window.meowCi.screenshot();
    const a = d.data;
    let h = 2166136261 >>> 0;
    for (let i = 0; i < a.length; i += 4) {
      h ^= (a[i] | (a[i + 1] << 8) | (a[i + 2] << 16));
      h = Math.imul(h, 16777619) >>> 0;
    }
    return h;
  })()`;
}

async function frameHash(page) {
  return await page.evaluate(hashExpr());
}

async function saveRawPng(page, file) {
  const dataUrl = await page.evaluate(async () => {
    const d = await window.meowCi.screenshot();
    const c = document.createElement("canvas");
    c.width = d.width; c.height = d.height;
    c.getContext("2d").putImageData(
      new ImageData(new Uint8ClampedArray(d.data), d.width, d.height), 0, 0);
    return c.toDataURL("image/png");
  });
  fs.writeFileSync(file, Buffer.from(dataUrl.split(",")[1], "base64"));
}

async function waitForChange(page, before, timeoutMs) {
  const deadline = Date.now() + timeoutMs;
  let last = before;
  while (Date.now() < deadline) {
    await sleep(300);
    last = await frameHash(page);
    if (last !== before) return {changed: true, hash: last};
  }
  return {changed: false, hash: last};
}

(async () => {
  let server = null;
  let base;
  if (LIVE_URL) {
    base = LIVE_URL.endsWith("/") ? LIVE_URL : LIVE_URL + "/";
    console.log("[test] driving LIVE demo at", base);
  } else {
    server = await startServer();
    base = "http://127.0.0.1:" + server.address().port + "/";
    console.log("[test] serving", DEMO_DIR, "at", base);
  }
  const origin = new URL(base).origin;
  const indexUrl = base + "index.html";

  const browser = await puppeteer.launch({
    headless: true,
    // persistent profile keeps the js-dos CDN emulator wasm cached between runs
    userDataDir: process.env.MEOW_CHROME_PROFILE || "/tmp/opencode/meowcn-chrome",
    args: [
      "--no-sandbox", "--disable-setuid-sandbox", "--disable-dev-shm-usage",
      "--enable-unsafe-swiftshader", "--use-gl=angle", "--use-angle=swiftshader",
      "--window-size=1100,900", "--mute-audio",
    ],
  });

  const page = await browser.newPage();
  await page.setViewport({width: 1100, height: 900});
  page.on("pageerror", (e) => console.log("[pageerror]", e.message));
  page.on("console", (m) => {
    const t = m.text();
    if (t.startsWith("[meow]") || t.indexOf("js-dos") >= 0) console.log("[page]", t);
  });

  // Make sure the local demo origin has no stale js-dos IndexedDB bundle cache,
  // so the freshly built meow.jsdos is always used. CDN caches are untouched.
  const cdp = await page.target().createCDPSession();
  await cdp.send("Storage.clearDataForOrigin", {origin: origin, storageTypes: "all"});

  console.log("[test] loading", indexUrl, "...");
  await page.goto(indexUrl, {waitUntil: "domcontentloaded", timeout: 60000});
  await page.waitForFunction(
    'window.meowCi && typeof window.meowCi.sendKeyEvent === "function"',
    {timeout: 180000, polling: 500});
  console.log("[test] CommandInterface ready");

  // Wait for the DOS program to boot and settle (banner drawn, idle).
  let stable = 0, prev = -1;
  for (let i = 0; i < 60 && stable < 3; i++) {
    await sleep(700);
    const h = await frameHash(page);
    stable = (h === prev) ? stable + 1 : 0;
    prev = h;
  }
  console.log("[test] DOS settled, boot hash =", prev);

  await saveRawPng(page, path.join(SHOT_DIR, "00-boot.raw.png"));
  await page.screenshot({path: path.join(SHOT_DIR, "00-boot.page.png")});

  const steps = [
    ["01-type-echo", "#btn-echo"],
    ["02-type-big5", "#btn-big5"],
    ["03-luoshen", "#btn-luoshen"],
    ["04-toggle-zh", "#btn-toggle"],
    ["05-full-half", "#btn-fullhalf"],
    ["06-enter", "#btn-enter"],
    ["07-backspace", "#btn-backspace"],
    ["08-esc", "#btn-esc"],
    ["09-mulan", "#btn-mulan"],
  ];

  const results = [];
  for (const [name, sel] of steps) {
    // wait until the page is idle (no handler running)
    await page.waitForFunction(
      '!window.meow.isBusy() && Array.from(document.querySelectorAll("#bar button")).every(b => !b.disabled)',
      {timeout: 30000, polling: 200});

    const before = await frameHash(page);
    if (name === "07-backspace") {
      // Put a character on the empty prompt so Backspace has something to delete.
      await page.evaluate(async () => {
        await window.meow.setZh(window.meowCi, false);
        await window.meow.tap(window.meowCi, 65);  // 'A'
      });
      await sleep(700);
    }
    const before2 = await frameHash(page);
    console.log("[test] clicking", name, "(" + sel + ")");
    await page.click(sel);

    // wait for the handler to finish (all buttons re-enabled)
    await page.waitForFunction(
      '!window.meow.isBusy() && Array.from(document.querySelectorAll("#bar button")).every(b => !b.disabled)',
      {timeout: 60000, polling: 250});
    await sleep(900);  // let the emulator finish rendering the last key

    const after = await frameHash(page);
    const changed = after !== before2;
    await saveRawPng(page, path.join(SHOT_DIR, name + ".raw.png"));
    await page.screenshot({path: path.join(SHOT_DIR, name + ".page.png")});
    console.log("[test]   changed =", changed, " hash", before2, "->", after);
    results.push({name, selector: sel, changed,
                  hashBefore: before2, hashAfter: after});
  }

  const passed = results.filter((r) => r.changed).length;
  fs.writeFileSync(path.join(SHOT_DIR, RESULTS_NAME),
                   JSON.stringify({url: indexUrl, passed, total: results.length, results}, null, 2));
  console.log("\n[test] RESULT: " + passed + "/" + results.length + " buttons changed the framebuffer");
  for (const r of results)
    console.log("   ", r.changed ? "OK  " : "FAIL", r.name);

  await browser.close();
  if (server) server.close();
  process.exit(passed === results.length ? 0 : 1);
})().catch((e) => {
  console.error("[test] FATAL", e);
  process.exit(1);
});
