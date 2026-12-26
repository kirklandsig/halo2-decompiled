/* The relocation script moves units whose actors cannot activate back to squad starting locations. */

#ifndef AI_SQUAD_RELOCATION_H
#define AI_SQUAD_RELOCATION_H

/* For a squad or group, include former members waiting to rejoin. Move each unit to the nearest
   unused squad start, reusing starts once all are taken. Actors that can activate stay or rejoin.
   While AI is active the others wait on the unassigned list. Refresh orders for each squad that moved. */
void __fastcall ai_relocate_disabled_units(long ai_index);

#endif
