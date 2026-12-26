// @flags /O2 /Gr
/* When a structure BSP unloads, each machine drops its range of references to that
   structure's portals. The next structure supplies its own ranges. */

#include "machine_portal_cleanup.h"
#include "machine_portals.h"

// @retail 0x210e10
void machine_portals_dispose_from_bsp(void)
{
	machine_portals_clear_references();
}
