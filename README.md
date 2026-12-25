# simak65 - 6502 CPU simulator library

A small C library that simulates the NMOS 6502, based on the simulator of the
[AK6502 CPU](https://github.com/agkaminski/AK6502). It simulates the CPU only: memory and peripherals are
provided by the user through two bus callbacks.

- All documented instructions, including decimal mode with the NMOS flag behaviour.
- Cycle accurate: every CPU cycle is one bus access, dummy reads and writes included, in the same order as on
  the real chip.
- Level-sensitive IRQ and edge-sensitive NMI lines.
- No global state, so any number of CPUs can be simulated at once.
- No dependencies other than the C standard library.

See [Limitations](#limitations) for what is not simulated.

## Build

Only `make` and `gcc` are needed:

	make
	sudo make install

This builds `libsimak65.a`, then copies it to `/usr/local/lib` and the API header to `/usr/local/include`.
Use `make install INSTALL_PATH=<path>` to install to another location, its `lib` and `include` directories
have to exist.

## Example

This program puts a short 6502 routine in memory, which prints `Hi` by writing to a character output at `$f001`:

```c
#include <stdio.h>
#include <string.h>
#include <simak65.h>

static uint8_t memory[0x10000];

static uint8_t bus_read(void *ctx, uint16_t address)
{
	uint8_t *mem = ctx;

	return mem[address];
}

static void bus_write(void *ctx, uint16_t address, uint8_t byte)
{
	uint8_t *mem = ctx;

	if (address == 0xf001)
		putchar(byte);
	else
		mem[address] = byte;
}

int main(void)
{
	static const uint8_t program[] = {
		0xa9, 'H',        /* 0200: LDA #'H'  */
		0x8d, 0x01, 0xf0, /* 0202: STA $f001 */
		0xa9, 'i',        /* 0205: LDA #'i'  */
		0x8d, 0x01, 0xf0, /* 0207: STA $f001 */
		0x4c, 0x0a, 0x02  /* 020a: JMP $020a */
	};
	struct simak65_cpu cpu = { 0 };

	memcpy(&memory[0x0200], program, sizeof(program));
	memory[0xfffc] = 0x00; /* Reset vector: $0200 */
	memory[0xfffd] = 0x02;

	cpu.bus.read = bus_read;
	cpu.bus.write = bus_write;
	cpu.bus.ctx = memory;

	simak65_init(&cpu);

	while (cpu.reg.pc != 0x020a)
		simak65_step(&cpu);

	printf("\n%lu cycles\n", cpu.cycles);

	return 0;
}
```

Build it with the installed library:

	gcc -o example example.c -lsimak65

It prints `Hi` and `19 cycles`: 7 for the reset and 12 for the four instructions.

## API

The whole interface is in [`simak65.h`](include/simak65.h).

### struct simak65_cpu

Holds the complete state of one CPU.

| Field | Description |
|---|---|
| `reg` | Registers: `pc`, `a`, `x`, `y`, `sp` and `flags` |
| `cycles` | Number of cycles since `simak65_init()`, never cleared by the library afterwards |
| `bus` | Bus callbacks, set by the user |
| `irq_masked`, `irq_line`, `nmi_pending`, `nmi_line` | Internal interrupt state, use the functions below instead |

`reg.flags` has the 6502 layout, `NV-BDIZC` from bit 7 to bit 0. Bits 4 and 5 exist only in the copy pushed to
the stack, so ignore them in `reg.flags`.

### Bus callbacks

```c
uint8_t (*read)(void *ctx, uint16_t address);
void (*write)(void *ctx, uint16_t address, uint8_t byte);
void *ctx;
```

`ctx` is passed to both callbacks unchanged and can point to anything, or be `NULL`.

Each call is exactly one CPU cycle, so the callbacks are also the place to advance peripherals that have to stay in
step with the CPU. The dummy accesses of the NMOS 6502 are passed on too. They matter if reading or writing
a register has side effects.

### void simak65_init(struct simak65_cpu *cpu)

Powers the CPU up: sets the registers, clears the cycle counter, releases the interrupt lines and performs
a reset. Call it once, before any other function. Only `bus` has to be set first, because the reset already uses it.

Afterwards `a`, `x` and `y` are 0, `sp` is `$fd`, the I and D flags are set and the other flags are clear. On the
real CPU these values, except the I flag, are random after power-up. D is set on purpose, to expose programs that
forget to execute `CLD`.

### void simak65_rst(struct simak65_cpu *cpu)

Resets a running CPU, which takes 7 cycles. As on the NMOS 6502, it sets the I flag, decreases `sp` by 3 and loads
`pc` from the vector at `$fffc`. The other registers and flags, D included, keep their values. A pending NMI is
dropped. The state of the IRQ and NMI lines is kept.

### void simak65_step(struct simak65_cpu *cpu)

Executes one instruction, or enters the handler of a waiting interrupt, which takes 7 cycles. To get the number of
cycles used, compare `cpu->cycles` before and after the call.

### void simak65_irq(struct simak65_cpu *cpu, int state)

Sets the IRQ line: non-zero `state` means active, 0 means released. The interrupt is taken by `simak65_step()` when
the line is active and the I flag is clear, and again after the handler returns if the line is still active. Release
the line when the program acknowledges the interrupt in the peripheral. If several peripherals share the line, pass
the logical OR of their requests.

As on the real CPU, a change of the I flag by `CLI`, `SEI` or `PLP` affects IRQ with a delay of
one instruction.

### void simak65_nmi(struct simak65_cpu *cpu, int state)

Sets the NMI line: non-zero `state` means active, 0 means released. A change from released to active requests one
interrupt, which is remembered even if the line is released before the next step. The line has to be released before
it can request another one. NMI ignores the I flag and goes before IRQ.

Both functions only set the line and don't use the bus, so they can be called from the bus callbacks.

## Limitations

- Undocumented opcodes are not supported. All of them, including those that halt the real CPU, are executed as
  a one-byte, two-cycle `nop`, with a warning on `stderr`.
- 65C02 instructions and behaviour are not simulated.
- Interrupts are checked only between `simak65_step()` calls. A request made during an instruction is taken
  at the next step, regardless of the cycle it came in.
- The register values after power-up are fixed (see `simak65_init()`), not random as on the real CPU.
- There are no RDY and SO inputs.

The library also prints a warning on `stderr` when the stack pointer or the program counter wraps around. This is
legal on the 6502, but usually means a bug in the simulated program. To build the library without warnings, use:

	make clean
	make DEBUG="-DNDEBUG -DLOG_LEVEL=1 -Wno-empty-body"

## Tests

| Command | What it does |
|---|---|
| `make test` | Corner cases, interrupts and Klaus Dormann's functional test, takes about a second |
| `make test-singlestep` | Compares every documented opcode with the NMOS 6502, cycle by cycle, downloads about 600 MB |

See [test/README.md](test/README.md) for details.

## Repository layout

- `include` - public API header,
- `src` - library sources and internal headers,
- `test` - tests.

## License

BSD 3-Clause, see [LICENSE](LICENSE).
