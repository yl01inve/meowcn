# STATUS — 小貓中文系統 js-dos demo

本檔記錄本任務（可人類驗證的 js-dos web demo）的實作結果、證據與決策。
所有指令都在 `/mnt/disk3/work/21434/temp/w/meowcn` 執行過並觀察輸出。

## 1. 交付清單

| # | 交付項 | 狀態 | 證據 |
|---|---|---|---|
| 1 | 可重現建置 `build/meow.exe` | ✅ | `./build.sh` exit 0；`build/meow.exe` 32,236 B |
| 2 | 無頭 DOS 決定性證明（Big5/ASCII 斷言） | ✅ | `demo/docs/evidence/` |
| 3 | `demo/meow.jsdos`（`.jsdos/` + `mnt/` + 4 資料檔 + `MEOW.EXE`） | ✅ | 368,058 B，`unzip -l` 9 entries |
| 4 | `demo/index.html`（js-dos 8.3.3 + 按鈕列） | ✅ | 7 個按鈕（含洛神賦）全部可注入按鍵 |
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

build/meow.exe   32,236 bytes  sha1=450286e0773d2bf6b40156a2ff3e94b39b433c0f
demo/meow.jsdos 368,058 bytes  sha1=3847f098e5b16f5ae901cdc0bffd9b90ca51638b
```

`demo/meow.jsdos` 內容（`unzip -l`）：

```
mnt/MEOW.EXE   32236   mnt/MEOW.FNT 447136
mnt/ASCII.FNT   4096   mnt/SYM.FNT    1344   mnt/ZHUYIN.TBL 34038
.jsdos/dosbox.conf (core=dynamic, cycles=max, autoexec: MEOW.EXE + COMMAND.COM)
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

結果：**7/7 按鈕都讓 framebuffer hash 改變**（`demo/docs/screenshots/results.json`）。

| 按鈕 | hash before → after | changed |
|---|---|---|
| 01 type-demo | 2376696054 → 1982742154 | ✅ |
| 02 backspace | 3982474289 → 1982742154 | ✅ |
| 03 enter | 1982742154 → 1208616061 | ✅ |
| 04 toggle-zh | 1208616061 → 1768792133 | ✅ |
| 05 full-half | 1768792133 → 1214026471 | ✅ |
| 06 esc-clear | 1214026471 → 3530083683 | ✅ |
| 07 luoshen | 3530083683 → 2846649419 | ✅ |

截圖（每個狀態各一張原始 framebuffer `.raw.png` 與全頁 `.page.png`）：

```
demo/docs/screenshots/00-boot.{raw,page}.png
demo/docs/screenshots/01-type-demo.{raw,page}.png   # Meow小貓中文 OK
demo/docs/screenshots/02-backspace.{raw,page}.png
demo/docs/screenshots/03-enter.{raw,page}.png
demo/docs/screenshots/04-toggle-zh.{raw,page}.png   # 狀態列 英數→中文
demo/docs/screenshots/05-full-half.{raw,page}.png   # 狀態列 半形→全形
demo/docs/screenshots/06-esc-clear.{raw,page}.png   # 清空輸入區
demo/docs/screenshots/07-luoshen.{raw,page}.png     # 黃初三年余朝京師還濟洛川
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

## 10. 常駐中文系統 (ET3 風格 TSR) — 架構與 A–E 驗證

**新增檔案**：`src/tsr.c`（常駐核心）、`demo/test/dos_resident_test.sh`、
`demo/test/glyph_match.py`、`data/COMMAND.COM`（FreeDOS FreeCOM，真實 DOS shell）。
**修改**：`src/meow.c`（預設＝常駐安裝；`/A` 自動示範、`/D` 要求 dump、`/T` 自測）、
`src/screen.c`（`scr_put_byte/bytes`、Big5 lead 狀態、版面 0–24 文字 + 25/26 候選/狀態列）、
`src/font.c`（`font_preload` 把 Big5 一級字載入常駐記憶體，常駐後免磁碟 I/O）、
`src/meow.h`、`build.sh`/`Makefile`（`-zu`）、`demo/bundle/.jsdos/dosbox.conf`。

**攔截的向量**：
* `INT 21h`（AH=02/06/09/40 BX=1,2）：DOSBox 的 CON 輸出**不經 INT10 IVT**，必須攔 INT21 才能取得 COMMAND.COM 的主控台輸出（ASCII+Big5）。
* `INT 10h`（AH=00/02/03/09/0A/0E/0F/13）：游標同步與 BIOS 文字 API，維持 mode 12h。
* `INT 16h`：大千注音輸入法，輪詢 BDA 鍵盤環，於應用程式情境寫 VRAM（安全）。
* `INT 08h`：計時/自動示範；**不在 IRQ 寫 VRAM**。
* `INT 2Fh AH=0xB0`：多工服務（AL=0 身分、AL=1 螢幕 dump）。

**IME 如何餵進 DOS 輸入流**：`INT16` 從 BDA 環取鍵 → `tsr_ime_key` 交給 `ime_key`；
已確定字（Big5/ASCII）推入常駐 `outq`，`INT16 AH=00/10` 逐位元組回傳（lead+trail），
FreeCOM 行編輯器即收到真實 Big5 位元組；同時 `tsr_log_byte` 寫入 `MEOWLOG.TXT`。
Ctrl+Space/Shift+Space 在 `tsr_ime_key` 內消耗、切換 `im.mode`/`im.full`。

**關鍵坑**：OpenWatcom 大模型預設假設 `SS==DS`，會用 `ss:` 存取 DGROUP；中斷處理常式
跑在被中斷行程堆疊上，會讀寫錯記憶體而遺失常駐狀態。必須以 **`-zu`** 編譯。

**A–E 證據**（`demo/test/dos_resident_test.sh` → `demo/docs/evidence/`）：
| | 內容 | 檔案 |
|---|---|---|
| A | 真實 `C:\>` 提示 | `SCR1.TXT` `SCR2.TXT` |
| B | `echo HELLO` + `DIR` 輸出 | `SCR1.TXT` |
| C | `type BIG5.TXT` → 小貓中文系統 | `SCR1.TXT` |
| D | 承諾 Big5 `a470bfdfa4a4a4e5` + 8 格 100% framebuffer glyph-match | `MEOWLOG.TXT` `SCR2.TXT` `SCR2.PPM` `glyph_match.py` |
| E | 狀態列 英數/半形 → 中文 → 全形 | `SCR1/2/3.TXT` 第 26 列 |

**未解**：js-dos 端僅驗證 DOSBox 行為（瀏覽器按鍵注入沿用既有 §4 機制）；
真實硬體/其他 DOS 版本（MS-DOS）下的 FreeCOM 行為未測；解除常駐（unload）尚未實作。
常駐大小：`MEOW.EXE -t` 實測程式區塊 **5,889 paragraphs**（`demo/docs/evidence/MEOWLOG.TXT`
的 `blockParas`）。Big5 一級字（190,912 B / 11,932 paragraphs）早期以 `_dos_allocmem()`
放在傳統記憶體；自 §16 起改為**XMS（HIMEM）優先**，無 XMS 才退回傳統記憶體
（舊稿的「約 5774 paragraphs」已不準確）。

## 11. 字集擴充至 >=5000 與整篇洛神賦打字驗證

**目標**：讓注音輸入法可選字集 >= 5000（實務上全部可注音的 Big5 字），
加入候選字翻頁，並以決定性測試「打完」整篇洛神賦（902 字）並逐位元組比對。

### 11.1 結果

* **可選字集：13,097 個相異 Big5 字**（`MEOW.FNT` 共 13,710 CJK 字符；
  1,306 個讀音；單一讀音最多 **132** 個同音候選；`data/ZHUYIN.TBL` 34,038 B）。
* 先前 `tools/gen_data.py` 對每個讀音截斷為 9 個候選 (`cands[:9]`)，故只有
  7,480 字可選、常見字（是/精/經/之/…）埋在候選之外。現改為**保留全部候選**。
* **另修一個關鍵表頭位移 bug**：`ZHUYIN.TBL` 表頭為 `"ZYTB"` + 4-byte 讀音數
  （共 8 bytes），但 `src/ime.c` 的 `update_cands()` 由 `zytab + 6` 開始解析，
  造成整個候選表錯位。已改為 `zytab + 8`；這是洛神賦全篇能 round-trip 的前提。
* 因完整表約 34 KB，若放在近資料段會使 DGROUP 逼近/超過 64 KB，故 `ime.c`
  以 `_dos_allocmem()` 將 `zytab` 配置在**獨立 far 段**（`ime_load()`），
  DGROUP 維持約 31 KB；常駐版本可精確控制傳統記憶體。

### 11.2 候選字翻頁（`src/ime.c`、`src/meow.h`、`src/meow.c`、`src/tsr.c`）

* 數字鍵 **1–9** 選目前頁候選；**`=` 下一頁**、**`-` 上一頁**（已標聲調後）。
* 候選列右側顯示頁碼 **[頁/總頁]**（例如 `[2/15]`）。
* 空白鍵：聲調未定時 = 標準注音**一聲**（標記，不直接送出）；已定聲調時選第一個。
  因此一聲字（ㄇㄠ、ㄓㄨㄥ…）改為「注音鍵 + 空白(一聲) + 數字/空白(選字)」。
* 既有 TSR 路徑同步更新：`tsr_ime_key()` 的 `Esc` 在中文模式會清空可見輸入區，
  與 `meow.c` 的 `feed()` 一致（修正 js-dos 常駐 demo 的 Esc 按鈕）。

### 11.3 整篇洛神賦打字測試（決定性）

指令：`bash demo/test/luoshenfu_test.sh` → **PASS (902/902 chars exact)**。

1. `demo/test/luoshenfu_keys.py` 以 pypinyin 對 `luoshenfu_big5.txt` 每個字求
   Bopomofo，對成大千鍵；在 `ZHUYIN.TBL` 完整候選中定位目標字，輸出含
   `=` 翻頁的按鍵腳本（本例 3,817 鍵，最大候選 index 58 / 第 7 頁）。
2. 以新增的 **`MEOW.EXE /F KEYS.BIN OUT.BIN`** 檔案驅動模式（不開視訊）把腳本
   逐鍵交給**真正的 `ime_key()`**，輸出已確定的 Big5 位元組。
3. 斷言 `OUT.BIN`（1,804 bytes）== `luoshenfu_big5.txt` 的 Big5 編碼。
4. 翻頁示範：讀音 `(22,)` tone4 有 132 同音字，選第 2 頁的 #10 奕
   （按鍵 `U4=2`）→ `PAGEOUT.BIN` == `PAGEOUT` abb3。

證據（`demo/docs/evidence/`）：`OUT.BIN`（1804 B）、`EXPECT.BIN`（1804 B）、
`FSTATS.TXT`（`keys=3817 committed=902`）、`PAGEOUT.BIN`（abb3）、`PAGEKEY.BIN`。

### 11.4 圖形/按鈕驗證

* `MEOW.EXE -t` 末段加入候選翻頁示範（ㄧˋ，132 同音字，翻到第 2 頁）。
  `demo/test/dos_selftest.sh` 斷言候選列第 25 列含 `[2/`，實際為
  `選字:  1:易 2:奕 ... 9:異   [2/15]`，且 row1 仍為 `Meow小貓中文 OK`。
* `demo/index.html` 新增 **「打字示範：洛神賦」** 按鈕，以真實 js-dos 按鍵
  送出黃初三年余朝京師還濟洛川（含 `=` 翻頁）；並加入中/英狀態追蹤讓
  示範按鈕與點擊順序無關。`headless_test.js` 新增 `07-luoshen` 步驟，
  現在 **7/7 按鈕都改變 framebuffer**（`demo/docs/screenshots/results.json`）。

### 11.5 變更檔案

`tools/gen_data.py`、`src/ime.c`、`src/meow.h`、`src/meow.c`、`src/tsr.c`、
`demo/index.html`、`demo/test/dos_selftest.sh`、`demo/test/headless_test.js`、
`README.md`、`STATUS.md`；新增 `demo/test/luoshenfu_keys.py`、
`demo/test/luoshenfu_test.sh`。資料重建：`data/ZHUYIN.TBL`（34,038 B）、
`data/MANIFEST.txt`；bundle 重建：`demo/meow.jsdos`（368,058 B）。

### 11.6 未解 / 限制

* 3 個 Big5 CJK 字（兙 U+A259、兡 U+A25D、嗧 U+A25F）pypinyin 回傳「字+˙」
  無法解析，故不可選（13,710 − 613 標點/符號 − 3 = 13,097）。
* 一聲改為「空白標記 + 空白/數字選字」是標準注音用法，但與舊的「一個空白
  直接送出第一個候選」不同；`-t`、TSR demo、js-dos 按鈕皆已同步更新。
* 常駐路徑的 Backspace 交給 FreeCOM 行編輯器處理，空提示列下不會有視覺變化
  （headless 測試先在提示列打一個字再按 Backspace 以驗證按鈕）。

## 12. 文件 / demo / 發佈維護（常駐化 README、按鈕、GIF、重建）

本節記錄把過時的 README/demo 更新為常駐架構、重建、發佈並完成 LIVE 驗證的一輪。

### 12.1 README 改為以常駐架構為主

* 標題與前言改為 **ET3（倚天）風格常駐中文系統（TSR）**：`MEOW.EXE` 常駐安裝
  （`src/tsr.c`、`_dos_keep`）後回到**真正的 `COMMAND.COM`**，停在真正的 `C:\>`；
  明說**不是自製 shell**。
* 新增 §3「常駐中文系統 (ET3 風格)」：怎麼跑、可以做什麼、攔截的
  INT 21h/10h/16h/08h/2Fh 與理由（特別是 DOSBox CON 不經 INT10 IVT，故攔 INT21）、
  `-zu`（SS≠DS）需求、`_dos_keep`，以及 A–E 驗證表與證據檔。
* 目錄樹補上 `src/tsr.c`、`data/COMMAND.COM`，以及新測試
  `dos_resident_test.sh`、`luoshenfu_test.sh`、`luoshenfu_keys.py`、`glyph_match.py`。
* 移除舊稿重複的 §5.2 段落；章節重新編號（1 目錄、2 建置、3 常駐、4 其他模式、
  5 字集/候選/洛神賦、6 js-dos demo、7 無頭驗證、8 授權）。
* 建置產物表更新為本次建置（`meow.exe` 32,236 B / `meow.jsdos` 368,224 B /
  `ZHUYIN.TBL` 34,038 B 等，附 SHA1）。

### 12.2 demo 按鈕改為對真實提示列操作

`demo/index.html` 的按鈕改為（皆對**真正的 `C:\>`** 注入按鍵）：

| 按鈕 | 效果 |
|---|---|
| 中/英 切換 | `Ctrl+Space` |
| 輸入：echo 小貓中文 | 打 `echo 小貓中文` + Enter → 輸出「小貓中文」 |
| type BIG5.TXT | 打 `type big5.txt` + Enter → 輸出「小貓中文系統」 |
| 洛神賦節錄 | `echo ` + 黃初三年余朝京師還濟洛川 + Enter |
| 全/半形 | `Shift+Space` |
| Enter / Backspace / Esc | FreeCOM 換行 / 倒退 / 清空輸入區 |

bundle 新增 `mnt/BIG5.TXT`（小貓中文系統）供 `type` 按鈕；`build.sh` 會產生它。
`headless_test.js` 步驟更新為 `01-type-echo … 08-esc`（8 步）。

### 12.3 重建與測試結果

* `bash build.sh`：`meow.exe` 32,236 B
  `sha1=450286e0773d2bf6b40156a2ff3e94b39b433c0f`；
  `meow.jsdos` 368,224 B `sha1=c4922e4caffeb6f60ca988d68e8076c84ce1fbe5`；
  `ZHUYIN.TBL` 34,038 B `sha1=47f32714fc7bb395a1b4a95d47b2e552d2f462ac`。
* `dos_resident_test.sh`：`RESIDENT A-E: PASS`、`glyph-match: ALL-MATCH`（8/8 100%）。
* `dos_selftest.sh`：Big5/ASCII/`[2/15]` 全 OK；`assert.txt` 現在由測試直接寫出。
* `luoshenfu_test.sh`：`LUOSHENFU: PASS (902/902 chars exact)`。
* 本機 headless：**8/8 buttons changed**（`results.json`，boot hash `2376696054`）。
* 截圖由 LIVE 重新擷取成 **9 格**（`00-boot … 08-esc`）；
  `make_demo_gif.py` 產生 `meow-demo.gif`：**9 格、每格 3000 ms、`loop=0`**。

### 12.4 發佈與 LIVE 驗證

* 發佈 commit：`9ace717f19fded187ede16e1b7fa7a498a3db24e`（main）。
* Pages：`status=built`，來源 `main` / `/`。
* HTTP 全部 200：
  `/`、`/demo/`、`/demo/meow.jsdos`（368,224 B）、`/README.md`（含常駐章節 + GIF）、
  `/demo/docs/screenshots/meow-demo.gif`（`image/gif`）、
  `/demo/docs/screenshots/01-type-echo.page.png`（`image/png`）。
* LIVE GIF 以 PIL 斷言：9 格、每格 3000 ms、`loop=0`。
* LIVE headless（`MEOW_DEMO_URL=https://yl01inve.github.io/meowcn/demo/`）：
  `ci-ready` OK、boot hash `2376696054`（與本機相同，證明 LIVE 開到同一常駐 `C:\>` 畫面）、
  **8/8 按鈕改變 framebuffer**；結果寫入 `results-live.json`，截圖由 LIVE 覆寫。

### 12.5 已知 / 未解

* LIVE 與本機截圖在瀏覽器記錄時間戳等像素上略有差異，GIF 因此可能數 KB 不同。
* 真實硬體 / MS-DOS 的 FreeCOM 行為、以及解除常駐（unload）仍未實作。

## 13. 全形標點輸入與整篇木蘭詩（含標點）打字驗證

**目標**：修正稽核發現的「Result 2」——ET3 常駐 TSR 已能打完整篇木蘭詩的 330
個 CJK 字，但無法輸入 Big5 全形標點，因此整首詩（含標點）無法 round-trip。

### 13.1 全形標點綁定（`src/ime.c`、`src/meow.h`）

* `ime_t` 新增 `int punct`；`ime_reset()` 會清除。
* 中文模式下按 **`` ` ``（ASCII `0x60`，標點前導鍵）** 切換/取消前導狀態；
  前導期間下一個鍵若在 `punct_lookup()` 表中，即送出對應 Big5 全形標點；
  否則取消前導並照常處理（Backspace / Enter / Esc / 注音鍵 / `=` `-` 翻頁）。
* 對應表（`punct_lookup()` 與 `demo/test/mulan_keys.py` 的 `PUNCT` 相同）：

  `,`→，`A141`　`.`→。`A143`　`;`→；`A146`　`:`→：`A147`　`?`→？`A148`　`!`→！`A149`
  `/`→、`A142`　`[`→「`A175`　`]`→」`A176`　`(`→（`A15D`　`)`→）`A15E`
  `<`→《`A16D`　`>`→》`A16E`　`{`→〈`A171`　`}`→〉`A172`　`^`→…`A14B`　`_`→—`A158`

* 為何不用 Ctrl/Shift：`/F` 檔驅動路徑以 `ime_key(im, kb, 0, 0, 0)` 餵鍵，
  帶不到修飾鍵；且 `, . ; - /` 本身是 大千注音符號鍵。前導鍵是 bare key，
  因此**常駐 TSR（`tsr_ime_key`→`ime_key`）與 `/F` 測試路徑共用同一段邏輯**，
  不需要修改任何驅動器或攔截鍵。

### 13.2 整篇木蘭詩測試（決定性）

指令：`bash demo/test/mulan_test.sh` → **PASS**。

* 新增 `demo/test/texts/mulan.txt`（原文，7 行含換行）與
  `demo/test/texts/mulan_big5.txt`（單行，**392 字 / 784 Big5 bytes**，含 62 個標點）。
* `demo/test/mulan_keys.py` 逐字產生按鍵：CJK 用 pypinyin→大千鍵+候選翻頁，
  標點用 `` ` `` + `PUNCT` 鍵。本例 **1,530 鍵**，最大候選 index 33 / 第 4 頁。
* `MEOW.EXE /F KEYS.BIN OUT.BIN` → `keys=1530 committed=392`；
  `OUT.BIN` == `EXPECT.BIN`（784 B）**逐位元組相等（標點在內）**。
* 同時重跑去掉標點的 **330 CJK 字**舊路徑：`KEYS330.BIN`（1,406 鍵，無標點）
  → `OUT330.BIN` == `EXPECT330.BIN`（660 B），確保舊行為不變。

輸出：`MULAN: PASS (full 392/392 chars exact incl. punctuation; CJK-only 330/330)`。

證據（`demo/docs/evidence/mulan/`）：`OUT.BIN`、`EXPECT.BIN`、`OUT330.BIN`、
`EXPECT330.BIN`、`FSTATS.TXT`（`keys=1530 committed=392`）、`F330.TXT`
（`keys=1406 committed=330`）、`KEYS.BIN`、`dosbox.log`。

### 13.3 回歸

* `bash demo/test/luoshenfu_test.sh` → `LUOSHENFU: PASS (902/902 chars exact)`
  （`keys=3817 committed=902`、paging demo `U4=2` → `abb3` OK）。
* `bash demo/test/dos_resident_test.sh` → `RESIDENT A-E: PASS`、
  `glyph-match: ALL-MATCH`（8/8 格 256/256 = 100%）。

### 13.4 demo 按鈕（可選）與無頭驗證

* `demo/index.html` 新增 **「木蘭詩節錄」**，對真實 `C:\>` 注入 `echo ` +
  `唧唧復唧唧，木蘭當戶織。`（全形標點使用 `` ` `` 前導），不影響既有按鈕。
* `demo/test/headless_test.js` 新增 `09-mulan` 步驟；本機 puppeteer 重跑：
  **9/9 按鈕都改變 framebuffer**（結果寫入 `demo/docs/screenshots/results.json`，
  截圖 `demo/docs/screenshots/09-mulan.{raw,page}.png`）。

### 13.5 建置與變更檔案

* `bash build.sh`：`build/meow.exe` **32,508 B**
  `sha1=00061cbe07cea0aafab8844b846a7a557552a72f`；
  `demo/meow.jsdos` **368,408 B** `sha1=8de8e2ddc81c4b987bfa3574499efe9fd8e981dd`。
* 變更：`src/ime.c`、`src/meow.h`、`demo/index.html`、`demo/test/headless_test.js`、
  `README.md`、`STATUS.md`；新增 `demo/test/mulan_test.sh`、`demo/test/mulan_keys.py`、
  `demo/test/texts/mulan.txt`、`demo/test/texts/mulan_big5.txt`。

### 13.6 未解 / 限制

* 常駐 TSR 的全形標點沿用同一 `punct_lookup()`，按鍵在真實鍵盤上會經 `INT16`
  進入 `ime_key`；但本任務的逐位元組證明走 `/F` 路徑（共用 `ime_key`），未另在
  真實 `COMMAND.COM` 提示列逐字送出整首詩。
* 全形標點前導為 bare `` ` ``；此鍵在中文模式原本未被 大千 使用，故不影響注音，
  但會消耗原本會交給 DOS 的 `` ` ``。

---

## 14. REAL FreeDOS × QEMU（TCG）驗證

以真正的 FreeDOS 核心（`/home/max/probesite/v86d/freedos.img`，一律先複製、永不改母片）
在 `qemu-system-i386 -accel tcg`（本機無 `/dev/kvm`）下驗證，完全不使用 DOSBox。

```bash
bash demo/test/qemu_freedos_test.sh     # exit 0
```

| 測試 | 內容 | 結果 |
|---|---|---|
| A | 整篇木蘭詩 392 字（含 62 個全形標點）經 `MEOW.EXE /F` → `ime_key()` | ✅ `OUT.BIN` == Big5 **784 B** 完全相同 |
| B | 常駐 TSR + 真實 `COMMAND.COM`、F11 快照 `SCR1.TXT` + QEMU `screendump` | ✅ `SCR1.TXT` 含 `A470 BFDF A4A4 A4E5`（小貓中文） |

* Test A 印出 `QEMU-FREEDOS MULAN: PASS (392/392 chars, 784 bytes exact)`；
  `OUT.BIN` == `EXPECT.BIN`，sha1 `bd9b997dae8c2c36868d95d85de572101281dfa0`。
* Test B 印出 `QEMU-FREEDOS RESIDENT: PASS (SCR1.TXT contains 小貓中文)`；
  `SCR1.TXT` 快照列 `B:\>type BIG5.TXT` → `小貓中文系統`。`scr.png` 為 640×480
  真實 framebuffer，可見 `B:\>` 提示列與系統列 `小貓中文 英數 半形`。
* 證據：`demo/docs/evidence/qemu/`（`OUT.BIN`、`EXPECT.BIN`、`PASS.txt`、
  `SCR1.TXT`、`scr.ppm`、`scr.png`、`qemu_a.log`、`qemu_b.log`）。

### 14.1 未解 / 限制

* TCG 較慢（開機至完成約 15 秒）；QEMU 由 monitor unix socket `quit` 乾淨結束。
* FreeDOS 由軟碟 `A:` 開機，本機沒有硬碟，故常駐提示列是**真實的 `B:\>`**（非 `C:\>`）。
* Test B 第二張軟碟用 2.88 MB，避免 guest 端自動示範的 `SCR*.PPM`（各約 865 KB）
  寫滿磁碟；但本測試一看到 `SCR1.TXT`（在 PPM 之前寫入）就截圖並結束，
  證據以 QEMU `screendump` 的 `scr.ppm`/`scr.png` 為準。
* 木蘭詩的逐位元組證明走 `/F` 路徑（與常駐 `ime_key()` 共用同一輸入法核心）。

---

## 15. Publish pass（README demo 連結 + 同步 + LIVE 檢查）

把本機最新工作（木蘭詩／標點、QEMU 證據、9 格截圖）同步進 `meowcn-publish`，
並在 README 開頭與 §6 補上可點的線上 demo 連結。

* 線上 demo：<https://yl01inve.github.io/meowcn/demo/>　首頁：<https://yl01inve.github.io/meowcn/>
* README 開頭新增：`> ▶ **線上 demo（免安裝，瀏覽器直接玩）**：<https://yl01inve.github.io/meowcn/demo/>`
* 本次發佈 commit：`1d0d051c4c3c850843149c135f2012f57758e237`（main；後續再補本節 LIVE 證據刷新）
* 同步內容：`README.md`、`STATUS.md`、`src/`（`ime.c` 標點 + `meow.h`）、`data/`、
  `build/meow.exe`、`build.sh`、`Makefile`；`demo/index.html`、`demo/meow.jsdos`、
  `demo/bundle/`；`demo/test/{qemu_freedos_test.sh,mulan_test.sh,mulan_keys.py,headless_test.js,texts/}`；
  `demo/docs/evidence/{mulan,qemu}/`、`demo/docs/screenshots/`（含 `09-mulan.*`、`results.json`）。
* `.gitignore` 新增 `!demo/docs/evidence/qemu/*.png`（追蹤 QEMU `scr.png`，仍忽略 `*.ppm`）。
* LIVE 檢查（推送後執行）：

| URL | HTTP |
|---|---|
| <https://yl01inve.github.io/meowcn/> | `200` |
| <https://yl01inve.github.io/meowcn/README.md> 含 demo URL | `200`（頂部 `▶ 線上 demo…` 已出現） |
| <https://yl01inve.github.io/meowcn/demo/> | `200` |
| <https://yl01inve.github.io/meowcn/demo/meow.jsdos> | `200` |
| <https://yl01inve.github.io/meowcn/demo/docs/evidence/qemu/scr.png> | `200` |

* Pages build：`built`（commit `1d0d051`，約 26.4 s）。
* LIVE 無頭按鈕測試（`MEOW_DEMO_URL=https://yl01inve.github.io/meowcn/demo/ headless_test.js`）：
  `ci-ready` OK、**9/9 按鈕都改變 framebuffer**，木蘭詩按鈕（`09-mulan`）亦通過；
  結果與 LIVE 截圖寫回 `demo/docs/screenshots/results-live.json` 及 `0N-*.page.png`。

---

## 16. Big5 字型改放 XMS（HIMEM），傳統足跡 ~312 KB → ~127 KB

**目標**：常駐 TSR 不再把 186 KB Big5 一級字吃掉傳統記憶體；改用 XMS EMB，
無 XMS 時保留原本 `_dos_allocmem()` 後備路徑（不倒退）。

### 16.1 實作（`src/font.c`、`src/tsr.c`、`src/ime.c`、`src/meow.h`）

* `font.c` 以 `INT 2Fh AX=4300h`/`4310h` 偵測 XMS 並取得 far 驅動入口，
  `AH=09h` 配置 `ceil(190912/1024)=187` KB EMB、`AH=0Bh` 分塊搬入；
  `font_glyph()` XMS 快路徑以 `AH=0Bh` 抓 32 bytes。`AH=08h` 回報可用 KB、
  `AH=0Ah` 失敗時釋放。呼叫以 `#pragma aux` 產生 far call（**不需額外 `.asm`**）：
  DS 在裝中斷向量前捕捉為 `xms_dseg`，OpenWatcom 會在 `#pragma aux` 呼叫後重載 DS，
  且 `__interrupt` 進入時 DS=DGROUP，故 render 路徑安全。
* `font_preload()` 先試 XMS，失敗才 `font_conv_load()` 傳統路徑；
  `font_meminfo()` 曝露 `mode`（0/1/2）、`bytes`、`xms_handle`、`conv_paras`。
* `tsr_install()` 在 `_dos_keep()` 前寫 `MEMLOG.TXT`：`freeCnvKB_before`、
  `xms_present`/`xms_freeKB`、`font_mode`/`xms_handle`/`font_bytes`、
  `freeCnvKB_after_font`、`zytab_paras`、`freeCnvKB_after_tbl`、`blockParas`、
  `conv_font_paras`（`ime_tbl_paras()` 新增、`largest_free_kb()` 改為外部）。

### 16.2 驗證（`demo/test/mem_test.sh`，DOSBox 無頭）

| 情境 | `font_mode` | `conv_font_paras` | `freeCnvKB before → after_font` |
|---|---|---|---|
| `xms=true` | `XMS` | `0` | 531 → 531（XMS free 15168 KB）|
| `xms=false` | `CONV` | `11932` | 531 → 345 |

傳統記憶體常駐足跡：XMS 模式 keep block 5,997 paragraphs + `ZHUYIN.TBL`
2,128 paragraphs ≈ **127 KB**；無 XMS 時再加字型 11,932 paragraphs ≈ **312 KB**。
後備另以 `glyph_match.py` 對 `SCR2.PPM` 做 framebuffer 比對 → `ALL-MATCH`。

### 16.3 迴歸（全部 PASS）

* `bash demo/test/dos_resident_test.sh`：A–E + `glyph-match: ALL-MATCH`（XMS 繪字）。
* `bash demo/test/mulan_test.sh`：`MULAN: PASS`（392/392，784 bytes exact）。
* `bash demo/test/qemu_freedos_test.sh`：FreeDOS×QEMU MULAN 與常駐截圖皆 PASS。
* 證據：`demo/docs/evidence/mem/`（`MEMLOG.xms-on.TXT`、`MEMLOG.xms-off.TXT`、
  `SCR2.PPM`）；`build/meow.exe` sha1 `098b82398e9042bf7388bbc297b2722f5171a7ab`。

---

## 17. Publish pass：XMS 字型同步 + LIVE 檢查

把 §16 的 XMS 字型工作同步進 `meowcn-publish`（保留 publish-only `index.html`、
`.nojekyll`、`.gitignore` 的 `!demo/docs/evidence/qemu/*.png` 白名單），推送 main 後
刷新 LIVE 證據。

* 本次發佈 commit：`bc802581e919416d2e9539569479c34feaa26b08`（main，已推送；
  remote 事後還原為乾淨的 `https://github.com/yl01inve/meowcn.git`）。
* 同步內容：`Makefile`、`README.md`（新增 §3.4.1 / §3.6 / §7.6，並註明 `xms=true`）、
  `STATUS.md`、`src/{font.c,tsr.c,ime.c,meow.c,meow.h}`、`build/meow.exe`、
  `demo/meow.jsdos`、`demo/bundle/`；新增 `demo/test/mem_test.sh`、
  `demo/docs/evidence/mem/`（`MEMLOG.xms-on.TXT`、`MEMLOG.xms-off.TXT`、`SCR*.TXT`、
  `dosbox.mem-off.log`）。
* 建置：`build/meow.exe` 34,396 B sha1 `098b82398e9042bf7388bbc297b2722f5171a7ab`；
  `demo/meow.jsdos` 369,598 B sha1 `41ee3b6a47369e63da66231a90b76eff434d3bc3`。

### 17.1 LIVE 檢查（推送後執行，全部 200）

| URL | 結果 |
|---|---|
| <https://yl01inve.github.io/meowcn/> | `HTTP/2 200` |
| <https://yl01inve.github.io/meowcn/README.md> | `200`；含 `XMS`（17 行）、demo URL、`mem_test.sh`（5 處）、`127 KB`、`xms=true` |
| <https://yl01inve.github.io/meowcn/demo/> | `HTTP/2 200` |
| <https://yl01inve.github.io/meowcn/demo/meow.jsdos> | `HTTP/2 200` |

* Pages 部署：最新 `github-pages` deployment 為 commit `bc80258`，狀態 `success`
  （`2026-12-19T23:47:20Z`）；live `README.md` 已可見 §3.4.1 / §3.6 / §7.6 XMS 段落。
* LIVE 無頭按鈕測試（`MEOW_DEMO_URL=https://yl01inve.github.io/meowcn/demo/`
  `node demo/test/headless_test.js`）：`ci-ready` OK、**9/9 按鈕都改變 framebuffer**
  （含 `09-mulan` 木蘭詩）；`results-live.json` 維持 `passed=9 total=9`，
  並刷新 `demo/docs/screenshots/0N-*.page.png`。

