/* A script command moves units whose actors cannot activate to squad starting locations. */

#ifndef AI_SQUAD_RELOCATION_H
#define AI_SQUAD_RELOCATION_H

/* Detach each disabled unit from its parent and move it to the nearest unused squad start.
   A unit is disabled if its actor cannot activate, because the unit's root (the outermost parent,
   or the unit itself) is removed from the world or outside the level structure.
   ai_index selects a squad or squad group. Other AI references do nothing.
   Include unassigned actors waiting to join a selected squad.
   Reuse starts once all are taken. Actors that can activate after the move stay or rejoin.
   While AI is active the others wait on the unassigned list.
   Refresh orders for each squad that moved. */
void __fastcall ai_relocate_disabled_units(long ai_index);

#endif
