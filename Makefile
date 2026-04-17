CC ?= gcc
CFLAGS ?= -O2 -std=gnu99 -D_DEFAULT_SOURCE -w
LDFLAGS ?=
PYTHON ?= python3
GIT ?= git

BIN := isbc86_12
SRC := src/main.c src/config.c src/memory.c src/fdc204.c src/io.c src/machine.c src/cpu8086.c \
       src/usart8251.c src/pit8253.c src/pic8259.c src/blc8538.c
SINGLESTEP_DIR := testdata/singlestep-8086

.PHONY: all clean test cpu-test help fetch-cpu-tests

all: $(BIN)

help:
	@printf '%s\n' \
	  'Targets:' \
	  '  make            Build the emulator' \
	  '  make test       Run the smoke tests' \
	  '  make cpu-test   Run the CPU SingleStepTests harness' \
	  '  make fetch-cpu-tests  Clone/update the SingleStepTests dataset into testdata/' \
	  '  make clean      Remove the emulator binary'

$(BIN): $(SRC)
	$(CC) $(CFLAGS) -Isrc -o $@ $(SRC) $(LDFLAGS)

test: $(BIN)
	$(PYTHON) tests/test_boot.py

cpu-test:
	$(PYTHON) tests/test_cpu_singlestep.py

fetch-cpu-tests:
	mkdir -p testdata
	if [ -d "$(SINGLESTEP_DIR)/.git" ]; then \
		$(GIT) -C "$(SINGLESTEP_DIR)" pull --ff-only; \
	else \
		$(GIT) clone --depth 1 https://github.com/singleStepTests/8086.git "$(SINGLESTEP_DIR)"; \
	fi

clean:
	rm -f $(BIN)
