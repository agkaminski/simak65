/* SimAK65 bus access
 * Copyright A.K. 2026
 */

#ifndef SIMAK65_BUS_H_
#define SIMAK65_BUS_H_

#include "simak65.h"

static inline uint8_t bus_read(struct simak65_cpu *cpu, uint16_t address)
{
	++cpu->cycles;
	return cpu->bus.read(cpu->bus.ctx, address);
}

static inline void bus_write(struct simak65_cpu *cpu, uint16_t address, uint8_t byte)
{
	++cpu->cycles;
	cpu->bus.write(cpu->bus.ctx, address, byte);
}

#endif /* SIMAK65_BUS_H_ */
