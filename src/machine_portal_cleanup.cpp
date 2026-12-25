// @flags /O2 /Gr
/* When a structure BSP unloads, each machine drops its range of references to that
   structure's portals. The next structure supplies its own ranges. */

#include "base_definitions.h"
#include "machine_portal_cleanup.h"
#include "vocalization_selection.h"

// @retail 0x210e10
void machine_portals_dispose_from_bsp(void)
{
	machine_portals_clear_references();
}
