/* The game keeps a bit for each intact surface. Each network group sends a bit for each broken surface. */

#ifndef BREAKABLE_SURFACE_GROUPS_H
#define BREAKABLE_SURFACE_GROUPS_H

#include "base_definitions.h"

struct s_collision_surface_list;

extern s_collision_surface_list *g_structure_collision_bsp;

/* A collision surface of the level. Bit 3 of flags marks a breakable one, and bit is its place in the mask of
   intact surfaces. */
struct s_surface_flags
{
	byte unknown00[4];
	byte flags;
	byte bit;
	byte unknown06[2];
};

/* Deletes the entities of the groups, except on a client, and forgets them. */
void __fastcall breakable_surface_release_groups(void);

/* Builds the groups again for a new structure bsp. Only distributed games need them. */
void breakable_surface_initialize_for_bsp(void);

/* Releases the groups and clears their tables when the structure bsp is unloaded. */
void breakable_surface_dispose_from_bsp(void);

/* Checks that a collision surface exists, is breakable and carries the given number. instance_index is the
   instance, or NONE for the structure itself. */
bool __fastcall breakable_surface_matches_index(long instance_index, long surface_index, long breakable_index);

#if GAME_BUILD
/* Tells whether the instance tables have a place for a surface. The structure itself (NONE) always passes. A number
   above 7 can pass too and then names a bit of a later instance. A surface without a place counts as whole and never
   breaks. */
bool breakable_surface_has_place(long instance_index, long breakable_index);
#endif

/* Returns the intact bits in the loaded structure's game state. NONE selects the structure's
   256 bits. An instance has eight bits of its own. */
byte *__fastcall breakable_surface_intact_mask(long instance_index);

/* Tells whether a surface is still whole. A bit of NONE always counts as intact. */
long __fastcall breakable_surface_is_intact(long instance_index, long bit);

/* Returns the group's entity identifier, or NONE if the group has none. An unmapped surface or
   breakable_index NONE selects group 7 because the unsigned slot byte is 0xff. */
long __fastcall breakable_surface_get_group_entity(long breakable_index, long instance_index);

/* Assigns network slots to the breakable surfaces of the loaded structure BSP.
   Numbers the surfaces of the structure first, then visits its instances one cluster at a time.
   A cluster is a region of the level. An instance can belong to several clusters.
   The host requests one entity for each group of up to 32 surfaces. A group can have slots even if
   creation fails. A client waits for the host to supply entity identifiers. */
void __fastcall breakable_surface_build_groups();

#endif
