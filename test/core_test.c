/* SimAK65 tests - known corner cases, reset and interrupts
 * Copyright A.K. 2026
 */

#include <stdio.h>
#include <string.h>
#include "simak65.h"
#include "flags.h"

#define CHECK(cond) do { \
		if (!(cond)) { \
			printf("    %s:%d: %s\n", __FILE__, __LINE__, #cond); \
			return 1; \
		} \
	} while (0)

#define MAX_ACCESSES 16

/* Targets of the vectors set by setup_vectors() */
#define NMI_HANDLER 0x9011
#define RST_HANDLER 0xa022
#define IRQ_HANDLER 0xb033

struct access {
	char type;
	uint16_t addr;
	uint8_t data;
};

static uint8_t mem[0x10000];
static struct access trace[MAX_ACCESSES];
static unsigned int accesses;
static struct simak65_cpu cpu;

static void record(char type, uint16_t addr, uint8_t data)
{
	if (accesses < MAX_ACCESSES)
		trace[accesses] = (struct access){ type, addr, data };
	++accesses;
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

static int is_access(unsigned int n, char type, uint16_t addr, uint8_t data)
{
	return n < accesses && trace[n].type == type && trace[n].addr == addr && trace[n].data == data;
}

static void setup(void)
{
	memset(mem, 0, sizeof(mem));
	cpu.bus.read = bus_read;
	cpu.bus.write = bus_write;
	cpu.bus.ctx = mem;
	simak65_init(&cpu);

	/* Don't let the reset done by init affect the results */
	cpu.reg.pc = 0x0400;
	cpu.reg.sp = 0xff;
	cpu.reg.flags = 0;
	cpu.irq_masked = 0;
	cpu.cycles = 0;
	accesses = 0;
}

/* Pointer at $00ff: the high byte comes from $0000, not from $0100 */
static void setup_zp_wrap(uint8_t opcode, uint8_t operand)
{
	mem[0x0400] = opcode;
	mem[0x0401] = operand;
	mem[0x00ff] = 0x34;
	mem[0x0000] = 0x12;
	mem[0x0100] = 0x56;
	mem[0x1234] = 0xaa;
	mem[0x5634] = 0x55;
}

static int test_indirect_y_wrap(void)
{
	setup_zp_wrap(0xb1, 0xff); /* LDA ($ff),Y */
	simak65_step(&cpu);
	CHECK(cpu.reg.a == 0xaa);
	return 0;
}

static int test_indirect_x_wrap(void)
{
	setup_zp_wrap(0xa1, 0xff); /* LDA ($ff,X) */
	simak65_step(&cpu);
	CHECK(cpu.reg.a == 0xaa);
	return 0;
}

static int test_indirect_x_wrap_indexed(void)
{
	setup_zp_wrap(0xa1, 0xfe); /* LDA ($fe,X) */
	cpu.reg.x = 1;
	simak65_step(&cpu);
	CHECK(cpu.reg.a == 0xaa);
	return 0;
}

/* NMOS bug: the high byte comes from the start of the same page */
static int test_jmp_indirect_wrap(void)
{
	mem[0x0400] = 0x6c; /* JMP ($02ff) */
	mem[0x0401] = 0xff;
	mem[0x0402] = 0x02;
	mem[0x02ff] = 0x34;
	mem[0x0200] = 0x12;
	mem[0x0300] = 0x56;
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == 0x1234);
	return 0;
}

static void setup_vectors(void)
{
	mem[0xfffa] = 0x11;
	mem[0xfffb] = 0x90;
	mem[0xfffc] = 0x22;
	mem[0xfffd] = 0xa0;
	mem[0xfffe] = 0x33;
	mem[0xffff] = 0xb0;
}

static int test_init(void)
{
	setup_vectors();
	simak65_init(&cpu);
	CHECK(cpu.reg.pc == 0xa022);
	CHECK(cpu.reg.flags & FLAG_IRQD);
	return 0;
}

static int test_reset_vector(void)
{
	setup_vectors();
	simak65_rst(&cpu);
	CHECK(cpu.reg.pc == 0xa022);
	return 0;
}

static int test_reset_masks_irq(void)
{
	setup_vectors();
	simak65_rst(&cpu);
	CHECK(cpu.reg.flags & FLAG_IRQD);
	return 0;
}

/* Reset runs the interrupt sequence with the stack writes turned into reads */
static int test_reset_bus(void)
{
	unsigned int i;

	setup_vectors();
	simak65_rst(&cpu);
	CHECK(accesses == 7);
	CHECK(cpu.cycles == 7);
	for (i = 0; i < 7; ++i)
		CHECK(trace[i].type == 'r');
	CHECK(is_access(5, 'r', 0xfffc, 0x22));
	CHECK(is_access(6, 'r', 0xfffd, 0xa0));
	return 0;
}

static int check_interrupt_state(void (*interrupt)(struct simak65_cpu *, int), uint16_t target)
{
	setup_vectors();
	cpu.reg.pc = 0x1234;
	cpu.reg.flags = FLAG_CARRY;
	interrupt(&cpu, 1);
	CHECK(accesses == 0); /* Only the line changes, step does the rest */
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == target);
	CHECK(cpu.reg.sp == 0xfc);
	CHECK(mem[0x01ff] == 0x12);
	CHECK(mem[0x01fe] == 0x34);
	CHECK(mem[0x01fd] == (FLAG_ONE | FLAG_CARRY)); /* B is clear */
	CHECK(cpu.reg.flags & FLAG_IRQD);
	CHECK(cpu.cycles == 7);
	return 0;
}

static int check_interrupt_bus(void (*interrupt)(struct simak65_cpu *, int), uint16_t vector)
{
	setup_vectors();
	cpu.reg.pc = 0x1234;
	mem[0x1234] = 0xea;
	interrupt(&cpu, 1);
	simak65_step(&cpu);
	CHECK(accesses == 7);
	CHECK(is_access(0, 'r', 0x1234, 0xea));
	CHECK(is_access(1, 'r', 0x1234, 0xea));
	CHECK(is_access(2, 'w', 0x01ff, 0x12));
	CHECK(is_access(3, 'w', 0x01fe, 0x34));
	CHECK(is_access(4, 'w', 0x01fd, FLAG_ONE));
	CHECK(is_access(5, 'r', vector, mem[vector]));
	CHECK(is_access(6, 'r', vector + 1, mem[vector + 1]));
	return 0;
}

static int test_irq_state(void)
{
	return check_interrupt_state(simak65_irq, 0xb033);
}

static int test_nmi_state(void)
{
	return check_interrupt_state(simak65_nmi, 0x9011);
}

static int test_irq_bus(void)
{
	return check_interrupt_bus(simak65_irq, 0xfffe);
}

static int test_nmi_bus(void)
{
	return check_interrupt_bus(simak65_nmi, 0xfffa);
}

/* Program at $0400 and handlers filled with NOPs, I set or clear */
static void setup_program(uint8_t flags)
{
	setup_vectors();
	memset(&mem[0x0400], 0xea, 16);
	memset(&mem[IRQ_HANDLER], 0xea, 16);
	memset(&mem[NMI_HANDLER], 0xea, 16);
	memset(&mem[RST_HANDLER], 0xea, 16);
	cpu.reg.flags = flags;
	cpu.irq_masked = flags & FLAG_IRQD;
}

static int test_irq_masked(void)
{
	setup_program(FLAG_IRQD);
	simak65_irq(&cpu, 1);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == 0x0401);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == 0x0402);
	return 0;
}

static int test_irq_released(void)
{
	setup_program(0);
	simak65_irq(&cpu, 1);
	simak65_irq(&cpu, 0);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == 0x0401);
	return 0;
}

/* The handler runs with the line still active, IRQ comes back right after RTI */
static int test_irq_level(void)
{
	setup_program(0);
	mem[IRQ_HANDLER + 1] = 0x40; /* RTI */
	simak65_irq(&cpu, 1);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == IRQ_HANDLER);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == IRQ_HANDLER + 1);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == 0x0400);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == IRQ_HANDLER);
	return 0;
}

static int test_nmi_not_masked(void)
{
	setup_program(FLAG_IRQD);
	simak65_nmi(&cpu, 1);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == NMI_HANDLER);
	return 0;
}

static int test_nmi_edge(void)
{
	setup_program(0);
	simak65_nmi(&cpu, 1);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == NMI_HANDLER);

	/* Neither holding the line nor releasing it is an edge */
	simak65_nmi(&cpu, 1);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == NMI_HANDLER + 1);
	simak65_nmi(&cpu, 0);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == NMI_HANDLER + 2);

	simak65_nmi(&cpu, 1);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == NMI_HANDLER);
	return 0;
}

static int test_nmi_pulse(void)
{
	setup_program(0);
	simak65_nmi(&cpu, 1);
	simak65_nmi(&cpu, 0);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == NMI_HANDLER);
	return 0;
}

static int test_nmi_priority(void)
{
	setup_program(0);
	mem[NMI_HANDLER] = 0x40; /* RTI */
	simak65_irq(&cpu, 1);
	simak65_nmi(&cpu, 1);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == NMI_HANDLER);
	simak65_step(&cpu); /* IRQ is masked in the NMI handler */
	CHECK(cpu.reg.pc == 0x0400);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == IRQ_HANDLER);
	return 0;
}

static int test_cli_delay(void)
{
	setup_program(FLAG_IRQD);
	mem[0x0400] = 0x58; /* CLI */
	simak65_irq(&cpu, 1);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == 0x0401);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == 0x0402);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == IRQ_HANDLER);
	return 0;
}

/* IRQ gets in after SEI, but the pushed flags already have I set */
static int test_sei_delay(void)
{
	setup_program(FLAG_IRQD);
	mem[0x0400] = 0x58; /* CLI */
	mem[0x0401] = 0x78; /* SEI */
	simak65_irq(&cpu, 1);
	simak65_step(&cpu);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == 0x0402);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == IRQ_HANDLER);
	CHECK(mem[0x01fd] == (FLAG_ONE | FLAG_IRQD));
	return 0;
}

static int test_plp_clear_delay(void)
{
	setup_program(FLAG_IRQD);
	mem[0x0400] = 0x28; /* PLP */
	cpu.reg.sp = 0xfe;
	mem[0x01ff] = 0;
	simak65_irq(&cpu, 1);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == 0x0401);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == 0x0402);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == IRQ_HANDLER);
	return 0;
}

static int test_plp_set_delay(void)
{
	setup_program(0);
	mem[0x0400] = 0x28; /* PLP */
	cpu.reg.sp = 0xfe;
	mem[0x01ff] = FLAG_IRQD;
	simak65_step(&cpu);
	simak65_irq(&cpu, 1);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == IRQ_HANDLER);
	return 0;
}

static int test_reset_irq_line(void)
{
	setup_program(0);
	simak65_irq(&cpu, 1);
	simak65_rst(&cpu);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == RST_HANDLER + 1);
	return 0;
}

static int test_init_clears_lines(void)
{
	setup_program(0);
	simak65_irq(&cpu, 1);
	simak65_nmi(&cpu, 1);
	simak65_init(&cpu);
	mem[RST_HANDLER] = 0x58; /* CLI */
	simak65_step(&cpu);
	simak65_step(&cpu);
	simak65_step(&cpu);
	CHECK(cpu.reg.pc == RST_HANDLER + 3);
	return 0;
}

static const struct {
	const char *name;
	int (*run)(void);
} tests[] = {
	{ "LDA ($ff),Y wraps the pointer within zero page", test_indirect_y_wrap },
	{ "LDA ($ff,X) with X=0 wraps the pointer within zero page", test_indirect_x_wrap },
	{ "LDA ($fe,X) with X=1 wraps the pointer within zero page", test_indirect_x_wrap_indexed },
	{ "JMP ($02ff) reads the high byte from $0200", test_jmp_indirect_wrap },
	{ "init resets the CPU", test_init },
	{ "reset loads PC from $fffc", test_reset_vector },
	{ "reset sets the I flag", test_reset_masks_irq },
	{ "reset takes 7 bus cycles", test_reset_bus },
	{ "IRQ stack, flags, vector and cycle count", test_irq_state },
	{ "NMI stack, flags, vector and cycle count", test_nmi_state },
	{ "IRQ bus sequence", test_irq_bus },
	{ "NMI bus sequence", test_nmi_bus },
	{ "IRQ waits while I is set", test_irq_masked },
	{ "IRQ released before it is taken is lost", test_irq_released },
	{ "IRQ repeats as long as the line is active", test_irq_level },
	{ "NMI ignores the I flag", test_nmi_not_masked },
	{ "NMI is taken once per edge", test_nmi_edge },
	{ "NMI pulse is remembered", test_nmi_pulse },
	{ "NMI goes before IRQ", test_nmi_priority },
	{ "IRQ is taken one instruction after CLI", test_cli_delay },
	{ "IRQ can still be taken right after SEI", test_sei_delay },
	{ "IRQ is taken one instruction after PLP clears I", test_plp_clear_delay },
	{ "IRQ can still be taken right after PLP sets I", test_plp_set_delay },
	{ "reset masks an active IRQ line", test_reset_irq_line },
	{ "init clears the IRQ and NMI lines", test_init_clears_lines },
};

int main(void)
{
	const unsigned int count = sizeof(tests) / sizeof(tests[0]);
	unsigned int i, failed = 0;

	for (i = 0; i < count; ++i) {
		int result;

		setup();
		result = tests[i].run();
		failed += result;
		printf("%s %s\n", result ? "FAIL" : "ok  ", tests[i].name);
	}

	printf("core: %u of %u tests passed\n", count - failed, count);

	return failed != 0;
}
