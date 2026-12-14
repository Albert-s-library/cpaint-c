# PixelStudio - pixel painter for the Casio ClassPad II (fx-CP400)
#
#   make test                 host build + scenarios (gcc)
#   make hh3 SDK_DIR=<path>   calculator build (sh4a_nofpueb-elf-gcc)
#
# For the calculator build the HollyHock-3 SDK must be built first
# (libsdk.a), exactly like the SDK's app_template.

HOST_CC ?= gcc
CFLAGS  ?= -std=c11 -O2 -Wall -Wextra
INC      = -Isrc -Iplatform -Iplatform/host

CORE_SRC = src/core.c src/ui.c src/app.c src/fileio.c src/color.c src/sfmt.c src/shape.c
HOST_SRC = $(CORE_SRC) platform/host/plat_host.c tests/test_main.c
HH3_SRC  = $(CORE_SRC) platform/hh3/plat_hh3.c platform/hh3/main.c
WIN_SRC  = $(CORE_SRC) platform/win32/plat_win32.c platform/win32/main_win.c

APP      = pixelstudio
SH4_CC   = sh4a_nofpueb-elf-g++
SH4_LD   = sh4a_nofpueb-elf-g++
SH4_STRIP= sh4a_nofpueb-elf-strip
SH4_FLAGS= -ffunction-sections -fdata-sections -Os -fno-exceptions -fno-rtti \
           -fno-asynchronous-unwind-tables -fno-unwind-tables -fno-threadsafe-statics \
           -fno-use-cxa-atexit -fmerge-all-constants
SH4_CXX  = -x c++ -std=c++20

# the official toolchain image has the SDK at /sdk
SDK_DIR ?= /sdk

.PHONY: all test hh3 win32 clean

all: test

build/pixelstudio_tests: $(HOST_SRC) src/font_data.h
	mkdir -p build
	$(HOST_CC) $(CFLAGS) $(INC) $(HOST_SRC) -o $@

test: build/pixelstudio_tests
	cd . && ./build/pixelstudio_tests

# PC preview window (mouse = touch screen, keyboard = calculator keys)
win32: $(WIN_SRC) src/font_data.h
	mkdir -p build
	$(HOST_CC) -std=c11 -O2 -Wall -Wextra -mwindows \
		-Isrc -Iplatform -Iplatform/win32 \
		$(WIN_SRC) -o build/pixelstudio_win.exe -lgdi32 -luser32
	@echo "built build/pixelstudio_win.exe"

hh3:
	@test -f "$(SDK_DIR)/libsdk.a" || ( echo "error: $(SDK_DIR)/libsdk.a not found - set SDK_DIR"; exit 1 )
	mkdir -p build/hh3
	$(SH4_CC) $(SH4_CXX) -c $(SH4_FLAGS) -Wall -Wextra -I$(SDK_DIR)/include -Isrc $(CORE_SRC) platform/hh3/plat_hh3.c platform/hh3/main.c
	mv *.o build/hh3/
	$(SH4_LD) $(SH4_FLAGS) -Wl,--gc-sections -Wl,-Ttext-segment,0x8C052800 \
		-L$(SDK_DIR) -o build/hh3/$(APP).elf build/hh3/*.o -lsdk
	$(SH4_STRIP) -o build/hh3/$(APP).hh3 build/hh3/$(APP).elf
	@ls -l build/hh3/$(APP).hh3

clean:
	rm -rf build
