/* SimAK65 tests - SingleStepTests (https://github.com/SingleStepTests/65x02) runner
 * Copyright A.K. 2026
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "simak65.h"
#include "decoder.h"
#include "flags.h"

#define MAX_RAM    32
#define MAX_CYCLES 16

/* B and the unused bit don't exist in the status register, only on the stack */
#define FLAGS_MASK ((uint8_t)~(FLAG_BRK | FLAG_ONE))

struct cell {
	uint16_t addr;
	uint8_t data;
};

struct state {
	uint16_t pc;
	uint8_t s, a, x, y, p;
	struct cell ram[MAX_RAM];
	unsigned int ramsz;
};

struct cycle {
	uint16_t addr;
	uint8_t data;
	char type;
};

struct test {
	char name[32];
	struct state initial;
	struct state final;
	struct cycle cycles[MAX_CYCLES];
	unsigned int cyclesz;
};

static uint8_t mem[0x10000];
static struct cycle trace[MAX_CYCLES];
static unsigned int tracesz;

/* JSON parser, limited to what the test files use */

static const char *json_file;
static const char *json_start;
static const char *json;

static void json_error(const char *what)
{
	fprintf(stderr, "%s: invalid data at offset %ld: %s\n", json_file, (long)(json - json_start), what);
	exit(2);
}

static char json_peek(void)
{
	while (*json == ' ' || *json == '\t' || *json == '\n' || *json == '\r')
		++json;
	return *json;
}

static void json_expect(char c)
{
	if (json_peek() != c)
		json_error("unexpected character");
	++json;
}

/* Returns 0 after the closing bracket, consumes the separator otherwise */
static int json_next(char close, int first)
{
	if (json_peek() == close) {
		++json;
		return 0;
	}
	if (!first)
		json_expect(',');
	return 1;
}

static unsigned int json_number(unsigned int max)
{
	unsigned long value;
	char *end;

	if (json_peek() < '0' || *json > '9')
		json_error("number expected");
	value = strtoul(json, &end, 10);
	if (value > max)
		json_error("number out of range");
	json = end;
	return value;
}

static void json_string(char *buff, size_t size)
{
	size_t len = 0;

	json_expect('"');
	while (*json != '"') {
		if (*json == '\0' || *json == '\\' || len + 1 >= size)
			json_error("unsupported string");
		buff[len++] = *json++;
	}
	++json;
	buff[len] = '\0';
}

static void parse_state(struct state *state)
{
	char key[8];
	int first;

	memset(state, 0, sizeof(*state));
	json_expect('{');
	for (first = 1; json_next('}', first); first = 0) {
		json_string(key, sizeof(key));
		json_expect(':');

		if (!strcmp(key, "pc")) {
			state->pc = json_number(0xffff);
		}
		else if (!strcmp(key, "ram")) {
			int first_cell;

			json_expect('[');
			for (first_cell = 1; json_next(']', first_cell); first_cell = 0) {
				struct cell *cell = &state->ram[state->ramsz];

				if (state->ramsz++ == MAX_RAM)
					json_error("too many memory cells");
				json_expect('[');
				cell->addr = json_number(0xffff);
				json_expect(',');
				cell->data = json_number(0xff);
				json_expect(']');
			}
		}
		else {
			uint8_t value = json_number(0xff);

			if (!strcmp(key, "s"))
				state->s = value;
			else if (!strcmp(key, "a"))
				state->a = value;
			else if (!strcmp(key, "x"))
				state->x = value;
			else if (!strcmp(key, "y"))
				state->y = value;
			else if (!strcmp(key, "p"))
				state->p = value;
			else
				json_error("unknown register");
		}
	}
}

static void parse_cycles(struct test *test)
{
	char type[8];
	int first;

	json_expect('[');
	for (first = 1; json_next(']', first); first = 0) {
		struct cycle *cycle = &test->cycles[test->cyclesz];

		if (test->cyclesz++ == MAX_CYCLES)
			json_error("too many cycles");
		json_expect('[');
		cycle->addr = json_number(0xffff);
		json_expect(',');
		cycle->data = json_number(0xff);
		json_expect(',');
		json_string(type, sizeof(type));
		cycle->type = type[0];
		json_expect(']');
	}
}

static void parse_test(struct test *test)
{
	char key[16];
	int first, sections = 0;

	test->name[0] = '\0';
	test->cyclesz = 0;
	json_expect('{');
	for (first = 1; json_next('}', first); first = 0) {
		json_string(key, sizeof(key));
		json_expect(':');

		if (!strcmp(key, "name")) {
			json_string(test->name, sizeof(test->name));
			continue;
		}

		++sections;
		if (!strcmp(key, "initial"))
			parse_state(&test->initial);
		else if (!strcmp(key, "final"))
			parse_state(&test->final);
		else if (!strcmp(key, "cycles"))
			parse_cycles(test);
		else
			json_error("unknown section");
	}
	if (sections != 3)
		json_error("incomplete test");
}

/* Test execution */

static void record(char type, uint16_t addr, uint8_t data)
{
	if (tracesz < MAX_CYCLES)
		trace[tracesz] = (struct cycle){ addr, data, type };
	++tracesz;
}

static uint8_t bus_read(void *ctx, uint16_t addr)
{
	const uint8_t *ram = ctx;

	record('r', addr, ram[addr]);
	return ram[addr];
}

static void bus_write(void *ctx, uint16_t addr, uint8_t data)
{
	uint8_t *ram = ctx;

	record('w', addr, data);
	ram[addr] = data;
}

static void run_test(const struct state *initial, struct simak65_cpu *cpu)
{
	unsigned int i;

	memset(mem, 0, sizeof(mem));
	for (i = 0; i < initial->ramsz; ++i)
		mem[initial->ram[i].addr] = initial->ram[i].data;

	cpu->bus.read = bus_read;
	cpu->bus.write = bus_write;
	cpu->bus.ctx = mem;
	simak65_init(cpu);
	cpu->reg.pc = initial->pc;
	cpu->reg.sp = initial->s;
	cpu->reg.a = initial->a;
	cpu->reg.x = initial->x;
	cpu->reg.y = initial->y;
	cpu->reg.flags = initial->p;
	cpu->cycles = 0;
	tracesz = 0;

	simak65_step(cpu);
}

static int state_ok(const struct simak65_cpu *cpu, const struct state *final)
{
	unsigned int i;

	if (cpu->reg.pc != final->pc || cpu->reg.sp != final->s || cpu->reg.a != final->a ||
			cpu->reg.x != final->x || cpu->reg.y != final->y ||
			((cpu->reg.flags ^ final->p) & FLAGS_MASK))
		return 0;

	for (i = 0; i < final->ramsz; ++i) {
		if (mem[final->ram[i].addr] != final->ram[i].data)
			return 0;
	}

	return 1;
}

static int bus_ok(const struct test *test)
{
	unsigned int i;

	if (tracesz != test->cyclesz)
		return 0;

	for (i = 0; i < tracesz; ++i) {
		if (trace[i].addr != test->cycles[i].addr || trace[i].data != test->cycles[i].data ||
				trace[i].type != test->cycles[i].type)
			return 0;
	}

	return 1;
}

static void print_details(const struct test *test, const struct simak65_cpu *cpu)
{
	const struct state *final = &test->final;
	unsigned int i;

	printf("    test \"%s\"\n", test->name);
	printf("      expected: pc %04x a %02x x %02x y %02x s %02x p %02x, %u cycles\n",
		final->pc, final->a, final->x, final->y, final->s, final->p & FLAGS_MASK, test->cyclesz);
	printf("      got:      pc %04x a %02x x %02x y %02x s %02x p %02x, %lu cycles\n",
		cpu->reg.pc, cpu->reg.a, cpu->reg.x, cpu->reg.y, cpu->reg.sp,
		cpu->reg.flags & FLAGS_MASK, cpu->cycles);

	for (i = 0; i < final->ramsz; ++i) {
		if (mem[final->ram[i].addr] != final->ram[i].data)
			printf("      memory %04x: expected %02x, got %02x\n", final->ram[i].addr,
				final->ram[i].data, mem[final->ram[i].addr]);
	}

	printf("      bus       expected   got\n");
	for (i = 0; i < test->cyclesz || (i < tracesz && i < MAX_CYCLES); ++i) {
		printf("      %5u     ", i + 1);
		if (i < test->cyclesz)
			printf("%c %04x %02x", test->cycles[i].type, test->cycles[i].addr, test->cycles[i].data);
		else
			printf("-        ");
		if (i < tracesz && i < MAX_CYCLES)
			printf("  %c %04x %02x\n", trace[i].type, trace[i].addr, trace[i].data);
		else
			printf("  -\n");
	}
}

static const char *mode_name(enum addrmode mode)
{
	switch (mode) {
		case mode_acc: return "A";
		case mode_abs: return "abs";
		case mode_abx: return "abs,X";
		case mode_aby: return "abs,Y";
		case mode_imm: return "#imm";
		case mode_ind: return "(abs)";
		case mode_inx: return "(zp,X)";
		case mode_iny: return "(zp),Y";
		case mode_rel: return "rel";
		case mode_zp: return "zp";
		case mode_zpx: return "zp,X";
		case mode_zpy: return "zp,Y";
		default: return "";
	}
}

static char *load_file(const char *path)
{
	FILE *file = fopen(path, "rb");
	char *data = NULL;
	long size;

	if (file != NULL && fseek(file, 0, SEEK_END) == 0 && (size = ftell(file)) >= 0) {
		rewind(file);
		data = malloc(size + 1);
		if (data != NULL && fread(data, 1, size, file) == (size_t)size) {
			data[size] = '\0';
			fclose(file);
			return data;
		}
	}

	fprintf(stderr, "%s: cannot read the file\n", path);
	exit(2);
}

/* Returns 0 if all tests from the file passed */
static int run_file(const char *path, int verbose)
{
	unsigned int count = 0, bad_state = 0, bad_bus = 0, bad_cycles = 0;
	static struct test test, failed_test;
	struct simak65_cpu cpu;
	char *data = load_file(path);
	uint8_t opcode = 0;
	struct opinfo info;
	int first, failed, detailed = 0;

	json_file = path;
	json_start = data;
	json = data;

	json_expect('[');
	for (first = 1; json_next(']', first); first = 0) {
		int state, bus, cycles;

		parse_test(&test);

		run_test(&test.initial, &cpu);
		opcode = trace[0].data;

		state = state_ok(&cpu, &test.final);
		bus = bus_ok(&test);
		cycles = cpu.cycles == test.cyclesz;

		++count;
		bad_state += !state;
		bad_bus += !bus;
		bad_cycles += !cycles;

		/* Show one failure per file, a wrong state is the most interesting one */
		if (verbose && ((!state && detailed < 2) || (!(bus && cycles) && detailed < 1))) {
			detailed = state ? 1 : 2;
			failed_test = test;
		}
	}
	if (json_peek() != '\0' || count == 0)
		json_error("a single, non-empty array expected");
	free(data);

	failed = bad_state || bad_bus || bad_cycles;

	info = decode(opcode);
	printf("%02x  %s %-6s  %6u  %6u  %6u  %6u  %s\n", opcode,
		(info.opcode == NOP && opcode != 0xea) ? "???" : opcodetostring(info.opcode),
		mode_name(info.mode), count, bad_state, bad_bus, bad_cycles, failed ? "FAIL" : "ok");

	if (detailed) {
		run_test(&failed_test.initial, &cpu);
		print_details(&failed_test, &cpu);
	}

	return failed;
}

int main(int argc, char *argv[])
{
	int i, verbose = 0, files, failed = 0;

	if (argc > 1 && !strcmp(argv[1], "-v"))
		verbose = 1;

	files = argc - 1 - verbose;
	if (files <= 0) {
		fprintf(stderr, "Usage: %s [-v] file.json...\n", argv[0]);
		return 2;
	}

	printf("                      failed tests\n");
	printf("op  instruction  tests   state     bus  cycles\n");
	for (i = 1 + verbose; i < argc; ++i) {
		failed += run_file(argv[i], verbose);
		fflush(stdout);
	}

	printf("singlestep: %d of %d opcodes passed\n", files - failed, files);

	return failed != 0;
}
