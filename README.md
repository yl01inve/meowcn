# 小貓中文系統 (Meow CN)

> ▶ **線上 demo（免安裝，瀏覽器直接玩）**：<https://yl01inve.github.io/meowcn/demo/>
> 首頁：<https://yl01inve.github.io/meowcn/>

一個 16-bit DOS 的 **ET3（倚天）風格常駐中文系統（TSR）**，內建 **大千鍵盤注音輸入法**，
以 OpenWatcom v2 編譯，並附帶一個可用瀏覽器直接玩的 **js-dos 8.3.3** demo。

主程式 `MEOW.EXE` 會**常駐安裝**（`src/tsr.c`）後把控制權交回 DOS；使用者留在
**真正的 `COMMAND.COM`** 於真正的 `C:\>` 提示字元下操作，中文顯示與注音輸入則由
攔截 DOS/BIOS 中斷（INT 21h / 10h / 16h / 08h / 2Fh）提供。**它不是自製的 shell**，
也不接管 DOS；捲動、命令列編輯、路徑/萬用字元解析都仍由 `COMMAND.COM` 負責。

* 顯示：VGA `640x480x16`（mode 12h），自繪 8x16 半形 / 16x16 全形字型
* 輸入法：大千注音（37 個注音符號 + 5 個聲調），**完整同音候選字表**
  （1,306 讀音 / **13,097 可選 Big5 字**，單一讀音最多 132 候選）；
  數字鍵 1–9 選字、`=` 下一頁 / `-` 上一頁，候選列顯示 `[頁/總頁]`
* 全形標點：中文模式下按 **`` ` ``（標點前導鍵）** 再按 `, . ; : ? ! / [ ] ( ) < > { } ^ _`
  之一，送出 Big5 全形標點 `，。、；：？！「」（）《》〈〉…—`（詳見 §5.2）
* 系統列：中/英、全/半形、候選字、`Ctrl+Space` / `Alt+X` 提示
* 字型：外部 `MEOW.FNT`（Big5）、`ASCII.FNT`、`SYM.FNT`（注音）；
  常駐安裝時把 Big5 一級字 preload 進記憶體──**優先放入 XMS（HIMEM）EMB**，
  無 XMS 時才退回傳統記憶體，常駐後免磁碟 I/O
* 測試模式：`MEOW.EXE -t` 自動打字並輸出畫面文字格（`DEMO.TXT`）與 PPM 快照；
  `MEOW.EXE /F KEYS.BIN OUT.BIN` 把按鍵腳本經由真正的 `ime_key()` 產生 Big5 位元組

---

## 1. 目錄結構

```
meowcn/
├── build.sh                 # 下載/使用 OpenWatcom、產生資料、編譯、打包 demo
├── Makefile                 # 已安裝 OpenWatcom 時可用的增量編譯（同樣加 -zu）
├── src/
│   ├── meow.c               # 主程式：預設常駐安裝；/A /D /T /F 模式
│   ├── tsr.c                # 常駐核心：攔截 INT 21/10/16/08/2F
│   ├── video.c              # mode 12h (640x480x16)
│   ├── screen.c             # 虛擬文字主控台 + Big5 lead 狀態 + dirty-row 重繪
│   ├── font.c               # 外部字型 + XMS/傳統 常駐 preload
│   ├── ime.c                # 大千注音 + 候選分頁
│   └── meow.h dachen.h labels.h meowdata.h
├── data/
│   ├── MEOW.FNT ASCII.FNT SYM.FNT
│   ├── ZHUYIN.TBL           # 注音對照表（讀音 + 完整候選）
│   └── COMMAND.COM          # FreeDOS FreeCOM，真實 DOS shell（供常駐 demo 使用）
├── tools/gen_data.py        # 由 unifont + pypinyin 產生字型與注音表
├── build/meow.exe           # 產物：16-bit DOS 執行檔
└── demo/
    ├── index.html           # js-dos 8.3.3 頁面 + 真實提示列的人類驗證按鈕列
    ├── meow.jsdos           # 打包好的 js-dos bundle（zip）
    ├── bundle/              # bundle 來源（.jsdos/ 設定 + mnt/ 檔案）
    ├── test/
    │   ├── dos_resident_test.sh # 常駐 A–E 驗證（真實 COMMAND.COM）
    │   ├── glyph_match.py   # 由 PPM 反推字型並逐點比對已承諾的 Big5 字
    │   ├── dos_selftest.sh  # 非常駐 -t 決定性自我測試 + 位元組斷言
    │   ├── luoshenfu_test.sh# 整篇洛神賦 902 字打字回圈測試 (PASS/FAIL)
    │   ├── luoshenfu_keys.py# 產生洛神賦的大千按鍵腳本 (含翻頁)
    │   ├── mulan_test.sh    # 整篇木蘭詩 392 字（含全形標點）打字回圈測試
    │   ├── mulan_keys.py    # 產生木蘭詩的大千 + 標點前導按鍵腳本
    │   ├── qemu_freedos_test.sh # REAL FreeDOS × QEMU (TCG) 木蘭詩 + 常駐截圖驗證
    │   ├── headless_test.js # puppeteer 按鈕/Framebuffer 驗證（本機或 LIVE）
    │   ├── make_demo_gif.py # 由 9 張步驟截圖產生動畫 GIF
    │   └── texts/           # mulan.txt / mulan_big5.txt / luoshenfu*.txt
    └── docs/
        ├── evidence/        # SCR*.TXT、MEOWLOG.TSR.TXT、assert.txt、OUT.BIN …
        └── screenshots/     # 每個按鈕狀態的 PNG 截圖 + results.json + meow-demo.gif
```

---

## 2. 編譯 / 建置

```bash
cd meowcn
./build.sh           # 或 bash build.sh
```

`build.sh` 會：

1. 若 `tools/watcom` 不存在，下載 OpenWatcom v2 到 `tools/watcom`。
2. 若系統有 `pypinyin`，用 `tools/gen_data.py` 重新產生 `data/`（否則沿用已附資料）。
3. 以 `wcc -ml -os -zq -zu` 編譯六個模組，並 `wlink` 成 `build/meow.exe`。
4. 將 `build/meow.exe`、四個資料檔、`COMMAND.COM` 與 `BIG5.TXT` 放進
   `demo/bundle/mnt/`，連同 `demo/bundle/.jsdos/` 設定打包成 `demo/meow.jsdos`。

產物（本文件對應的一次建置）：

| 檔案 | 大小 | SHA1 |
|---|---|---|
| `build/meow.exe` | 32,508 B | `00061cbe07cea0aafab8844b846a7a557552a72f` |
| `demo/meow.jsdos` | 368,408 B | `8de8e2ddc81c4b987bfa3574499efe9fd8e981dd` |
| `data/ZHUYIN.TBL` | 34,038 B | `47f32714fc7bb395a1b4a95d47b2e552d2f462ac` |
| `data/MEOW.FNT` | 447,136 B | `5187dcf47f3e3dc28177fde56ea181149f044410` |
| `data/ASCII.FNT` | 4,096 B | `527fde1bda5b66e04e8522a7a927b39d7174331f` |
| `data/SYM.FNT` | 1,344 B | `8bc531d39deb2a8e6fc7225792f0d27e6c9e4cd3` |

> `meow.exe` 為決定性輸出；`.jsdos` 內含 zip 時間戳，重建後數值可能不同。
> 常駐核心 `tsr.c` **必須**以 `-zu` 編譯（見 §3.4）。

---

## 3. 常駐中文系統 (ET3 風格)

### 3.1 怎麼跑

```bash
mkdir -p /tmp/meow && cd /tmp/meow
cp /path/to/meowcn/build/meow.exe /path/to/meowcn/data/*.FNT .
cp /path/to/meowcn/data/ZHUYIN.TBL /path/to/meowcn/data/COMMAND.COM .
dosbox -c "mount c /tmp/meow" -c "c:" \
       -c "set COMSPEC=C:\COMMAND.COM" \
       -c "MEOW.EXE" -c "COMMAND.COM"
```

`MEOW.EXE`（可加 `/A` 要求自動示範）會：

1. 開啟 `MEOW.FNT` / `ASCII.FNT` / `SYM.FNT` 與 `ZHUYIN.TBL`，把 Big5 一級字
   preload 進常駐記憶體：若偵測到 XMS（HIMEM）就以 `INT 2Fh AX=4310h` 取得
   驅動入口、`AH=09h` 配置 187 KB EMB，再用 `AH=0Bh` 把字型搬進延伸記憶體；
   若沒有 XMS 則退回原本的 `_dos_allocmem()` 傳統記憶體路徑；
2. 進入 mode 12h 並裝上中斷向量（最後才裝 INT 21h），印出
   `Meow CN resident (ET3-style TSR).`；
3. 呼叫 `_dos_keep(0, my_block_paras())`，把程式留在記憶體、把控制權交回 DOS。

離開 `MEOW.EXE` 後，`autoexec` 再啟動 `COMMAND.COM`（FreeDOS FreeCOM）。此後你就在
**真實的 `C:\>`**，畫面由常駐程式接管的中文主控台繪製。

### 3.2 你可以做什麼

| 操作 | 結果 |
|---|---|
| `dir` | FreeCOM 目錄列表，以中文介面繪出 |
| `echo HELLO` | ASCII 回顯 |
| `type BIG5.TXT` | 以全形中文顯示檔案內容（例：小貓中文系統） |
| 在提示列打中文 | `Ctrl+Space` 進中文，大千注音 + 數字選字，Enter 後由 FreeCOM 執行/回顯 |
| `Ctrl+Space` | 中/英切換 |
| `Shift+Space` | 全/半形切換 |
| 方向鍵 / Backspace / Enter | 交給 FreeCOM 行編輯器（本系統只旁觀其輸出） |

系統列（第 26 列）顯示「小貓中文 英數/中文 半形/全形 Ctrl+Space=中英」，
候選列（第 25 列）在中文模式顯示 `選字: 1:… 9:… [頁/總頁]`。

### 3.3 攔截的中斷向量與理由

| 向量 | 攔截 | 為什麼 |
|---|---|---|
| `INT 21h` | AH=02/06/09/40（stdout/stderr） | **DOSBox 的 CON 輸出不經 INT 10h 的 IVT**，只攔 INT 10h 會看不到 `COMMAND.COM` 的輸出，故必須攔 DOS 字元輸出 |
| `INT 10h` | AH=00/02/03/09/0A/0E/0F/13 | 游標同步與 BIOS 文字 API，維持 mode 12h 虛擬主控台 |
| `INT 16h` | AH=00/10 | 大千注音輸入法：輪詢 BDA 鍵盤環，在應用程式情境寫 VRAM（安全） |
| `INT 08h` | 計時 | 游標閃爍與自動示範節奏；**不在 IRQ 內寫 VRAM** |
| `INT 2Fh` | AH=0xB0 | 常駐服務多工：AL=0 詢問是否已常駐、AL=1 螢幕 dump |

IME 如何餵進 DOS 輸入流：`INT 16h` 從 BDA 環取鍵 → `tsr_ime_key()` 交給 `ime_key()`；
已確定字（Big5/ASCII）推入常駐 `outq`，`INT 16 AH=00/10` 逐位元組回傳（Big5 為 lead+trail），
FreeCOM 的行編輯器便收到**真實 Big5 位元組**，同時 `tsr_log_byte()` 寫入證據用
`MEOWLOG.TSR.TXT`（原始 Big5 bytes）。`Ctrl+Space` / `Shift+Space` 在 `tsr_ime_key()` 內
消耗、切換 `im.mode` / `im.full`。

### 3.4 編譯需求：`-zu`（SS ≠ DS）

OpenWatcom 大記憶體模型預設假設 `SS == DS`，會用 `ss:` 存取 DGROUP。中斷處理常式
執行在**被中斷行程的堆疊**上，若以 `ss:` 定址常駐全域，就會讀寫錯記憶體而遺失常駐狀態。
因此 `build.sh` / `Makefile` 對每個模組都加 **`-zu`**。常駐以 `_dos_keep()` 結束；
`MEOW.EXE -t` 實測程式區塊為 **5,889 paragraphs**（`evidence/MEOWLOG.TXT` 的 `blockParas`）。

### 3.4.1 字型放哪裡：XMS 優先、傳統記憶體後備

Big5 一級字（190,912 bytes）是常駐程式中最大的一塊。安裝時 `font_preload()`：

* **有 XMS（HIMEM/XMS 驅動）**：以 `INT 2Fh AX=4300h`/`4310h` 偵測並取得 far 入口，
  `AH=09h` 配置 `ceil(190912/1024)=187` KB EMB（handle 存起），再用 `AH=0Bh`
  （16-byte move 結構，conventional 來源用 handle 0 + 32-bit 實體位址）分塊搬入。
  繪字時 `font_glyph()` 用 `AH=0Bh` 抓 32 bytes 回小緩衝區再 `memcpy`。
  常駐**傳統記憶體**因此只剩 keep block + `ZHUYIN.TBL`（約 **127 KB**）。
* **無 XMS**：完全沿用原本的 `_dos_allocmem()`（11,932 paragraphs，約 186 KB）
  傳統記憶體路徑，不做任何改變（不會退步）。

安裝時會寫 `MEMLOG.TXT` 記錄 `freeCnvKB_before` / `xms_present` / `font_mode`
（`XMS`/`CONV`）/ `conv_font_paras` 等，供 `demo/test/mem_test.sh` 斷言。
XMS 偵測在裝中斷向量前完成（此時 `DS==DGROUP`），並以 `#pragma aux` 呼叫 XMS
驅動（far call + 暫存器介面），不需額外 `.asm` 模組。

### 3.5 A–E 驗證（`demo/test/dos_resident_test.sh`）

以 headless DOSBox 掛載真實 `COMMAND.COM`，先 `MEOW.EXE /A`（自動示範），
再交給 FreeCOM，最後斷言畫面格與常駐日誌：

| | 內容 | 證據 |
|---|---|---|
| A | 真實 `C:\>` 提示 | `evidence/SCR1.TXT`、`evidence/SCR2.TXT` |
| B | `echo HELLO` 與 `dir` 輸出 | `evidence/SCR1.TXT` |
| C | `type BIG5.TXT` → 小貓中文系統 | `evidence/SCR1.TXT` |
| D | 承諾 Big5 `a470bfdfa4a4a4e5` + 8 格 100% framebuffer glyph-match | `evidence/MEOWLOG.TSR.TXT`、`evidence/SCR2.TXT`、`evidence/SCR2.PPM`、`test/glyph_match.py` |
| E | 狀態列 英數/半形 → 中文 → 全形 | `evidence/SCR1/2/3.TXT` 第 26 列 |

執行結果：`RESIDENT A-E: PASS`、`glyph-match: ALL-MATCH`（8/8 格 256/256 = 100%）。

```bash
bash demo/test/dos_resident_test.sh
```

執行結果：`RESIDENT A-E: PASS`、`glyph-match: ALL-MATCH`（8/8 格 256/256 = 100%）。

### 3.6 記憶體足跡驗證（`demo/test/mem_test.sh`）

```bash
bash demo/test/mem_test.sh
```

以 headless DOSBox 各跑一次，直接讀常駐安裝時寫下的 `MEMLOG.TXT`：

| 情境 | 斷言 | 實測（DOSBox） |
|---|---|---|
| `xms=true`（無 demo 安裝） | `font_mode=XMS`、`conv_font_paras=0`、`freeCnvKB_after_font` 幾乎不變 | before=531 → after_font=531（XMS free 15168 KB）|
| `xms=false`（後備） | `font_mode=CONV`、`conv_font_paras=11932`、Big5 仍可繪 | before=531 → after_font=345，`glyph-match: ALL-MATCH` |

傳統記憶體常駐足跡：XMS 模式約 **127 KB**（keep block 5,997 paragraphs + `ZHUYIN.TBL`
2,128 paragraphs），無 XMS 時約 **312 KB**（再加字型 11,932 paragraphs）。
證據：`demo/docs/evidence/mem/MEMLOG.xms-on.TXT`、`MEMLOG.xms-off.TXT`、
`SCR2.PPM`（後備 framebuffer glyph-match）。

線上 js-dos demo 的 `demo/bundle/.jsdos/dosbox.conf` 設有 `[dos] xms=true`（`ems=true`），
因此 <https://yl01inve.github.io/meowcn/demo/> 走的就是上表的 **XMS 路徑**；
`xms=false` 僅用於 `mem_test.sh` 的後備回歸。

---

## 4. 其他執行模式（非常駐）

常駐是預設模式；以下為測試/工具用途：

```bash
dosbox -c "mount c /tmp/meow" -c "c:" -c "MEOW.EXE -t"
```

* `MEOW.EXE -t`：進入圖形模式跑自動自我測試（打字、候選翻頁 `[2/15]`），
  輸出 `DEMO.TXT`（Big5 畫面格）與 `DEMO.PPM`。
* `MEOW.EXE /F KEYS.BIN OUT.BIN`：檔案驅動，把按鍵腳本經由**真正的 `ime_key()`**
  轉成 Big5 位元組（整篇洛神賦決定性測試用；不開視訊）。
* `MEOW.EXE /D`：要求已常駐的實體 dump 畫面後離開（透過 INT 2Fh AH=B0 AL=1）。
* 非駐留操作：`Ctrl+Space` 中/英、`Shift+Space` 全/半形、`Alt+X` 離開；
  中文輸入數字鍵 1–9 選字、`=` 下一頁、`-` 上一頁、空白鍵選第一個。

---

## 5. 字集、候選分頁與全篇打字（洛神賦 / 木蘭詩）

### 5.1 可選字集：13,097 個 Big5 字

`tools/gen_data.py` 對 `MEOW.FNT` 的 13,710 個 CJK 字符逐一求讀音，保留**全部**同音候選
（先前版本截斷為 9 個候選，導致常見字埋在候選之外）。結果：

* 1,306 個讀音；**13,097 個可選 Big5 字**；單一讀音最多 **132** 個同音候選。
* 3 個 Big5 CJK 字（兙、兡、嗧）pypinyin 無法解析，故不可選。
* `data/ZHUYIN.TBL` 表頭為 `"ZYTB"` + 4-byte 讀音數（共 8 bytes）；`ime.c` 由
  `zytab + 8` 開始解析。表約 34 KB，以 `_dos_allocmem()` 配置在**獨立 far 段**，
  讓 DGROUP 維持約 31 KB。

### 5.2 候選分頁與全形標點

* 數字鍵 **1–9** 選目前頁候選；**`=` 下一頁**、**`-` 上一頁**。
* 候選列右側顯示頁碼 **`[頁/總頁]`**（例：`[2/15]`）。
* 空白鍵：聲調未定時 = 標準注音**一聲**（標記），已定聲調時選第一個。
  因此一聲字（ㄇㄠ、ㄓㄨㄥ…）為「注音鍵 + 空白(一聲) + 數字/空白(選字)」。
* **全形標點**：中文模式下先按 **`` ` ``（標點前導鍵，ASCII `0x60`）**，
  再按下列一鍵即送出對應 Big5 全形標點（`src/ime.c` 的 `punct_lookup()`
  與 `demo/test/mulan_keys.py` 的 `PUNCT` 為同一對應表）：

  | 鍵 | `,` | `.` | `;` | `:` | `?` | `!` | `/` | `[` | `]` | `(` | `)` | `<` | `>` | `{` | `}` | `^` | `_` |
  |---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
  | 字 | ，| 。| ；| ：| ？| ！| 、| 「| 」| （| ）| 《| 》| 〈| 〉| …| — |

  連按兩次 `` ` `` 可取消前導；前導期間按非標點鍵會取消前導並照常處理
  （Backspace/Enter/Esc/注音鍵/翻頁鍵行為不變）。

### 5.3 整篇洛神賦打字測試（決定性）

```bash
bash demo/test/luoshenfu_test.sh
```

1. `demo/test/luoshenfu_keys.py` 從 `luoshenfu_big5.txt`（902 字）求每個字的
   Bopomofo 讀音、對到大千按鍵，並在 `ZHUYIN.TBL` 的完整候選中找出目標字位置，
   產生含翻頁鍵的按鍵腳本（本例 3,817 鍵，最大 index 58 / 第 7 頁）。
2. 腳本交給 `MEOW.EXE /F KEYS.BIN OUT.BIN`，由**真正的 `ime_key()`** 逐鍵處理。
3. 斷言 `OUT.BIN` 與 `luoshenfu_big5.txt` 的 Big5 編碼完全相等（1,804 bytes）；
   另驗證第 2 頁候選字（`(22,)` tone4，132 同音字，選 #10 奕，按鍵 `U4=2`）。

預期：`LUOSHENFU: PASS (902/902 chars exact)`；
證據：`evidence/OUT.BIN`、`EXPECT.BIN`、`FSTATS.TXT`（`keys=3817 committed=902`）、`PAGEOUT.BIN`。

### 5.4 整篇木蘭詩打字測試（含全形標點，決定性）

```bash
bash demo/test/mulan_test.sh
```

1. `demo/test/mulan_keys.py` 對 `mulan_big5.txt`（**392 字，含 62 個全形標點**）
   逐字處理：CJK 字用大千注音 + 候選翻頁；標點用 **`` ` `` + 標點鍵**
   （與 `ime.c` 的 `punct_lookup()` 同一對應表）。
2. `MEOW.EXE /F KEYS.BIN OUT.BIN` 由**真正的 `ime_key()`** 逐鍵處理。
3. 斷言 `OUT.BIN` == `mulan_big5.txt` 的 Big5 編碼（**784 bytes**，標點包含在內）；
   並同時重跑去掉標點的 **330 CJK 字**舊路徑（`OUT330.BIN` == 660 bytes）。

預期：`MULAN: PASS (full 392/392 chars exact incl. punctuation; CJK-only 330/330)`
（本例 1,530 鍵、最大候選 index 33 / 第 4 頁）；
證據：`evidence/mulan/{OUT,EXPECT,OUT330,EXPECT330}.BIN`、
`evidence/mulan/{FSTATS,F330}.TXT`（`keys=1530 committed=392` / `keys=1406 committed=330`）、
`evidence/mulan/KEYS.BIN`、`evidence/mulan/dosbox.log`。

---

## 6. 瀏覽器 js-dos Demo（真實 `C:\>` 的人類驗證按鈕列）

**線上 demo（免安裝）：<https://yl01inve.github.io/meowcn/demo/>**

在本機跑也一樣（替代方式）：

```bash
cd meowcn/demo
python3 -m http.server 8000
# 開啟 http://localhost:8000/index.html
```

`index.html` 以 CDN 載入 **js-dos 8.3.3**，載入 `meow.jsdos`（`MEOW.EXE` + `COMMAND.COM`
常駐開機），並提供按鈕列；每顆按鈕都對**真實的 `C:\>` 提示列**注入按鍵：

| 按鈕 | 送出的按鍵 | 效果 |
|---|---|---|
| **中/英 切換** | `Ctrl+Space` | 狀態列「英數 ↔ 中文」 |
| **輸入：echo 小貓中文** | `echo ` + 注音符號 → 小貓中文 + `Enter` | 提示列顯示 `echo 小貓中文`，輸出「小貓中文」 |
| **type BIG5.TXT** | `type big5.txt` + `Enter` | 輸出「小貓中文系統」 |
| **洛神賦節錄** | `echo ` + 黃初三年余朝京師還濟洛川（含 `=` 翻頁）+ `Enter` | 輸出「黃初三年余朝京師還濟洛川」 |
| **木蘭詩節錄** | `echo ` + 唧唧復唧唧，木蘭當戶織。（含全形標點前導鍵 `` ` ``）+ `Enter` | 輸出「唧唧復唧唧，木蘭當戶織。」 |
| **全/半形** | `Shift+Space` | 狀態列「半形 ↔ 全形」 |
| **Enter** | `Enter` | FreeCOM 換行、游標下移 |
| **Backspace** | `Backspace` | 刪除游標前字元/後退 |
| **Esc** | `Esc`（先切至中文） | 清空輸入區 |

> 按鈕依序執行、彼此互斥（執行中全部停用），不會有按鍵競態。
> demo 的 `mnt/` 內附一個 Big5 檔 `BIG5.TXT`（小貓中文系統），供 `type` 按鈕顯示。

### 6.1 按鍵注入機制（實際有效的做法）

js-dos 公開的 `Dos()` 回傳物件本身不直接提供送鍵函式，但 `DosOptions.onEvent(event, ci)`
會在 `"ci-ready"` 時回傳內部 `CommandInterface`。我們在頁面中保存它：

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
| `/` `3` `5` `6` `.` | `47` `51` `53` `54` `46` | 同 |

組合鍵用「修飾鍵按住 → 按鍵 down/up → 修飾鍵放開」，各步之間 `await sleep(...)`；
單鍵也要 down/up 分開。**重點：**按下與放開之間、連續字元之間都要留時間，
因為 DOS 端每次按鍵都會重繪畫面；用瀏覽器 keycode（`17/32/13`）不會正確作用。

### 6.2 讓 DOS 端反應變快

1. `demo/bundle/.jsdos/dosbox.conf` 使用 `core=dynamic`、`cycles=max`，
   並設 `[dos] xms=true`，故線上 demo 以 XMS（HIMEM）承載 Big5 一級字。
2. `src/screen.c` 加入 **dirty-row 追蹤**：只有內容變動的列才重繪，游標移動只重繪新舊兩列。

### 6.3 驗證步驟說明（動畫，每格 3 秒）

![小貓中文系統 驗證步驟](demo/docs/screenshots/meow-demo.gif)

上圖由 `demo/docs/screenshots/00-boot.page.png` … `08-esc.page.png`
**9 張全頁截圖**組成，**每一格顯示 3 秒（3000 ms）、`loop=0` 無限循環**。
截圖由 js-dos demo（本機或 LIVE）以無頭按鈕測試重新擷取。

| 步驟 | 觀察重點 |
|---|---|
| **00 boot** | `Meow CN resident (ET3-style TSR).` 與真實 `C:\>` 提示 |
| **01 輸入：echo 小貓中文** | 提示列 `echo 小貓中文`，輸出 `小貓中文` |
| **02 type BIG5.TXT** | 輸出 `小貓中文系統` |
| **03 洛神賦節錄** | 輸出 `黃初三年余朝京師還濟洛川` |
| **04 中/英切換** | 狀態列由「英數」變為「中文」（Ctrl+Space） |
| **05 全/半形** | 狀態列由「半形」變為「全形」（Shift+Space） |
| **06 Enter** | 換行、游標移到下一列 |
| **07 Backspace** | 刪除游標前一個字元、游標後退 |
| **08 Esc** | 清空輸入區 |

> GIF 由 `python3 demo/test/make_demo_gif.py` 產生（Pillow，寬 820 px，
> 9 格、每格 3000 ms、`loop=0`，每格帶步驟說明橫幅）。

---

## 7. 無頭驗證

### 7.1 常駐 A–E

見 §3.5；`bash demo/test/dos_resident_test.sh`。

### 7.2 非常駐 DOS 決定性自我測試

```bash
bash demo/test/dos_selftest.sh
```

以 `xvfb-run dosbox` 無頭執行 `MEOW.EXE -t`，並斷言 `DEMO.TXT` 內含
Big5 `A470 BFDF A4A4 A4E5`（小貓中文）與 ASCII `Meow` / `OK`，
以及候選列第 25 列的翻頁指示 `[2/15]`（讀音 ㄧˋ 有 132 個同音字）。
證據：`evidence/assert.txt`、`evidence/DEMO.TXT`、`evidence/MEOWLOG.TXT`、`evidence/dosbox.log`。

### 7.3 按鈕 / Framebuffer 驗證（puppeteer）

```bash
NODE_PATH=/path/to/node_modules node demo/test/headless_test.js
```

會起本機靜態伺服器、開無頭 Chrome、等待 `ci-ready` 與 DOS 開機完成，
逐一按下 9 個按鈕，並用 `ci.screenshot()` 的 FNV-1a hash 斷言畫面改變。
設定 `MEOW_DEMO_URL=https://yl01inve.github.io/meowcn/demo/` 則改驅動 LIVE 頁面
（結果寫入 `demo/docs/screenshots/results-live.json`）。本任務本機重跑為 **9/9**
（新增木蘭詩按鈕；`results.json` 內含 `09-mulan`）。

### 7.4 整篇洛神賦 / 木蘭詩

見 §5.3、§5.4；`bash demo/test/luoshenfu_test.sh`、`bash demo/test/mulan_test.sh`。

### 7.5 REAL FreeDOS 於 QEMU（TCG）+ 常駐螢幕截圖

```bash
bash demo/test/qemu_freedos_test.sh     # exit 0
```

不用 DOSBox，而把 `/home/max/probesite/v86d/freedos.img` **複製**成
`/tmp/meow-qemu/fdboot.img`（母片永不修改），以 `qemu-system-i386 -accel tcg`
（本機無 `/dev/kvm`）開機，資料放第二張軟碟 `B:`。兩個測試：

* **Test A**：`MEOW.EXE /F KEYS.BIN OUT.BIN` 把整篇木蘭詩（392 字，含 62 個
  全形標點）經真正的 `ime_key()` 送出，`OUT.BIN` 必須與 `mulan_big5.txt` 的
  Big5 編碼 **784 bytes 完全相同** → `QEMU-FREEDOS MULAN: PASS`。
* **Test B**：`MEOW.EXE /A` 常駐安裝後執行真實 `COMMAND.COM`；自動示範按 F11
  快照 `SCR1.TXT`，並用 QEMU monitor `screendump` 抓真正的 VGA framebuffer。
  `SCR1.TXT` 必須含 Big5 `A4 70 BF DF A4 A4 A4 E5`（小貓中文）
  → `QEMU-FREEDOS RESIDENT: PASS`。

證據：`demo/docs/evidence/qemu/`（`OUT.BIN`、`EXPECT.BIN`、`PASS.txt`、
`SCR1.TXT`、`scr.ppm`／`scr.png`）。注意 FreeDOS 由 `A:` 開機、常駐提示列為
真實的 `B:\>`（本機無硬碟，故不是 `C:\>`）；TCG 較慢，QEMU 由 monitor socket `quit`。

### 7.6 字型記憶體足跡（XMS vs CONV）

見 §3.6；執行 `bash demo/test/mem_test.sh`（headless DOSBox，分別以 `xms=true`/
`xms=false` 安裝並讀回 `MEMLOG.TXT`）。以 `MEMLOG.TXT` 斷言 `font_mode=XMS`
（`xms=true`，`conv_font_paras=0`）與 `font_mode=CONV` + `conv_font_paras=11932`
（`xms=false` 後備），後備再以 `glyph_match.py` 對 `SCR2.PPM` 做 framebuffer
逐格比對。證據：`demo/docs/evidence/mem/`。

---

## 8. 授權

GPL-3.0-or-later。字型由 GNU Unifont 產生；注音對照表由 pypinyin 輔助產生；
`data/COMMAND.COM` 為 FreeDOS FreeCOM。
