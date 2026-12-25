/* SimAK65 addresing mode
 * Copyright A.K. 2018, 2023, 2026
 */

#ifndef SIMAK65_ADDRMODE_H_
#define SIMAK65_ADDRMODE_H_

#include "types.h"
#include "decoder.h"
#include "simak65.h"

enum argtype { arg_none, arg_byte, arg_addr };

u8 addrmode_nextpc(struct simak65_cpu *cpu);

enum argtype addrmode_getArgs(struct simak65_cpu *cpu, u8 *args, const struct opinfo *op);

#endif /* SIMAK65_ADDRMODE_H_ */

