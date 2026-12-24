#include "base_definitions.h"

// @flags /O2 /Gr

void machine_portals_clear_references(void);

// Clears portal ranges on all machines as the current structure BSP unloads.
// @retail 0x210e10
void machine_portals_dispose_from_bsp(void)
{
	machine_portals_clear_references();
}
