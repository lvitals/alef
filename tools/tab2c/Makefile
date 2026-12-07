# Standalone build for tab2c itself. This is a HOST build tool, not
# part of any program alefc/alef-as ever compiles - using the system
# cc here is the same accepted exception the current implementation's "Objetivo"
# already carves out for bootstrapping the toolchain's own source
# (see the shared pipeline design's own note on this). It never
# touches alefc, never wraps it, and nothing it produces ships in a
# compiled alef/C program's own output.

CC      ?= cc
CFLAGS  ?= -std=c99 -pedantic -Wall -Wextra -O2
BUILD   := ../../build/tools

.PHONY: all clean

all: $(BUILD)/tab2c

$(BUILD)/tab2c: tab2c.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) -o $@ tab2c.c

clean:
	rm -f $(BUILD)/tab2c
