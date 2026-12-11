# WhiskerWave FM1: host build and tests.
#   make            tables + host tests (needs the plugin's ww_tables.bin and TableNames.h, see PLUGIN)
#   make test       run the host tests
#   make compare    compare renders with the plugin's own table read (tools/compare_plugin.py)
#   make web        the one-file web test page (needs clang with the wasm32 target): build/web/index.html
#   make levels     re-level the factory presets (writes MASTER into presets/presets.json)

PLUGIN ?= ../whiskerwave-vst
# the 28 tables the plugin's factory presets play (tools/preset_tables.py lists them)
TABLES ?= 0,34,2,3,30,28,38,4,33,29,16,5,27,11,26,39,37,8,31,6,12,23,24,17,14,25,18,15
BUDGET_KIB ?= 640
CC ?= cc
CFLAGS ?= -O2 -std=c99 -Wall -Wextra -Wno-unused-parameter -ffp-contract=off

GEN = build/gen/ww_tables_gen.c
PGEN = build/gen/ww_presets_gen.c
SRC = engine/ww_engine.c engine/ww_build.c engine/ww_filter.c engine/ww_fx.c $(GEN)

all: device-rules build/host_test build/level_presets build/preset_audit

build/preset_audit: tools/preset_audit.c $(SRC) $(PGEN) engine/*.h
	$(CC) $(CFLAGS) -D_DEFAULT_SOURCE -Iengine -o $@ tools/preset_audit.c $(SRC) $(PGEN) -lm

# the FM-1's FPU is single precision: no double anywhere in the engine (the tests may use it)
device-rules: $(SRC)
	$(CC) -std=c99 -fsyntax-only -Wall -Werror=double-promotion -Werror=float-conversion -Iengine engine/*.c

$(PGEN): tools/make_presets.py presets/presets.json engine/ww_params.h engine/ww_filter.c
	mkdir -p build/gen
	python3 tools/make_presets.py presets/presets.json $(PLUGIN)/src/TableNames.h $(TABLES) $@

build/level_presets: tools/level_presets.c $(SRC) $(PGEN) engine/*.h
	$(CC) $(CFLAGS) -D_DEFAULT_SOURCE -Iengine -o $@ tools/level_presets.c $(SRC) $(PGEN) -lm

$(GEN): tools/make_tables.py $(PLUGIN)/data/ww_tables.bin
	python3 tools/make_tables.py $(PLUGIN)/data/ww_tables.bin $(PLUGIN)/src/TableNames.h build/gen \
	  --budget-kib $(BUDGET_KIB) --tables $(TABLES)

build/host_test: tests/host_test.c $(SRC) engine/*.h
	$(CC) $(CFLAGS) -D_DEFAULT_SOURCE -Iengine -o $@ tests/host_test.c $(SRC) -lm

test: build/host_test build/level_presets build/preset_audit
	./build/host_test
	./build/level_presets
	./build/preset_audit

WASM_EXPORTS = $(shell python3 tools/wasm_exports.py)
build/wasm/ww.wasm: web/wasm_api.c web/wasm_stub.c $(SRC) $(PGEN) engine/*.h
	mkdir -p build/wasm
	clang --target=wasm32 -O3 -std=c99 -ffreestanding -nostdlib -fno-builtin -Iengine -mbulk-memory -Wl,--no-entry $(WASM_EXPORTS) \
	  -Wl,--initial-memory=4194304 -Wl,-z,stack-size=65536 -o $@ web/wasm_api.c web/wasm_stub.c $(SRC) $(PGEN)

web: build/wasm/ww.wasm web/index.template.html web/fm1_mockup.template.html tools/make_web.py
	mkdir -p build/web
	python3 tools/make_web.py web/fm1_mockup.template.html build/wasm/ww.wasm "$(shell git describe --always --dirty 2>/dev/null || echo dev)" build/web/fm1-mockup.html
	python3 tools/make_web.py web/index.template.html build/wasm/ww.wasm "$(shell git describe --always --dirty 2>/dev/null || echo dev)" build/web/index.html

levels: build/level_presets
	./build/level_presets | python3 tools/apply_levels.py
	$(MAKE) $(PGEN) build/level_presets

compare: build/host_test
	python3 tools/compare_plugin.py $(PLUGIN)

clean:
	rm -rf build

.PHONY: all device-rules test compare levels web clean
