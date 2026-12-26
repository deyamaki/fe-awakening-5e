ROOT := $(CURDIR)
PYTHON := $(ROOT)/.venv/bin/python
CC := gcc

.PHONY: all extract catalog elf ghidra-init ghidra index build rebuild test run playground devmenu studio dev debug trace smoke clean-build

all: test build

extract:
	$(PYTHON) scripts/extract_rom.py

catalog:
	$(PYTHON) scripts/extract_game_catalog.py

elf:
	$(PYTHON) scripts/make_elf.py

ghidra-init:
	scripts/init_ghidra.sh

ghidra:
	scripts/launch_ghidra.sh

index:
	$(PYTHON) scripts/map_codebase.py

build:
	$(PYTHON) scripts/build_mod.py

rebuild:
	$(PYTHON) scripts/build_mod.py --force

test:
	mkdir -p work/build
	$(CC) -O2 -Wall -Wextra -Iinclude src/rules5e/fe5e_combat.c src/rules5e/fe5e_weapons_table.c src/rules5e/fe5e_downed.c src/rules5e/fe5e_throw.c src/turn_order/fe5e_initiative.c src/turn_order/fe5e_actions.c src/turn_order/fe5e_reactions.c src/camera/fe5e_camera.c src/movement/fe5e_free_move.c src/movement/fe5e_ai_free_move.c tests/test_rules5e.c -lm -o work/build/test_rules5e
	./work/build/test_rules5e

run:
	./fe5e play

playground:
	./fe5e playground

devmenu:
	./fe5e devmenu

studio:
	./fe5e studio

dev:
	./fe5e menu

debug:
	./fe5e debug

trace:
	./fe5e trace

smoke:
	./fe5e smoke

clean-build:
	rm -rf work/build out/fe_awakening_5e.so
