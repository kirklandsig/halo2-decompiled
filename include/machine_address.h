#ifndef MACHINE_ADDRESS_H
#define MACHINE_ADDRESS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* Machines are identified by comparing all six address bytes with memcmp. */
struct s_machine_address
{
	byte bytes[6];
};
CHECK_SIZE(s_machine_address, 0x6);

#endif
