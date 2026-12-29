/* The game uses a console's Ethernet address to follow its players from the lobby into the game. */

#ifndef MACHINE_ADDRESS_H
#define MACHINE_ADDRESS_H

#include "base_definitions.h"
#include "layout_checks.h"

enum { k_machine_address_bytes = 6 };

/* Session members and players share the six Ethernet address bytes. In game options the address
   is zero for a player who left. A game set up with local players also uses zero for its machine. */
struct s_machine_address
{
	byte bytes[k_machine_address_bytes];
};
CHECK_SIZE(s_machine_address, 0x6);

#endif
