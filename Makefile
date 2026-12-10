# WhiskerWave FM1: host build and tests.
#   make            tables + host tests (needs the plugin's ww_tables.bin and TableNames.h, see PLUGIN)
#   make test       run the host tests
#   make compare    compare renders with the plugin's own table read (tools/compare_plugin.py)

PLUGIN ?= ../whiskerwave-vst
# the 28 tables the plugin's factory presets play (tools/preset_tables.py lists them)
TABLES ?= 0,34,2,3,30,28,38,4,33,29,16,5,27,11,26,39,37,8,31,6,12,23,24,17,14,25,18,15
BUDGET_KIB ?= 640
CC ?= cc
CFLAGS ?= -O2 -std=c99 -Wall -Wextra -Wno-unused-parameter

GEN = build/gen/ww_tables_gen.c
SRC = engine/ww_engine.c engine/ww_build.c engine/ww_filter.c engine/ww_fx.c $(GEN)

all: build/host_test

$(GEN): tools/make_tables.py $(PLUGIN)/data/ww_tables.bin
	python3 tools/make_tables.py $(PLUGIN)/data/ww_tables.bin $(PLUGIN)/src/TableNames.h build/gen \
	  --budget-kib $(BUDGET_KIB) --tables $(TABLES)

build/host_test: tests/host_test.c $(SRC) engine/*.h
	$(CC) $(CFLAGS) -D_DEFAULT_SOURCE -Iengine -o $@ tests/host_test.c $(SRC) -lm

test: build/host_test
	./build/host_test

compare: build/host_test
	python3 tools/compare_plugin.py $(PLUGIN)

clean:
	rm -rf build

.PHONY: all test compare clean
