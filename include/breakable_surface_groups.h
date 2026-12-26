/* Which breakable surfaces are still whole, and how a network game shares that. */

#ifndef BREAKABLE_SURFACE_GROUPS_H
#define BREAKABLE_SURFACE_GROUPS_H

#include "base_definitions.h"

struct s_collision_surface_list;

extern s_collision_surface_list *g_structure_collision_bsp;

/* Deletes the entities of the groups, except on a client, and forgets them. */
void __fastcall breakable_surface_release_groups(void);

/* Builds the groups again for a new structure bsp. Only distributed games need them. */
void breakable_surface_initialize_for_bsp(void);

/* Releases the groups and clears their tables when the structure bsp is unloaded. */
void breakable_surface_dispose_from_bsp(void);

/* Checks that a collision surface exists, is breakable and carries the given number. instance_index is the
   instance, or NONE for the structure itself. */
bool __fastcall breakable_surface_has_slot(long instance_index, long surface_index, long breakable_index);

/* Returns the bits of the surfaces that are still whole, for the structure (NONE) or one of its instances. */
byte *__fastcall breakable_surface_intact_mask(long instance_index);

/* Tells whether a surface is still whole. A bit of NONE always counts as intact. */
long __fastcall breakable_surface_is_intact(long instance_index, long bit);

/* Returns the group entity for an assigned breakable surface, or NONE before the group has an entity. */
long __fastcall breakable_surface_get_group_entity(long breakable_index, long instance_index);

/* Groups up to 32 slots per entity, numbering structure surfaces first and then instances by cluster.
   A client waits for the host to supply entity identifiers. */
void __fastcall breakable_surface_build_groups();

#endif
