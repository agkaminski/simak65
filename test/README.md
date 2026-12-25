# simak65 tests

The tests need `make`, `gcc`, `curl` and `sha256sum`. Run them from the root of the repository:

| Command | What it does |
|---|---|
| `make test` | `test-core` and `test-functional`, takes about a second |
| `make test-core` | Known corner cases, reset, IRQ and NMI (`core_test.c`) |
| `make test-functional` | [Klaus Dormann's functional test](https://github.com/Klaus2m5/6502_65C02_functional_tests): results and flags of all documented instructions |
| `make test-singlestep` | [SingleStepTests](https://github.com/SingleStepTests/65x02) for the NMOS 6502: 10000 random cases per opcode, compared with the exact bus activity |

Every command returns an error if any test fails.

Test data is not a part of this repository. It is downloaded on first use to `test/data`, at revisions
pinned in `test/Makefile`. The full SingleStepTests set takes about 600 MB of disk space.
`make clean` keeps the data, `make -C test distclean` removes it.

## SingleStepTests

All documented opcodes are tested by default. Choose specific ones with `OPCODES` (lowercase hex), add
`V=1` to see one failed case per opcode in detail:

	make test-singlestep OPCODES="6c b1" V=1

The table shows the number of failed cases in each category:

- `state` - registers, flags or memory after the instruction,
- `bus` - order, address, data or direction of the bus accesses, one access per cycle,
- `cycles` - value added to `cpu.cycles`.

Undocumented opcodes work too if listed in `OPCODES`, but simak65 executes them as a one-byte `nop`.

## Functional test

The program reports an error by jumping to itself. Look the reported address up in
`bin_files/6502_functional_test.lst` in the test's repository to see what failed.
