# 小貓中文系統 (Meow CN)

一個 16-bit DOS 的 **ET3（倚天）風格中文環境**，內建 **大千鍵盤注音輸入法**，
以 OpenWatcom v2 編譯，並附帶一個可用瀏覽器直接玩的 **js-dos 8.3.3** demo。

* 顯示：VGA `640x480x16`（mode 12h），自繪 8x16 半形 / 16x16 全形字型
* 輸入法：大千注音（37 個注音符號 + 5 個聲調），含同音候選字選單
* 系統列：中/英、全/半形、候選字、Ctrl+Space / Alt+X 提示
* 字型：外部 `MEOW.FNT`（Big5）、`ASCII.FNT`、`SYM.FNT`（注音），
  中文以 LRU 快取讀取，常駐記憶體極小
* 測試模式：`MEOW.EXE -t` 會自動打字、輸出畫面文字格（`DEMO.TXT`）與
  640x480 PPM 快照（`DEMO.PPM`）

---

## 1. 目錄結構

```
meowcn/
├── build.sh                 # 下載/使用 OpenWatcom、產生資料、編譯、打包 demo
├── Makefile                 # 已安裝 OpenWatcom 時可用的增量編譯
├── src/                     # video.c font.c screen.c ime.c meow.c + 標頭
├── data/                    # MEOW.FNT ASCII.FNT SYM.FNT ZHUYIN.TBL
├── tools/gen_data.py        # 由 unifont + pypinyin 產生字型與注音表
├── build/meow.exe           # 產物：16-bit DOS 執行檔
└── demo/
    ├── index.html           # js-dos 8.3.3 頁面 + 人類驗證按鈕列
    ├── meow.jsdos           # 打包好的 js-dos bundle（zip）
    ├── bundle/              # bundle 來源（.jsdos/ 設定 + mnt/ 檔案）
    ├── test/
    │   ├── dos_selftest.sh  # 無頭 DOSBox 決定性自我測試 + 位元組斷言
    │   ├── headless_test.js # puppeteer 按鈕/Framebuffer 驗證
    │   └── make_demo_gif.py # 由 7 張步驟截圖產生動畫 GIF
    └── docs/
        ├── evidence/        # DEMO.TXT、MEOWLOG.TXT、dosbox.log、assert.txt
        └── screenshots/     # 每個按鈕狀態的 PNG 截圖 + results.json + meow-demo.gif
```

---

## 2. 編譯 / 建置

```bash
cd meowcn
./build.sh
```

`build.sh` 會：

1. 若 `tools/watcom` 不存在，下載 OpenWatcom v2 到 `tools/watcom`。
2. 若系統有 `pypinyin`，用 `tools/gen_data.py` 重新產生 `data/`（否則沿用已附資料）。
3. 以 `wcc -ml -os` 編譯五個模組並 `wlink` 成 `build/meow.exe`。
4. 將 `build/meow.exe` 與四個資料檔放進 `demo/bundle/mnt/`，
   連同 `demo/bundle/.jsdos/` 設定打包成 `demo/meow.jsdos`。

產物：

| 檔案 | 大小 | SHA1 |
|---|---|---|
| `build/meow.exe` | 25,226 B | `bab514289611a2ffe48aa1ab213550852b7e9fec` |
| `demo/meow.jsdos` | 301,168 B | `153c510b5b5dbf1ab271d22af0974f43f5ae299f` |

> SHA1 為本文件對應的一次建置結果；`.jsdos` 內含 zip 時間戳，重建後數值可能不同。

---

## 3. 在 DOSBox 直接執行

```bash
mkdir -p /tmp/meow && cd /tmp/meow
cp /path/to/meowcn/build/meow.exe /path/to/meowcn/data/*.FNT . 
cp /path/to/meowcn/data/ZHUYIN.TBL .
dosbox -c "mount c /tmp/meow" -c "c:" -c "MEOW.EXE -g"
```

* `MEOW.EXE -g` 直接進入圖形中文畫面。
* `MEOW.EXE -t` 執行自動自我測試。
* 操作：`Ctrl+Space` 中/英、`Shift+Space` 全/半形、`Alt+X` 離開。

---

## 4. 瀏覽器 js-dos Demo（人類驗證按鈕列）

```bash
cd meowcn/demo
python3 -m http.server 8000
# 開啟 http://localhost:8000/index.html
```

`index.html` 以 CDN 載入 **js-dos 8.3.3**（`js-dos.js` / `js-dos.css`），
載入 `meow.jsdos`，並在下方提供按鈕列：

| 按鈕 | 送出的按鍵 | 效果 |
|---|---|---|
| **中/英 切換** | `Ctrl+Space` | 狀態列「英數 ↔ 中文」 |
| **打字示範：小貓中文** | `Shift+M e o w` → `Ctrl+Space` → `v u l 3 ␣ a l ␣ 5 j / ␣ j p 6 ␣` → `Ctrl+Space` → `␣ O K ⏎` | 畫面出現「Meow小貓中文 OK」 |
| **全/半形** | `Shift+Space` | 狀態列「半形 ↔ 全形」 |
| **Enter** | `Enter` | 換行、游標下移 |
| **Backspace** | `Backspace` | 刪除游標前字元/後退 |
| **Esc 清除** | `Esc` | 清空輸入區（保留橫幅） |

> 建議先按「打字示範」再按其他按鈕，效果最明顯。
> 按鈕依序執行、彼此互斥（執行中全部停用），因此不會有按鍵競態。

### 4.1 按鍵注入機制（實際有效的做法）

js-dos 公開的 `Dos()` 回傳物件本身不直接提供送鍵函式，但
`DosOptions.onEvent(event, ci)` 會在 `"ci-ready"` 時回傳內部
`CommandInterface`。我們在頁面中保存它：

```js
Dos(el, {
  url: "meow.jsdos",
  pathPrefix: "https://cdn.jsdelivr.net/npm/js-dos@8.3.3/dist/emulators/",
  workerThread: false,
  backend: "dosbox",
  onEvent: (event, ci) => { if (event === "ci-ready") window.meowCi = ci; },
});
```

直接呼叫 **`ci.sendKeyEvent(keyCode, down)`** 時，`keyCode` 必須是 js-dos 的
**DOS/emulator key code**（即 js-dos `keys.ts` 內 `domToKeyCode()` 的輸出），
而不是瀏覽器 `KeyboardEvent.keyCode`：

| 按鍵 | js-dos keycode | （瀏覽器 keyCode） |
|---|---|---|
| Ctrl | `341` | 17 |
| Shift | `340` | 16 |
| Space | `32` | 32 |
| Enter | `257` | 13 |
| Esc | `256` | 27 |
| Backspace | `259` | 8 |
| `A`…`Z` | `65`…`90` | 65…90 |
| `/` `3` `5` `6` | `47` `51` `53` `54` | 同 |

組合鍵用「修飾鍵按住 → 按鍵 down/up → 修飾鍵放開」：

```js
async function chord(ci, mod, code) {
  ci.sendKeyEvent(mod, true);   await sleep(50);
  ci.sendKeyEvent(code, true);  await sleep(50);
  ci.sendKeyEvent(code, false); await sleep(50);
  ci.sendKeyEvent(mod, false);  await sleep(300);
}
```

單鍵用 `sendKeyEvent(code, true)` → 小延遲 → `sendKeyEvent(code, false)`。
**重點：**按下與放開之間、以及連續字元之間都要留時間，因為 DOS 端每次按鍵
都會重繪畫面；用 `simulateKeyPress(...)` 一次丟多鍵或用瀏覽器 keycode
（`17/32/13`）都不會正確作用。

### 4.2 讓 DOS 端反應變快

js-dos 內的 DOSBox 執行本程式原本相當慢（每次按鍵重繪整個 640x480 畫面）。
本專案做了兩件事：

1. `demo/bundle/.jsdos/dosbox.conf` 使用 `core=dynamic`、`cycles=max`。
2. `src/screen.c` 加入 **dirty-row 追蹤**：只有內容有變動的列才重繪，
   游標移動時只重繪新舊兩列。打字從「數秒才出現一個字」變成即時。

---

## 4.3 驗證步驟說明（動畫，每格 3 秒）

![小貓中文系統 驗證步驟](demo/docs/screenshots/meow-demo.gif)

上圖由 `demo/docs/screenshots/00-boot.page.png` … `06-esc-clear.page.png`
七張全頁截圖組成，**每一格顯示 3 秒（3000 ms）、`loop=0` 無限循環**。
截圖由 LIVE demo（<https://yl01inve.github.io/meowcn/demo/>）以無頭按鈕測試
重新擷取。

| 步驟 | 觀察重點 |
|---|---|
| **00 boot** | 開機橫幅「小貓中文系統 v1.0 - ET3 相容中文環境」與提示符 |
| **01 打字示範：小貓中文** | 依序打字後，畫面出現「Meow小貓中文 OK」 |
| **02 Backspace** | 刪除游標前一個字元、游標後退 |
| **03 Enter** | 換行、游標移到下一列 |
| **04 中/英切換** | 狀態列由「英數」變為「中文」（Ctrl+Space） |
| **05 全/半形** | 狀態列由「半形」變為「全形」（Shift+Space） |
| **06 Esc 清除** | 清空輸入區（保留橫幅） |

> 每格延遲固定 3000 ms。GIF 由 `python3 demo/test/make_demo_gif.py` 產生
> （Pillow，寬 820 px，每個 frame 皆帶步驟說明橫幅）。

---

## 5. 無頭驗證

### 5.1 DOS 決定性自我測試

```bash
bash demo/test/dos_selftest.sh
```

以 `xvfb-run dosbox` 無頭執行 `MEOW.EXE -t`，並斷言 `DEMO.TXT` 內含
Big5 `A470 BFDF A4A4 A4E5`（小貓中文）與 ASCII `Meow` / `OK`。
證據：`demo/docs/evidence/`。

### 5.2 按鈕 / Framebuffer 驗證（puppeteer）

```bash
NODE_PATH=/mnt/disk3/work/21434/temp/w/qemu-work/boottest/node_modules \
  node demo/test/headless_test.js
```

會在本機啟一份靜態伺服器、開無頭 Chrome、等待 `ci-ready` 與 DOS 開機完成，
逐一按下每個按鈕，並用 `ci.screenshot()` 的 FNV-1a hash 斷言畫面改變。
截圖輸出到 `demo/docs/screenshots/`。

---

## 6. 授權

GPL-3.0-or-later。字型由 GNU Unifont 產生；注音對照表由 pypinyin 輔助產生。
