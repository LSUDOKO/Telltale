# Telltale. Host targets build and test the portable core; QNX targets need
# the QNX SDP 8.0 environment (source qnxsdp-env.sh).
#
#   make test        host unit tests (C core + the AI red-team MCP server)
#   make preview     host render of the cockpit to build/preview/*.ppm
#   make qnx         all QNX binaries into build/x86_64/

CC      ?= cc
CFLAGS  ?= -O2 -g -Wall -Wextra -std=c11 -D_DEFAULT_SOURCE
CORE    := src/signals.c src/telltale_logic.c src/raster.c src/font.c src/strip.c src/cockpit.c

QCC     := qcc -Vgcc_ntox86_64
QFLAGS  := -O2 -g -Wall -Wextra -std=gnu11 -D_QNX_SOURCE
QOUT    := build/x86_64
QBINS   := $(basename $(notdir $(wildcard target/*.c)))

.PHONY: test preview qnx clean
test: build/test_core
	./build/test_core
	python3 tests/test_redteam.py

build/test_core: tests/test_core.c $(CORE) src/*.h
	@mkdir -p build
	$(CC) $(CFLAGS) -fsanitize=address,undefined -o $@ tests/test_core.c $(CORE) -lm

build/preview-bin: tools/preview.c $(CORE) src/*.h
	@mkdir -p build
	$(CC) $(CFLAGS) -o $@ tools/preview.c $(CORE) -lm

preview: build/preview-bin
	@mkdir -p build/preview
	./build/preview-bin build/preview

qnx: $(addprefix $(QOUT)/,$(QBINS))

$(QOUT)/%: target/%.c $(CORE) src/*.h target/*.h
	@mkdir -p $(QOUT)
	$(QCC) $(QFLAGS) -o $@ $< $(CORE) -lscreen -lm

clean:
	rm -rf build
