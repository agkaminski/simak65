/* SimAK65 tests - Klaus Dormann's 6502 functional test runner
 * Copyright A.K. 2026
 */

#include <stdio.h>
#include "simak65.h"

#define START_ADDR   0x0400
#define SUCCESS_ADDR 0x3469
#define TEST_CASE    0x0200 /* The program keeps the current test number here */
#define MAX_STEPS    100000000UL

static uint8_t mem[0x10000];

static uint8_t bus_read(void *ctx, uint16_t addr)
{
	const uint8_t *ram = ctx;

	return ram[addr];
}

static void bus_write(void *ctx, uint16_t addr, uint8_t data)
{
	uint8_t *ram = ctx;

	ram[addr] = data;
}

int main(int argc, char *argv[])
{
	struct simak65_cpu cpu;
	unsigned long steps;
	FILE *file;

	if (argc != 2) {
		fprintf(stderr, "Usage: %s 6502_functional_test.bin\n", argv[0]);
		return 2;
	}

	file = fopen(argv[1], "rb");
	if (file == NULL || fread(mem, 1, sizeof(mem), file) != sizeof(mem)) {
		fprintf(stderr, "%s: cannot read a 64 KiB image\n", argv[1]);
		return 2;
	}
	fclose(file);

	cpu.bus.read = bus_read;
	cpu.bus.write = bus_write;
	cpu.bus.ctx = mem;
	simak65_init(&cpu);
	cpu.reg.pc = START_ADDR;
	cpu.reg.sp = 0xff;

	/* The program reports the result by jumping to itself */
	for (steps = 0; steps < MAX_STEPS; ++steps) {
		uint16_t pc = cpu.reg.pc;

		simak65_step(&cpu);

		if (cpu.reg.pc != pc)
			continue;

		if (pc == SUCCESS_ADDR) {
			printf("functional: passed, %lu instructions\n", steps);
			return 0;
		}

		printf("functional: FAILED, trapped at $%04x in test $%02x "
			"(see 6502_functional_test.lst)\n", pc, mem[TEST_CASE]);
		return 1;
	}

	printf("functional: FAILED, no result after %lu instructions, pc $%04x\n", steps, cpu.reg.pc);
	return 1;
}
