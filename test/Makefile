CC := gcc
CFLAGS := -Wall -Wextra -Werror -O2 -std=gnu99

# The tests hit unusual cases on purpose, so the core is built here with
# warnings silenced (LOG_LEVEL=1). That leaves empty if bodies behind.
CORE_CFLAGS := $(CFLAGS) -DNDEBUG -DLOG_LEVEL=1 -Wno-empty-body

CORE = $(addprefix build/core/, addrmode.o alu.o decoder.o exec.o simak65.o)
BIN = build/core_test build/functional_test build/singlestep_test

# External test data, pinned to fixed revisions and downloaded on first use
FUNCTIONAL_REV = 7954e2dbb49c469ea286070bf46cdd71aeb29e4b
FUNCTIONAL_SHA = fa12bfc761e6f9057e4cc01a665a7b800ff01ae91f598af1e39a1201d01953fd
FUNCTIONAL_URL = https://raw.githubusercontent.com/Klaus2m5/6502_65C02_functional_tests/$(FUNCTIONAL_REV)/bin_files
SINGLESTEP_REV = 2f6980a2d95757486c7bee24355c360e40e2a224
SINGLESTEP_URL = https://raw.githubusercontent.com/SingleStepTests/65x02/$(SINGLESTEP_REV)/6502/v1

FETCH = curl -fL --silent --show-error --compressed --retry 3

DOCUMENTED = \
	00 01 05 06 08 09 0a 0d 0e 10 11 15 16 18 19 1d 1e \
	20 21 24 25 26 28 29 2a 2c 2d 2e 30 31 35 36 38 39 3d 3e \
	40 41 45 46 48 49 4a 4c 4d 4e 50 51 55 56 58 59 5d 5e \
	60 61 65 66 68 69 6a 6c 6d 6e 70 71 75 76 78 79 7d 7e \
	81 84 85 86 88 8a 8c 8d 8e 90 91 94 95 96 98 99 9a 9d \
	a0 a1 a2 a4 a5 a6 a8 a9 aa ac ad ae \
	b0 b1 b4 b5 b6 b8 b9 ba bc bd be \
	c0 c1 c4 c5 c6 c8 c9 ca cc cd ce d0 d1 d5 d6 d8 d9 dd de \
	e0 e1 e4 e5 e6 e8 e9 ea ec ed ee f0 f1 f5 f6 f8 f9 fd fe

# Opcodes to test, two lowercase hex digits each, e.g. OPCODES="a9 b1"
OPCODES = $(DOCUMENTED)
SINGLESTEP = $(OPCODES:%=data/singlestep/%.json)

all: $(BIN)

# Runs both suites even if the first one fails
test:
	@result=0; \
	$(MAKE) test-core || result=1; \
	$(MAKE) test-functional || result=1; \
	exit $$result

test-core: build/core_test
	./build/core_test

test-functional: build/functional_test data/6502_functional_test.bin
	./build/functional_test data/6502_functional_test.bin

test-singlestep: build/singlestep_test $(SINGLESTEP)
	@./build/singlestep_test $(if $(V),-v) $(SINGLESTEP)

data/6502_functional_test.bin:
	@mkdir -p $(@D)
	$(FETCH) -o $@.tmp $(FUNCTIONAL_URL)/$(@F)
	echo "$(FUNCTIONAL_SHA)  $@.tmp" | sha256sum -c -
	mv $@.tmp $@

data/singlestep/%.json:
	@mkdir -p $(@D)
	@echo "Fetching $(@F)"
	@$(FETCH) -o $@.tmp $(SINGLESTEP_URL)/$(@F)
	@mv $@.tmp $@

build/core/%.o: ../src/%.c
	@mkdir -p $(@D)
	$(CC) -c -o $@ $< $(CORE_CFLAGS) -MMD -MP -I../include -I../src

build/%.o: %.c
	@mkdir -p $(@D)
	$(CC) -c -o $@ $< $(CFLAGS) -MMD -MP -I../include -I../src

$(BIN): build/%: build/%.o $(CORE)
	$(CC) -o $@ $^

# Keeps the downloaded data, distclean removes it too
clean:
	rm -rf build

distclean: clean
	rm -rf data

-include $(CORE:.o=.d) $(BIN:=.d)

.SECONDARY:
.PHONY: all test test-core test-functional test-singlestep clean distclean
