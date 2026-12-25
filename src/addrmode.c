/* SimAK65 addresing mode
 * Copyright A.K. 2018, 2023, 2026
 */

#include "error.h"
#include "addrmode.h"
#include "bus.h"
#include "decoder.h"
#include "simak65.h"

static int isWriteBack(enum opcode op)
{
	switch (op) {
		case ASL:
		case DEC:
		case LSR:
		case INC:
		case ROL:
		case ROR:
		case STA:
			return 1;
		default:
			return 0;
	}
}

static enum argtype modeAcc(struct simak65_cpu *cpu, u8 *args)
{
	args[0] = cpu->reg.a;

	DEBUG("Accumulator mode, args : 0x%02x", args[0]);

	/* Dummy access */
	(void)bus_read(cpu, cpu->reg.pc);

	return arg_byte;
}

static enum argtype modeAbsolute(struct simak65_cpu *cpu, u8 *args)
{
	args[0] = addrmode_nextpc(cpu);
	args[1] = addrmode_nextpc(cpu);

	DEBUG("Absolute mode, args : 0x%02x%02x", args[1], args[0]);

	return arg_addr;
}

static enum argtype modeAbsoluteX(struct simak65_cpu *cpu, u8 *args, int writeBack)
{
	u16 low, high, addr;

	low = addrmode_nextpc(cpu) + cpu->reg.x;
	high = addrmode_nextpc(cpu);

	if (writeBack || (low > 0xff)) {
		/* Dummy access */
		(void)bus_read(cpu, (high << 8) | (low & 0xff));
	}

	addr = (high << 8) + low;

	args[0] = addr & 0xff;
	args[1] = (addr >> 8) & 0xff;

	DEBUG("Absolute, X mode, args : 0x%02x%02x", args[1], args[0]);

	return arg_addr;
}

static enum argtype modeAbsoluteY(struct simak65_cpu *cpu, u8 *args, int writeBack)
{
	u16 low, high, addr;

	low = addrmode_nextpc(cpu) + cpu->reg.y;
	high = addrmode_nextpc(cpu);

	if (writeBack || (low > 0xff)) {
		/* Dummy access */
		(void)bus_read(cpu, (high << 8) | (low & 0xff));
	}

	addr = (high << 8) + low;

	args[0] = addr & 0xff;
	args[1] = (addr >> 8) & 0xff;

	DEBUG("Absolute, Y mode, args : 0x%02x%02x", args[1], args[0]);

	return arg_addr;
}

static enum argtype modeImmediate(struct simak65_cpu *cpu, u8 *args)
{
	args[0] = addrmode_nextpc(cpu);

	DEBUG("Immediate mode, args: 0x%02x", args[0]);

	return arg_byte;
}

static enum argtype modeImplicant(struct simak65_cpu *cpu, u8 *args)
{
	(void)cpu;
	(void)args;

	DEBUG("Implicant mode, no args");

	/* Dummy access */
	(void)bus_read(cpu, cpu->reg.pc);

	return arg_none;
}

static enum argtype modeIndirect(struct simak65_cpu *cpu, u8 *args)
{
	u16 addr;

	addr = addrmode_nextpc(cpu);
	addr |= (u16)addrmode_nextpc(cpu) << 8;

	/* This mode is used only by the indirect JMP. Reproduce the NMOS page wrap
	 * when the pointer is at $xxFF bug. Should be compiled out if support for
	 * the 65C02 is developed */
	args[0] = bus_read(cpu, addr);
	args[1] = bus_read(cpu, (addr & 0xff00) | ((addr + 1) & 0xff));

	DEBUG("Indirect mode, args: 0x%02x%02x from addr: 0x%04x", args[1], args[0], addr);

	return arg_addr;
}

static enum argtype modeIndirectX(struct simak65_cpu *cpu, u8 *args)
{
	u16 addr;
	u8 zp = addrmode_nextpc(cpu);

	/* Dummy access */
	(void)bus_read(cpu, zp);

	addr = (zp + cpu->reg.x) & 0xff;

	args[0] = bus_read(cpu, addr);
	args[1] = bus_read(cpu, (addr + 1) & 0xff);

	DEBUG("Indexed indirect mode, args: 0x%02x%02x from addr: 0x%04x", args[1], args[0], addr);

	return arg_addr;
}

static enum argtype modeIndirectY(struct simak65_cpu *cpu, u8 *args, int writeBack)
{
	u16 zpAddr, low, high, addr;

	zpAddr = addrmode_nextpc(cpu);

	low = bus_read(cpu, zpAddr) + cpu->reg.y;
	high = bus_read(cpu, (zpAddr + 1) & 0xff);

	if (writeBack || (low > 0xff)) {
		/* Dummy access */
		(void)bus_read(cpu, (high << 8) | (low & 0xff));
	}

	addr = (high << 8) + low;

	args[0] = addr & 0xff;
	args[1] = (addr >> 8) & 0xff;

	DEBUG("Indirect indexed mode, args: 0x%02x%02x from addr: 0x%04x", args[1], args[0], zpAddr);

	return arg_addr;
}

static enum argtype modeRelative(struct simak65_cpu *cpu, u8 *args)
{
	args[0] = addrmode_nextpc(cpu);

	DEBUG("Relative mode, args: 0x%02x", args[0]);

	return arg_addr;
}

static enum argtype modeZeropage(struct simak65_cpu *cpu, u8 *args)
{
	args[0] = addrmode_nextpc(cpu);
	args[1] = 0;

	DEBUG("Zero Page mode, args: 0x%02x%02x", args[1], args[0]);

	return arg_addr;
}

static enum argtype modeZeropageX(struct simak65_cpu *cpu, u8 *args)
{
	u8 zp = addrmode_nextpc(cpu);

	/* Dummy access */
	(void)bus_read(cpu, zp);

	args[0] = zp + cpu->reg.x;
	args[1] = 0;

	DEBUG("Zero Page, X mode, args: 0x%02x%02x", args[1], args[0]);

	return arg_addr;
}

static enum argtype modeZeropageY(struct simak65_cpu *cpu, u8 *args)
{
	u8 zp = addrmode_nextpc(cpu);

	/* Dummy access */
	(void)bus_read(cpu, zp);

	args[0] = zp + cpu->reg.y;
	args[1] = 0;

	DEBUG("Zero Page, Y mode, args: 0x%02x%02x", args[1], args[0]);

	return arg_addr;
}

static enum argtype modeJsr(struct simak65_cpu *cpu, u8 *args)
{
	/* Special mode, JSR is weird, has to do that manually */
	(void)cpu;
	(void)args;

	return arg_none;
}

u8 addrmode_nextpc(struct simak65_cpu *cpu)
{
	u8 data;

	data = bus_read(cpu, cpu->reg.pc);

	DEBUG("Read 0x%02x from pc: 0x%04x", data, cpu->reg.pc);

	++cpu->reg.pc;

	if (cpu->reg.pc == 0)
		WARN("Program counter wrap-around");

	return data;
}

enum argtype addrmode_getArgs(struct simak65_cpu *cpu, u8 *args, const struct opinfo *op)
{
	enum argtype arg_type;
	int wb = isWriteBack(op->opcode);

	switch(op->mode) {
		case mode_acc:
			arg_type = modeAcc(cpu, args);
			break;

		case mode_abs:
			arg_type = modeAbsolute(cpu, args);
			break;

		case mode_abx:
			arg_type = modeAbsoluteX(cpu, args, wb);
			break;

		case mode_aby:
			arg_type = modeAbsoluteY(cpu, args, wb);
			break;

		case mode_imm:
			arg_type = modeImmediate(cpu, args);
			break;

		case mode_imp:
			arg_type = modeImplicant(cpu, args);
			break;

		case mode_ind:
			arg_type = modeIndirect(cpu, args);
			break;

		case mode_inx:
			arg_type = modeIndirectX(cpu, args);
			break;

		case mode_iny:
			arg_type = modeIndirectY(cpu, args, wb);
			break;

		case mode_rel:
			arg_type = modeRelative(cpu, args);
			break;

		case mode_zp:
			arg_type = modeZeropage(cpu, args);
			break;

		case mode_zpx:
			arg_type = modeZeropageX(cpu, args);
			break;

		case mode_zpy:
			arg_type = modeZeropageY(cpu, args);
			break;

		case mode_jsr:
			arg_type = modeJsr(cpu, args);
			break;

		default:
			FATAL("Invalid addressing mode");
	}

	return arg_type;
}

