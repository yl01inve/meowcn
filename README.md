# 小貓中文系統 (Meow CN) 2.0

16-bit DOS 的 ET3（倚天）風格常駐中文系統，可在 **DOSBox** 與 **FreeDOS** 執行。

> 線上 demo（瀏覽器直接執行）：<https://yl01inve.github.io/meowcn/demo/>

![小貓中文系統 demo](demo/docs/screenshots/meow-demo.gif)

## 快速開始

需要 386 以上、VGA、XMS 驅動程式。把 `build/MEOW.COM` 與 `data/MEOW.DAT` 放在同一目錄：

```
C:\> MEOW
```

**DOSBox**：預設值即可（`xms=true`、`umb=true`）。

**FreeDOS**：在 `FDCONFIG.SYS` 載入 XMS 與 UMB：

```
DEVICE=C:\FREEDOS\BIN\HIMEMX.EXE
DEVICE=C:\FREEDOS\BIN\JEMM386.EXE NOEMS
DOS=HIGH,UMB
```

| 選項 | 作用 |
|---|---|
| `/E` | 注音使用倚天 41 鍵配置（預設大千） |
| `/C` | 啟動即為中文輸入 |
| `/L` | 不使用 UMB |
| `/N` | 關閉整字刪除/移動 |
| `/P` | 關閉聯想詞 |
| `/U` | 解除常駐 |

## 記憶體

| 設定 | 佔用的傳統記憶體 |
|---|---|
| 有 UMB | **0 bytes**（常駐程式約 7KB，放在 UMB） |
| 無 UMB 或 `/L` | 6,720 bytes（含 PSP） |

字型與碼表（`MEOW.DAT`，約 883KB）放在 XMS。文字緩衝區放在螢幕外的顯示記憶體。

## 顯示

- 任何 80x25 文字模式程式都能顯示 Big5 中文：DOS、BIOS 輸出，以及**直接寫 B800** 的程式。
- 一、二級漢字與 Big5 符號，16x16 點陣（GNU Unifont）。畫面 25 列，加一列輸入列。
- 程式切到圖形模式時自動讓出畫面，切回文字模式後恢復。
- **表格線**：CP437 框線與 Big5 共用位元組，系統用前後文判斷。判斷錯誤時按
  `Ctrl+Alt+0` 切換成原碼顯示（不組合中文）。

## 按鍵

| 按鍵 | 作用 |
|---|---|
| `Ctrl+Space` | 中 / 英 |
| `Shift+Space` | 全形 / 半形 |
| `Ctrl+Alt+1` … `5` | 注音、倉頡、簡易、內碼、符號 |
| `Ctrl+\` | 中文模式下輪流切換輸入法 |
| `Ctrl+Alt+0` | 中文顯示 / 原碼顯示 |
| `1`–`9` | 選字 |
| `-` `=`、`PgUp` `PgDn`、`←` `→` | 選字時翻頁 |
| `Alt+1` … `9` | 選聯想詞 |
| `` ` `` 再按標點 | 全形標點（`, . ; : ? ! / [ ] ( ) < >` 等） |
| `Backspace` `Del` `←` `→` | 遇到中文字時一次處理整個字 |

## 輸入法

- **注音**：打注音後按聲調（一聲按空白鍵），用數字選字。候選字依詞頻排序，含破音字。
  選字中直接打下一個注音，會自動送出第一個候選字。
- **倉頡**（三代）：打字根（最多 5 碼）後按空白鍵，只有一個候選時直接送出。
- **簡易**：打首、尾兩碼後選字，空白鍵換頁。
- **內碼**：打 4 位十六進位 Big5 碼。
- **符號**：Big5 符號表，數字選字，空白鍵換頁，`Esc` 回到原輸入法。
- **聯想**：送出漢字後列出常接的下一個字。

## 與倚天中文的差距

尚未提供：中文列印、造字、24x24 字型、大易與行列輸入法、整詞輸入與使用者詞庫、
43/50 行模式。字型是 Unifont，不是倚天原字型。熱鍵是本系統自訂的。

其他限制：

- 自行改寫 CRTC 顯示起點或字型記憶體的文字模式程式，畫面會不正確。
- 以 `INT 10h AH=00h` 設定 mode 3 時一律清除畫面（不理會保留內容的位元）。
- 本身已能整字刪除的中文軟體，請用 `/N`，否則會刪兩次。
- 只在 DOSBox 0.74-3、QEMU + FreeDOS 1.3、js-dos 8.3.3 測試過，**未在實機測試**。

## 建置

需要 `nasm`、`python3`、`zip`：

```
./build.sh
```

```
src/    常駐程式 (NASM): meow.asm video.inc ime.inc isr.inc init.inc
tools/  mkdata.py (字型與碼表)、mkmsg.py (訊息)、tables/ (原始碼表)
data/   MEOW.DAT
demo/   js-dos 網頁 demo
tests/  自動測試
```

## 測試

```
python3 tests/run.py      # DOSBox 回歸測試，含注音、倉頡各打完《洛神賦》902 字
python3 tests/xkeys.py    # DOSBox 視窗內的真實鍵盤事件 (Xvfb + XTEST)
python3 tests/freedos.py <FreeDOS 開機磁片.img> <HIMEMX、JEMM386、MEM 所在目錄...>
```

需要 `dosbox`、`Xvfb`、`qemu-system-i386`、`mtools`、Pillow。

網頁 demo 的測試與截圖（需要 Node.js、`playwright-core`、Chromium）：

```
node tests/demo_test.js      # 測本機 demo/，並更新 demo/docs/screenshots/
DEMO_URL=https://yl01inve.github.io/meowcn/demo/ node tests/demo_test.js
python3 tests/make_gif.py    # 由截圖產生上方 GIF
```

`STATUS.md` 是 1.x 版（C 語言實作）的工作紀錄。

## 授權與資料來源

程式：GPL-3.0-or-later。

| 資料 | 來源 | 授權 |
|---|---|---|
| 字型 | GNU Unifont | GPL-2.0+ 附字型例外 / OFL-1.1 |
| 倉頡三代碼表 | [ibus-table-chinese](https://github.com/mike-fabian/ibus-table-chinese) | 可自由散布 (Freely redistributable without restriction) |
| 注音讀音、詞頻、聯想詞 | [libchewing-data](https://github.com/chewing/libchewing-data) | LGPL-2.1-or-later |
