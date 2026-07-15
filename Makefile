PROJECT := platform
BUILD_DIR := build
WEB_DIR := dist
CECS_DIR ?= $(or $(wildcard ../c-ecs),$(wildcard ../../c-ecs),../c-ecs)
CECS_H := $(CECS_DIR)/cecs.h
SOKOL_DIR := vendor/sokol
ASSET_OBJ_DIR := assets/vendor/kenney-platformer-kit/Models/OBJ format

MESH_MODELS := \
	character-oopi character-oozi character-oobi \
	block-grass block-grass-large block-grass-long block-grass-low block-grass-narrow \
	block-grass-large-slope block-grass-overhang-long block-moving block-moving-blue \
	platform platform-overhang platform-ramp \
	coin-gold coin-silver coin-bronze heart jewel star key \
	saw spike-block trap-spikes spring bomb \
	crate crate-item crate-strong chest barrel \
	tree tree-pine grass flowers rocks stones sign flag ladder ladder-long

GEN_H := src/generated_assets.h
GEN_C := src/generated_assets.c
CORE_H := src/game_core.h
SRC := src/main.c src/game_core.c $(GEN_C)
TEST_SRC := tests/test_game_core.c src/game_core.c
TEST_BIN := $(BUILD_DIR)/test_game_core
COVERAGE_DIR := $(BUILD_DIR)/coverage
COVERAGE_BIN := $(COVERAGE_DIR)/test_game_core

CC ?= cc
EMCC ?= emcc
PYTHON ?= python3
LLVM_PROFDATA ?= $(shell (xcrun --find llvm-profdata 2>/dev/null || command -v llvm-profdata) 2>/dev/null)
LLVM_COV ?= $(shell (xcrun --find llvm-cov 2>/dev/null || command -v llvm-cov) 2>/dev/null)

WARNINGS := -Wall -Wextra -Wno-missing-field-initializers -Wno-unused-parameter
INCLUDES := -Isrc -I$(SOKOL_DIR) -I$(CECS_DIR)
COMMON_CFLAGS := -std=c99 -O2 $(WARNINGS) $(INCLUDES)
TEST_CFLAGS ?= -std=c99 -O0 -g $(WARNINGS) $(INCLUDES)
NATIVE_CFLAGS ?=
WEB_CFLAGS ?=

UNAME_S := $(shell uname -s)
ifeq ($(UNAME_S),Darwin)
	NATIVE_BACKEND_CFLAGS := -x objective-c
	NATIVE_LDLIBS := -framework Cocoa -framework QuartzCore -framework Metal -framework MetalKit
else
	NATIVE_BACKEND_CFLAGS :=
	NATIVE_LDLIBS := -lX11 -lXi -lXcursor -lGL -ldl -lpthread
endif

.PHONY: all native web run serve clean assets test coverage clean-coverage

all: native web

assets: $(GEN_H) $(GEN_C)

$(GEN_H) $(GEN_C): tools/obj_to_c.py
	$(PYTHON) tools/obj_to_c.py \
		--src-dir "$(ASSET_OBJ_DIR)" \
		--out-h "$(GEN_H)" \
		--out-c "$(GEN_C)" \
		$(MESH_MODELS)

native: $(BUILD_DIR)/$(PROJECT)

$(BUILD_DIR)/$(PROJECT): $(SRC) $(GEN_H) $(CORE_H) $(CECS_H)
	mkdir -p $(BUILD_DIR)
	$(CC) $(COMMON_CFLAGS) $(NATIVE_CFLAGS) $(NATIVE_BACKEND_CFLAGS) $(SRC) -o $@ $(NATIVE_LDLIBS) -lm

web: $(WEB_DIR)/index.html

$(WEB_DIR)/index.html: $(SRC) $(GEN_H) $(CORE_H) $(CECS_H) web/shell.html
	mkdir -p $(WEB_DIR)
	$(EMCC) $(COMMON_CFLAGS) $(WEB_CFLAGS) $(SRC) -o $@ \
		--shell-file web/shell.html \
		-sUSE_WEBGL2=1 -sFULL_ES3=1 -sWASM=1 -sALLOW_MEMORY_GROWTH=1 -sNO_FILESYSTEM=1
	$(PYTHON) -c "from pathlib import Path; p=Path('$@'); s=p.read_text(); s=s.replace('src=\"index.js\"', 'src=\"index.js?v=controls7\"'); p.write_text(s)"

run: native
	$(BUILD_DIR)/$(PROJECT)

test: $(TEST_BIN)
	$(TEST_BIN)

$(TEST_BIN): $(TEST_SRC) $(CORE_H)
	mkdir -p $(BUILD_DIR)
	$(CC) $(TEST_CFLAGS) $(TEST_SRC) -o $@ -lm

coverage: clean-coverage
	@if [ -z "$(LLVM_PROFDATA)" ] || [ -z "$(LLVM_COV)" ]; then \
		echo "llvm-profdata and llvm-cov are required for coverage"; \
		exit 1; \
	fi
	mkdir -p $(COVERAGE_DIR)
	$(CC) $(TEST_CFLAGS) -fprofile-instr-generate -fcoverage-mapping $(TEST_SRC) -o $(COVERAGE_BIN) -lm
	LLVM_PROFILE_FILE="$(COVERAGE_DIR)/test_game_core.profraw" $(COVERAGE_BIN)
	"$(LLVM_PROFDATA)" merge -sparse "$(COVERAGE_DIR)/test_game_core.profraw" -o "$(COVERAGE_DIR)/test_game_core.profdata"
	"$(LLVM_COV)" report "$(COVERAGE_BIN)" -instr-profile="$(COVERAGE_DIR)/test_game_core.profdata" src/game_core.c | tee "$(COVERAGE_DIR)/coverage.txt"
	$(PYTHON) tools/coverage_gate.py "$(COVERAGE_DIR)/coverage.txt" 90.0

serve: web
	$(PYTHON) tools/serve_no_cache.py --dir $(WEB_DIR) --port 8000

clean-coverage:
	rm -rf $(COVERAGE_DIR)

clean:
	rm -rf $(BUILD_DIR) $(WEB_DIR) $(GEN_H) $(GEN_C)
