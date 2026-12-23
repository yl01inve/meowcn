#!/usr/bin/env python3
"""產生 src/msg.inc: 安裝程式訊息 (Big5)。修改訊息後重新執行。"""
import os

ZH = {   # 中文模式下印出
    "m_ok": "小貓中文系統 2.0 安裝完成\r\n"
            "Ctrl+Space 中/英  Shift+Space 全/半  Ctrl+\\ 換輸入法\r\n"
            "Ctrl+Alt+1 注音 2 倉頡 3 簡易 4 內碼 5 符號 0 原碼\r\n",
    "m_umb": "常駐於上位記憶體 (UMB)，傳統記憶體佔用 0 位元組\r\n",
    "m_low": "常駐於傳統記憶體: ",
    "m_bytes": " 位元組\r\n",
    "m_already": "小貓中文系統已常駐 (MEOW /U 可解除)\r\n",
    "m_cant": "無法解除: 中斷向量已被其他常駐程式接手，或版本不同\r\n",
}
EN = {   # 尚未進入中文模式時印出
    "m_novga": "MEOW: VGA required\r\n",
    "m_noxms": "MEOW: XMS driver required (HIMEMX.EXE / HIMEM.SYS)\r\n",
    "m_nodat": "MEOW: MEOW.DAT not found\r\n",
    "m_baddat": "MEOW: MEOW.DAT is damaged or unreadable\r\n",
    "m_noemb": "MEOW: not enough XMS memory (about 900KB needed)\r\n",
    "m_notres": "MEOW: not resident\r\n",
    "m_unloaded": "MEOW: unloaded\r\n",
    "m_help": "Usage: MEOW [/E] [/C] [/L] [/N] [/P] [/U]\r\n"
              "  /E  ETen Zhuyin keyboard (default: Dachen)\r\n"
              "  /C  start in Chinese input\r\n"
              "  /L  do not use UMB\r\n"
              "  /N  no whole-character delete/cursor\r\n"
              "  /P  no phrase suggestions\r\n"
              "  /U  unload\r\n",
}

out = ["; 由 tools/mkmsg.py 產生，請勿手改"]
for name, text in {**ZH, **EN}.items():
    data = list(text.encode("cp950")) + [0]
    out.append(name + ":")
    for i in range(0, len(data), 16):
        out.append("        db      " + ", ".join(str(b) for b in data[i:i + 16]))
root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
with open(os.path.join(root, "src", "msg.inc"), "w", encoding="utf-8") as f:
    f.write("\n".join(out) + "\n")
