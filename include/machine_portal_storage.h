/* The game state keeps one bit for each of up to 512 portals controlled by machines. */

#ifndef MACHINE_PORTAL_STORAGE_H
#define MACHINE_PORTAL_STORAGE_H

/* Subsystem 63 reserves the mask at startup. On each BSP load, machine_portals_initialize_for_bsp opens
   all portals before applying the initial closed flags. */
void machine_portals_initialize(void);

#endif
