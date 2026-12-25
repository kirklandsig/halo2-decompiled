/* Which breakable surfaces are still whole, and how a network game shares that. */

#ifndef BREAKABLE_SURFACE_GROUPS_H
#define BREAKABLE_SURFACE_GROUPS_H

#include "base_definitions.h"

struct s_collision_surface_list;

/* Deletes the entities of the groups, except in game mode 4 (a client), and forgets them. */
void __fastcall breakable_surface_release_groups(void);

/* Builds the groups again for a new structure bsp. Only game modes 4 and 5, a client and a host, have
   groups. */
void breakable_surface_initialize_for_bsp(void);

/* Releases the groups and clears their tables when the structure bsp is unloaded. */
void breakable_surface_dispose_from_bsp(void);

/* Checks that a collision surface exists, is breakable and carries the given number. owner_index is the
   instance, or NONE for the structure itself. */
bool __fastcall breakable_surface_has_slot(long owner_index, long entry_index, long slot);

/* Returns the bits of the surfaces that are still whole, for the structure (NONE) or one of its instances. */
byte *__fastcall breakable_surface_intact_mask(long index);

/* Tells whether a surface is still whole. bit is the number of the surface; for NONE the answer is always
   yes. */
long __fastcall breakable_surface_is_intact(long index, long bit);

/* Looks up the group entity for surface number a in instance b (NONE for the structure). */
long __fastcall breakable_surface_get_group_entity(long a, long b);

/* Numbers the structure's breakable surfaces first, then those of its instances by cluster. */
void __fastcall breakable_surface_build_groups();

extern s_collision_surface_list *g_structure_collision_bsp;

#endif
