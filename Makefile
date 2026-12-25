CC := gcc
AR := ar
CFLAGS := -Wall -Wextra -Werror -O2 -ansi -std=gnu99
DEBUG := -DNDEBUG
INSTALL_PATH := /usr/local

LIB = libsimak65.a
HEADER = include/simak65.h
OBJ = $(addprefix build/, addrmode.o alu.o decoder.o exec.o simak65.o)

all: $(LIB)

build/%.o: src/%.c
	@mkdir -p $(@D)
	$(CC) -c -o $@ $< $(CFLAGS) $(VERSION) $(DEBUG) -MMD -MP -Iinclude -Isrc

$(LIB): $(OBJ)
	$(AR) rcs $@ $^

install:
	cp $(LIB) $(INSTALL_PATH)/lib/
	cp $(HEADER) $(INSTALL_PATH)/include/

# See test/README.md
test test-core test-functional test-singlestep:
	$(MAKE) -C test $@

clean:
	rm -rf build $(LIB)
	$(MAKE) -C test clean

-include $(OBJ:.o=.d)

.PHONY: all install clean
.PHONY: test test-core test-functional test-singlestep
