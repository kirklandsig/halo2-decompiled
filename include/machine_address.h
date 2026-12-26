#ifndef MACHINE_ADDRESS_H
#define MACHINE_ADDRESS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The hardware address of a machine, which tells it from every other. It stays the same when the machine's network
   address changes. */
struct s_machine_address
{
	byte bytes[6];
};
CHECK_SIZE(s_machine_address, 0x6);

#endif
