/* The relocation script moves units whose actors cannot activate back to squad starting locations. */

#ifndef AI_SQUAD_RELOCATION_H
#define AI_SQUAD_RELOCATION_H

/* Each unit moves to the nearest unused start in its squad. Once all starts are taken, they can be used
   again. Actors that can activate after the move rejoin or stay in the squad. The others wait on the
   unassigned list. */
void __fastcall ai_relocate_disabled_units(long ai_index);

#endif
