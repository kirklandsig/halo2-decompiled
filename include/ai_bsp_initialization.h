/* What the ai does when another structure bsp is loaded: which squads and actors take part in it, and the
   start of its pathfinding bindings and flocks. */

#ifndef AI_BSP_INITIALIZATION_H
#define AI_BSP_INITIALIZATION_H

/* Binds eligible squads to the loaded BSP and suspends active squads. */
void ai_reassign_squads_and_flocks();

#endif
