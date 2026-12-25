#ifndef MACHINE_ADDRESS_H
#define MACHINE_ADDRESS_H

#include "base_definitions.h"

/* Machines are identified by comparing all six address bytes with memcmp. */
struct s_machine_address
{
	byte bytes[6];
};
typedef char assert_machine_address_size[(sizeof(s_machine_address) == 0x6) ? 1 : -1];

#endif
