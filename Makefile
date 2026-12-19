# 小貓中文系統 (Meow CN) - OpenWatcom 16-bit DOS build
# GPL-3.0-or-later
#
# 需要設定環境變數 WATCOM 指向 OpenWatcom 安裝目錄 (見 build.sh)
#   export WATCOM=/path/to/tools/watcom
#   export PATH=$WATCOM/binl64:$PATH
#   export INCLUDE=$WATCOM/h

CC      = wcc
LINK    = wlink
CFLAGS  = -ml -os -zq -zu
OBJS    = build/video.obj build/font.obj build/screen.obj build/ime.obj build/tsr.obj build/meow.obj
# wlink 需要以逗號分隔 (與 build.sh 相同)
comma   := ,
empty   :=
space   := $(empty) $(empty)
OBJS_LINK = $(subst $(space),$(comma),$(OBJS))

all: build/meow.exe

build:
	mkdir -p build

build/%.obj: src/%.c src/meow.h src/meowdata.h src/labels.h src/dachen.h | build
	$(CC) $(CFLAGS) -fo=$@ $<

build/meow.exe: $(OBJS)
	$(LINK) system dos name $@ file $(OBJS_LINK)

data:
	python3 tools/gen_data.py

clean:
	rm -rf build

.PHONY: all data clean
