# STATUS — 小貓中文系統 js-dos demo

本檔記錄本任務（可人類驗證的 js-dos web demo）的實作結果、證據與決策。
所有指令都在 `/mnt/disk3/work/21434/temp/w/meowcn` 執行過並觀察輸出。

## 1. 交付清單

| # | 交付項 | 狀態 | 證據 |
|---|---|---|---|
| 1 | 可重現建置 `build/meow.exe` | ✅ | `./build.sh` exit 0；`build/meow.exe` 25,226 B |
| 2 | 無頭 DOS 決定性證明（Big5/ASCII 斷言） | ✅ | `demo/docs/evidence/` |
| 3 | `demo/meow.jsdos`（`.jsdos/` + `mnt/` + 4 資料檔 + `MEOW.EXE`） | ✅ | 301,168 B，`unzip -l` 9 entries |
| 4 | `demo/index.html`（js-dos 8.3.3 + 按鈕列） | ✅ | 6 個按鈕全部可注入按鍵 |
| 5 | puppeteer 無頭按鈕/Framebuffer 驗證 | ✅ | 6/6 changed；`demo/docs/screenshots/` |
| 6 | `README.md` / `STATUS.md` | ✅ | 本檔與 `README.md` |
| 7 | 驗證步驟動畫 GIF 嵌入 README 說明章節 | ✅ | `demo/docs/screenshots/meow-demo.gif`；§9 |

## 2. 建置結果

```
$ bash build.sh
[meow] OpenWatcom 已安裝
[meow] 重新產生字型與注音對照表 (pypinyin 可用) ...
[meow] 編譯 16-bit DOS 執行檔 ...
[meow] 打包 js-dos bundle demo/meow.jsdos ...
EXIT=0

build/meow.exe   25,226 bytes  sha1=bab514289611a2ffe48aa1ab213550852b7e9fec
demo/meow.jsdos 301,168 bytes  sha1=153c510b5b5dbf1ab271d22af0974f43f5ae299f
```

`demo/meow.jsdos` 內容（`unzip -l`）：

```
mnt/MEOW.EXE   25226   mnt/MEOW.FNT 447136
mnt/ASCII.FNT   4096   mnt/SYM.FNT    1344   mnt/ZHUYIN.TBL 22804
.jsdos/dosbox.conf (core=dynamic, cycles=max, autoexec: MEOW.EXE -g)
.jsdos/jsdos.json  {"version":"8.3.3 (7ddb3e8e0f7752722bcdfbb92f435489)"}
```

## 3. DOS 決定性證明

指令：`bash demo/test/dos_selftest.sh`（以 `xvfb-run dosbox` 無頭執行 `MEOW.EXE -t`）

`demo/docs/evidence/assert.txt`：

```
Big5 小 (a470): OK
Big5 貓 (bfdf): OK
Big5 中 (a4a4): OK
Big5 文 (a4e5): OK
ASCII Meow  : OK
ASCII  OK   : OK
screen row 1: 小貓> Meow小貓中文 OK
```

`demo/docs/evidence/MEOWLOG.TXT` 對應：

```
Meow CN start. freeCnvKB=547 blockParas=5522
=== SELFTEST START ===
KEY commit ascii 'M'
KEY commit ascii 'e'
KEY commit ascii 'o'
KEY commit ascii 'w'
-- type Chinese: --
KEY commit big5=A470
KEY commit big5=BFDF
KEY commit big5=A4A4
KEY commit big5=A4E5
KEY commit ascii ' '
KEY commit ascii 'O'
KEY commit ascii 'K'
KEY enter
...
=== SELFTEST END ===
```

`DEMO.TXT` 為 Big5 畫面格；第 1 列（offset 0）即
`a4 70 bf df a4 a4 a4 e5`（小貓中文），並含 ASCII `Meow` / `OK`。
dosbox 日誌：`demo/docs/evidence/dosbox.log`。

## 4. js-dos 按鍵注入：實際有效的機制

1. 用 `Dos(el, { onEvent })` 取得 `CommandInterface`：
   js-dos 8.3.3 在 `postJsDosEvent(store, "ci-ready", ci)` 時呼叫
   `options.onEvent("ci-ready", ci)`，這是公開且穩定的取得 `ci` 方式。
2. 直接呼叫 **`ci.sendKeyEvent(keyCode, true/false)`**，`keyCode` 用 js-dos 的
   **DOS keycode**：Ctrl=341、Shift=340、Space=32、Enter=257、Esc=256、
   Backspace=259、字母=ASCII 大寫（A=65…）。
3. 組合鍵以「mod down → key down → key up → mod up」順序，且各步之間
   `await sleep(...)`；單鍵也是 down/up 分開並留 150 ms。
4. 失敗的嘗試（已排除）：
   * 傳瀏覽器 keycode（Ctrl=17、Enter=13、Esc=27）→ DOS 端收到錯誤鍵。
   * `simulateKeyPress(...)` 一次丟多鍵 → 太快的 down/up 會遺失或誤判。
   * 不等待的連續 `sendKeyEvent` → BIOS 鍵盤緩衝溢位、字元掉落。

`demo/index.html` 中的 `KEY` 常數與 `tap()` / `chord()` 即上述做法。

## 5. 無頭按鈕驗證（puppeteer）

指令：

```
NODE_PATH=/mnt/disk3/work/21434/temp/w/qemu-work/boottest/node_modules \
  node demo/test/headless_test.js
```

結果：**6/6 按鈕都讓 framebuffer hash 改變**（`demo/docs/screenshots/results.json`）。

| 按鈕 | hash before → after | changed |
|---|---|---|
| 01 type-demo | 4232641965 → 3768124314 | ✅ |
| 02 backspace | 3768124314 → 4277856938 | ✅ |
| 03 enter | 4277856938 → 3768124314 | ✅ |
| 04 toggle-zh | 3768124314 → 272470262 | ✅ |
| 05 full-half | 272470262 → 716362672 | ✅ |
| 06 esc-clear | 716362672 → 608471679 | ✅ |

截圖（每個狀態各一張原始 framebuffer `.raw.png` 與全頁 `.page.png`）：

```
demo/docs/screenshots/00-boot.{raw,page}.png
demo/docs/screenshots/01-type-demo.{raw,page}.png   # Meow小貓中文 OK
demo/docs/screenshots/02-backspace.{raw,page}.png
demo/docs/screenshots/03-enter.{raw,page}.png
demo/docs/screenshots/04-toggle-zh.{raw,page}.png   # 狀態列 英數→中文
demo/docs/screenshots/05-full-half.{raw,page}.png   # 狀態列 半形→全形
demo/docs/screenshots/06-esc-clear.{raw,page}.png   # 清空輸入區
demo/docs/screenshots/results.json
```

## 6. 決策與理由

* **`workerThread: false` + `backend: "dosbox"`**：避免 SharedArrayBuffer /
  COOP-COEP 需求，且主執行緒送鍵即時、無頭測試較穩定。
* **`core=dynamic`, `cycles=max`**：js-dos 內建 DOSBox 預設 `auto` 對本程式太慢，
  改成 `max` 後每個按鍵能在數百毫秒內完成。
* **dirty-row 重繪**（`src/screen.c`）：原本每次按鍵重繪 30 列，改為只重繪
  有變動的列並在游標移動時重繪新舊兩列；這是讓按鈕「點了就看得到」的關鍵。
* **Esc 語意**：原本 Esc 只在中文模式清除 preedit，若無 preedit 則畫面無變化。
  為讓「Esc 清除」按鈕必定可見，改為清空輸入區（第 1–27 列）並把游標歸位；
  ET3 的 `Ctrl+Space` 中/英仍為主要切換鍵，未加其他 alias。
* **按鈕互斥**：`busy` 鎖讓執行中的按鈕停用全部按鈕，避免示範打字與下一個按鈕
  交錯造成不確定。
* **測試前清除 IndexedDB**：js-dos 會用 IndexedDB（`js-dos-cache (guest)`）
  以 URL 為 key 快取 bundle；`headless_test.js` 先透過 CDP
  `Storage.clearDataForOrigin` 清掉本機來源的儲存，確保每次都載到最新
  `meow.jsdos`（CDN 快取不受影響）。

## 7. 已知限制 / 未解問題

* 使用 CDN 的 js-dos 與 emulator wasm；首次載入需網路連線到 jsDelivr。
* 中文輸入依賴 `ZHUYIN.TBL` 的注音對應；同音字以候選字選單呈現。
* 按鈕列的「Backspace / Esc」在有內容或非空白時才會有明顯視覺變化；
  連續按同一 toggle（Ctrl+Space 兩次）會回到原狀態，屬預期行為。
* 已發佈到 GitHub Pages 並以 LIVE URL 完成無頭驗證（見 §8），6/6 按鈕改變 framebuffer。

## 8. GitHub Pages 發佈與 LIVE 無頭驗證

* Repo：<https://github.com/yl01inve/meowcn>
* Pages：<https://yl01inve.github.io/meowcn/>
* 發佈 commit：`e3a8b35e7f4eb78482617567c8527c0667522606`
* Pages build：`status=built`，build id `1481313530`，來源 `main` / `/`。
* 發佈樹排除：`tools/watcom/`、`tools/*.tar.xz`（148 MB）、`tools/__pycache__/`、
  `tools/*.log`、`build/*.obj`、`build/pv.exe`、`pv.err`、`*.PPM`、
  `demo/docs/screenshots/` 以外的 scratch 圖；保留 `src/`、`data/`、
  `tools/gen_data.py`、`tools/unifont.hex`、`build/meow.exe`、
  `demo/`（含 `meow.jsdos`、`docs/`）、`README.md`、`STATUS.md`、`build.sh`、`Makefile`。
  另有 `.gitignore`、`.nojekyll` 與根目錄 `index.html` landing page。
  所有 blob 均 < 95 MB（最大檔案量級為 `data/MEOW.FNT` 447 KB）。

### 8.1 HTTP 驗證（全部 200）

| URL | HTTP | Content-Type |
|---|---|---|
| https://yl01inve.github.io/meowcn/ | 200 | text/html |
| https://yl01inve.github.io/meowcn/demo/ | 200 | text/html |
| https://yl01inve.github.io/meowcn/demo/meow.jsdos | 200 | application/octet-stream (301,168 B) |
| https://yl01inve.github.io/meowcn/README.md | 200 | text/markdown |
| https://yl01inve.github.io/meowcn/demo/docs/screenshots/01-type-demo.raw.png | 200 | image/png |

### 8.2 LIVE 無頭按鈕驗證

`demo/test/headless_test.js` 已參數化：設定 `MEOW_DEMO_URL` 時直接驅動遠端
URL（否則如往常起本機靜態伺服器）；LIVE 結果寫入
`demo/docs/screenshots/results-live.json`。

```
cd meowcn-publish
demo/test/headless_test.js \
  MEOW_DEMO_URL=https://yl01inve.github.io/meowcn/demo/
```

結果：**6/6 buttons changed the framebuffer**（boot hash `4232641965`；
與本機 §5 完全相同的 hash 序列，證明 LIVE 頁面與本機版本一致）：

| 按鈕 | hash before → after | changed |
|---|---|---|
| 01 type-demo | 4232641965 → 3768124314 | ✅ |
| 02 backspace | 3768124314 → 4277856938 | ✅ |
| 03 enter | 4277856938 → 3768124314 | ✅ |
| 04 toggle-zh | 3768124314 → 272470262 | ✅ |
| 05 full-half | 272470262 → 716362672 | ✅ |
| 06 esc-clear | 716362672 → 608471679 | ✅ |

證據：`demo/docs/screenshots/results-live.json` 及由 LIVE 執行重新產生的
`demo/docs/screenshots/0N-*.raw.png` / `.page.png`。

## 9. 驗證步驟動畫 GIF（README 說明章節）

* 先以 LIVE 無頭測試重新擷取 7 張 `0N-*.page.png`（見 §8.2），再由
  `demo/test/make_demo_gif.py`（Pillow）產生
  `demo/docs/screenshots/meow-demo.gif`。
* 規格：**7 格、每格 3000 ms、`loop=0`（無限循環）**、寬 820 px、
  384,414 B；每格帶步驟說明橫幅（00 開機、01 打字示範：小貓中文、
  02 Backspace、03 Enter、04 中/英切換、05 全/半形、06 Esc 清除）。
* `README.md` 於 demo 章節後新增「## 4.3 驗證步驟說明（動畫，每格 3 秒）」，
  內嵌 `![小貓中文系統 驗證步驟](demo/docs/screenshots/meow-demo.gif)`，
  並逐項列出 7 個步驟的觀察重點。
* 發佈 commit：`15bf4cdcf250c00ff3936b0ba416381b65e6bb0e`。
* LIVE 驗證（全部通過）：
  * `GET https://api.github.com/repos/yl01inve/meowcn/pages` →
    `status=built`，來源 `main` / `/`（需帶 token；未帶時被 GitHub 限流回 404）。
  * `GET .../demo/docs/screenshots/meow-demo.gif` → 200 `image/gif`，384,414 B。
  * `GET .../README.md` → 200，內容含 `demo/docs/screenshots/meow-demo.gif`。
  * 下載 LIVE GIF 以 PIL 斷言：7 格、每格 duration 3000 ms、`loop=0`。
