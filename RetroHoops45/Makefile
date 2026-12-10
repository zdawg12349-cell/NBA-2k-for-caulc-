# =============================================================================
# RETRO HOOPS 45 - TI-Nspire CX II (Ndless) basketball game
#
#   make            release build  -> dist/RetroHoops45.tns
#   make release    same as above
#   make debug      debug build    -> dist/RetroHoops45_debug.tns (-Og -g, FPS overlay forced on)
#   make test       build + run the host (Linux) automated test-suite
#   make host       host tools: build/host/rh45_host (bench, screenshots, scripted app runs)
#   make desktop    playable SDL2 desktop build (needs libsdl2-dev)
#   make assets     regenerate src/generated/*.h from assets/ (python3)
#   make zip        source archive -> dist/RetroHoops45_source.zip
#   make clean
#
# SDK: set NDLESS_SDK (default /opt/ndless-sdk). See tools/setup_ndless_sdk.sh.
# =============================================================================

NDLESS_SDK ?= /opt/ndless-sdk
EXE        := RetroHoops45
DIST       := dist
BUILD      := build

# --- toolchain discovery ------------------------------------------------------
ifneq ($(wildcard $(NDLESS_SDK)/toolchain/install/bin/arm-none-eabi-gcc),)
  TOOLCHAIN_BIN := $(NDLESS_SDK)/toolchain/install/bin
else
  TOOLCHAIN_BIN := $(patsubst %/,%,$(dir $(shell command -v arm-none-eabi-gcc 2>/dev/null)))
endif
export _NDLESS_TOOLCHAIN_PATH := $(TOOLCHAIN_BIN)
export PATH := $(NDLESS_SDK)/bin:$(TOOLCHAIN_BIN):$(PATH)

NSPIRE_CXX := nspire-g++
NSPIRE_LD  := nspire-ld
GENZEHN    := genzehn
MAKEPRG    := make-prg

COMPAT_LIB := $(NDLESS_SDK)/toolchain/newlib-compat
ifneq ($(wildcard $(COMPAT_LIB)/libc.a),)
  COMPAT_LDFLAGS := -L$(COMPAT_LIB)
endif

# --- sources -------------------------------------------------------------------
CORE_SRC := $(wildcard src/engine/*.cpp src/gameplay/*.cpp src/entities/*.cpp \
              src/animation/*.cpp src/teams/*.cpp src/interface/*.cpp src/system/*.cpp)
DEVICE_SRC := src/main.cpp src/platform/display.cpp src/platform/input.cpp \
              src/platform/nspire_platform.cpp $(CORE_SRC)
HOST_PLAT  := src/platform/input.cpp src/platform/host_platform.cpp
TEST_SRC   := $(wildcard tests/*.cpp)

COMMON_FLAGS := -std=gnu++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics \
                -ffunction-sections -fdata-sections -Wall -Wextra -Wno-unused-parameter \
                -Wno-missing-field-initializers -Isrc

DEV_FLAGS_REL := $(COMMON_FLAGS) -marm -O2 -fomit-frame-pointer -DNDEBUG
DEV_FLAGS_DBG := $(COMMON_FLAGS) -marm -Og -g -DRH_DEBUG
DEV_LDFLAGS   := $(COMPAT_LDFLAGS) -Wl,--gc-sections
# genzehn accepts each option once: the program name is passed separately per build
ZEHNFLAGS     := --author "RetroHoops45 project" --version 100 \
                 --notice "Original retro 3D basketball for TI-Nspire CX II" \
                 --240x320-support true --uses-lcd-blit true --compress

REL_OBJ := $(patsubst src/%.cpp,$(BUILD)/nspire-release/%.o,$(DEVICE_SRC))
DBG_OBJ := $(patsubst src/%.cpp,$(BUILD)/nspire-debug/%.o,$(DEVICE_SRC))

HOST_CXX   ?= g++
HOST_FLAGS := $(COMMON_FLAGS) -O2 -g -DRH_HOST
HOST_CORE_OBJ := $(patsubst src/%.cpp,$(BUILD)/host/%.o,$(CORE_SRC) $(HOST_PLAT))

.PHONY: all release debug test host desktop assets zip clean check-sdk

all: release

release: check-sdk $(DIST)/$(EXE).tns
debug: check-sdk $(DIST)/$(EXE)_debug.tns

check-sdk:
	@command -v $(NSPIRE_CXX) >/dev/null 2>&1 || { echo "Ndless SDK not found (NDLESS_SDK=$(NDLESS_SDK)). Run tools/setup_ndless_sdk.sh"; exit 1; }
	@test -n "$(TOOLCHAIN_BIN)" || { echo "arm-none-eabi toolchain not found"; exit 1; }

$(BUILD)/nspire-release/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(NSPIRE_CXX) $(DEV_FLAGS_REL) -MMD -c $< -o $@

$(BUILD)/nspire-debug/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(NSPIRE_CXX) $(DEV_FLAGS_DBG) -MMD -c $< -o $@

$(BUILD)/nspire-release/$(EXE).elf: $(REL_OBJ)
	$(NSPIRE_LD) $^ -o $@ $(DEV_LDFLAGS) -Wl,-Map=$(BUILD)/nspire-release/$(EXE).map

$(BUILD)/nspire-debug/$(EXE).elf: $(DBG_OBJ)
	$(NSPIRE_LD) $^ -o $@ $(DEV_LDFLAGS)

$(DIST)/$(EXE).tns: $(BUILD)/nspire-release/$(EXE).elf
	@mkdir -p $(DIST)
	$(GENZEHN) --input $< --output $(BUILD)/nspire-release/$(EXE).zehn --name "Retro Hoops 45" $(ZEHNFLAGS)
	$(MAKEPRG) $(BUILD)/nspire-release/$(EXE).zehn $@
	@$(GENZEHN) --info --input $(BUILD)/nspire-release/$(EXE).zehn | head -12
	@ls -l $@

$(DIST)/$(EXE)_debug.tns: $(BUILD)/nspire-debug/$(EXE).elf
	@mkdir -p $(DIST)
	$(GENZEHN) --input $< --output $(BUILD)/nspire-debug/$(EXE).zehn --name "Retro Hoops 45 DBG" $(ZEHNFLAGS)
	$(MAKEPRG) $(BUILD)/nspire-debug/$(EXE).zehn $@

# --- host ----------------------------------------------------------------------
$(BUILD)/host/%.o: src/%.cpp
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_FLAGS) -MMD -c $< -o $@

$(BUILD)/host/tests/%.o: tests/%.cpp
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(HOST_FLAGS) -MMD -c $< -o $@

$(BUILD)/host/rh45_tests: $(HOST_CORE_OBJ) $(patsubst tests/%.cpp,$(BUILD)/host/tests/%.o,$(filter-out tests/host_runner.cpp,$(TEST_SRC)))
	$(HOST_CXX) $^ -o $@ -lz

$(BUILD)/host/rh45_host: $(HOST_CORE_OBJ) $(BUILD)/host/tests/host_runner.o
	$(HOST_CXX) $^ -o $@ -lz

test: $(BUILD)/host/rh45_tests
	./$(BUILD)/host/rh45_tests

host: $(BUILD)/host/rh45_host

desktop:
	@mkdir -p $(BUILD)/desktop
	$(HOST_CXX) $(COMMON_FLAGS) -O2 -DRH_HOST -DRH_SDL $(CORE_SRC) src/main.cpp $(HOST_PLAT) \
	    -o $(BUILD)/desktop/rh45_desktop $$(sdl2-config --cflags --libs) -lz
	@echo "Run: ./$(BUILD)/desktop/rh45_desktop"

assets:
	python3 tools/asset_converter.py

zip:
	@mkdir -p $(DIST)
	cd .. && rm -f RetroHoops45/$(DIST)/$(EXE)_source.zip && \
	  zip -qr RetroHoops45/$(DIST)/$(EXE)_source.zip RetroHoops45 -x 'RetroHoops45/build/*' 'RetroHoops45/$(DIST)/*.zip' 'RetroHoops45/$(DIST)/*_debug.tns' 'RetroHoops45/docs/video/*'
	@ls -l $(DIST)/$(EXE)_source.zip

clean:
	rm -rf $(BUILD)/nspire-release $(BUILD)/nspire-debug $(BUILD)/host $(BUILD)/desktop
	rm -f $(DIST)/$(EXE).tns $(DIST)/$(EXE)_debug.tns

-include $(REL_OBJ:.o=.d) $(DBG_OBJ:.o=.d) $(HOST_CORE_OBJ:.o=.d) $(patsubst tests/%.cpp,$(BUILD)/host/tests/%.d,$(TEST_SRC))
