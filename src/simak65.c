/* SimAK65 interface
 * Copyright A.K. 2018, 2023, 2026
 */

#include <stddef.h>
#include "simak65.h"
#include "decoder.h"
#include "addrmode.h"
#include "types.h"
#include "flags.h"
#include "exec.h"

void simak65_step(struct simak65_cpu *cpu)
{
	u8 args[2], old = cpu->reg.flags & FLAG_IRQD;
	int delayed = 0;

	if (cpu->nmi_pending) {
		cpu->nmi_pending = 0;
		exec_nmi(cpu);
	}
	else if (cpu->irq_line && !cpu->irq_masked) {
		exec_irq(cpu);
	}
	else {
		struct opinfo op = decode(addrmode_nextpc(cpu));
		enum argtype argtype = addrmode_getArgs(cpu, args, &op);

		exec_execute(cpu, op.opcode, argtype, args);
		delayed = (op.opcode == CLI) || (op.opcode == SEI) || (op.opcode == PLP);
	}

	cpu->irq_masked = delayed ? old : (cpu->reg.flags & FLAG_IRQD);
}

void simak65_rst(struct simak65_cpu *cpu)
{
	exec_rst(cpu);
	cpu->irq_masked = 1;
	cpu->nmi_pending = 0;
}

void simak65_nmi(struct simak65_cpu *cpu, int state)
{
	if (state && !cpu->nmi_line)
		cpu->nmi_pending = 1;
	cpu->nmi_line = state;
}

void simak65_irq(struct simak65_cpu *cpu, int state)
{
	cpu->irq_line = state;
}

void simak65_init(struct simak65_cpu *cpu)
{
	cpu->reg.a = 0;
	cpu->reg.x = 0;
	cpu->reg.y = 0;
	cpu->reg.pc = 0;
	cpu->reg.sp = 0;
	cpu->reg.flags = FLAG_ONE | FLAG_BCD; /* To make programmer life not so easy */

	cpu->cycles = 0;

	cpu->irq_masked = 1;
	cpu->irq_line = 0;
	cpu->nmi_pending = 0;
	cpu->nmi_line = 0;

	exec_rst(cpu);
}
