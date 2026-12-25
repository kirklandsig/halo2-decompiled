/* When a structure BSP unloads, each machine drops its range of references to that structure's portals. */

#ifndef MACHINE_PORTAL_CLEANUP_H
#define MACHINE_PORTAL_CLEANUP_H

void machine_portals_dispose_from_bsp(void);

#endif
