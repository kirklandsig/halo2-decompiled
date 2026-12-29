/* When a section of the map (BSP) loads, each machine gets the portals it controls.
   A portal is an opening between two regions of the level. */

#ifndef MACHINE_PORTALS_H
#define MACHINE_PORTALS_H

/* Set every bit in the open portal mask, assign the new BSP's portals to their machines and clear
   the bits for portals that start closed. */
void machine_portals_initialize_for_bsp(void);

/* Clears the portal references on every machine without changing which portals are open. */
void __fastcall machine_portals_clear_references(void);

#endif
