# Мем-Пати для PS4 (лаунчер: находит сервер игры в сети и открывает его в браузере PS4).
#   make test     - собрать и проверить логику на ПК (нужны gcc, python3 + Pillow)
#   make assets   - заново сделать assets/ и sce_sys/
#   make pkg      - собрать .pkg через OpenOrbis PS4 Toolchain (нужна переменная OO_PS4_TOOLCHAIN)

TITLE_ID   := MEME00001
CONTENT_ID := IV0000-$(TITLE_ID)_00-MEMEPARTY0000000
SRC        := src/platform_orbis.c src/launcher.c src/discover.c src/gfx.c src/net_orbis.c

.PHONY: test assets pkg clean
test:
	gcc -Wall -Wextra -fsanitize=address,undefined -g tests/test_launcher.c src/launcher.c src/discover.c src/gfx.c src/net_posix.c -o /tmp/meme_test
	/tmp/meme_test

assets:
	python3 tools/make_assets.py

ifdef OO_PS4_TOOLCHAIN
TC      := $(OO_PS4_TOOLCHAIN)
CFLAGS  := -target x86_64-pc-freebsd12-elf -fPIC -funwind-tables -O2 -Wall -isysroot $(TC) -isystem $(TC)/include
LDFLAGS := -m elf_x86_64 -pie --script $(TC)/link.x --eh-frame-hdr -L$(TC)/lib -lc -lkernel -lSceVideoOut -lScePad -lSceUserService -lSceNet -lSceSystemService
# встроенное окно браузера: пока выключено (имена типов в тулчейне отличаются). Включить: make pkg MEME_WEBDLG=1
ifeq ($(MEME_WEBDLG),1)
ifneq ($(wildcard $(TC)/include/orbis/WebBrowserDialog.h),)
ifneq ($(wildcard $(TC)/lib/libSceWebBrowserDialog.*),)
ifneq ($(wildcard $(TC)/lib/libSceCommonDialog.*),)
CFLAGS  += -DMEME_WEBDLG
LDFLAGS += -lSceWebBrowserDialog -lSceCommonDialog
$(info WebBrowserDialog: включён)
endif
endif
endif
endif
OBJ     := $(patsubst src/%.c,build/%.o,$(SRC))

build/%.o: src/%.c
	@mkdir -p build
	clang $(CFLAGS) -c $< -o $@

pkg: assets $(OBJ)
	ld.lld $(TC)/lib/crt1.o $(OBJ) $(LDFLAGS) -o build/eboot.elf
	$(TC)/bin/linux/create-fself -in=build/eboot.elf -out=build/eboot.oelf --eboot=build/eboot.bin --paid 0x3800000000000011
	mkdir -p build/pkg/sce_sys build/pkg/assets
	cp sce_sys/* build/pkg/sce_sys/ && cp assets/* build/pkg/assets/ && cp build/eboot.bin build/pkg/eboot.bin
	rm -f build/pkg/pkg.gp4
	cd build/pkg && $(TC)/bin/linux/create-gp4 -out pkg.gp4 --content-id=$(CONTENT_ID) --files "$$(find . -type f | sed 's|^\./||' | tr '\n' ' ')"
	cd build/pkg && DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1 $(TC)/bin/linux/PkgTool.Core pkg_build pkg.gp4 ..
	@ls -l build/*.pkg
else
pkg:
	@echo "Set OO_PS4_TOOLCHAIN to your OpenOrbis PS4 Toolchain directory"; exit 1
endif

clean:
	rm -rf build
