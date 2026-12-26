/* When a structure BSP loads, actors can leave or rejoin squads and paths and flocks move to the new BSP. */

#ifndef AI_BSP_INITIALIZATION_H
#define AI_BSP_INITIALIZATION_H

/* While AI is active, bind eligible squads and suspend active ones. Actors without a valid
   location remember their old squad. Check for returning members before rebuilding path bindings
   and creating flocks. */
void ai_reassign_squads_and_flocks();

#endif
