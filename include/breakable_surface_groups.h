/* Tracks which breakable surfaces are intact and maps them to network slots in groups of 32.
   The host shares the state of each group through a network record called a simulation entity.
   The level structure and each placed copy of geometry have their own surface numbers.
   A set bit in the game state means intact. A set bit in a network group means broken. */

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

/* Clears the group identifiers and the active group count. On machines other than clients,
   it also deletes the groups' simulation entities. */
void __fastcall breakable_surface_release_groups(void);

/* Rebuilds the groups for a new structure BSP, one section of the level.
   Only distributed games need them. */
void breakable_surface_initialize_for_bsp(void);

/* Releases the groups and clears their tables when the structure bsp is unloaded. */
void breakable_surface_dispose_from_bsp(void);

/* Returns true if surface_index names an existing breakable collision surface whose intact bit
   number is breakable_index. instance_index selects a placed copy of the geometry, or NONE for
   the structure itself. */
bool __fastcall breakable_surface_matches_index(long instance_index, long surface_index, long breakable_index);

/* Returns the intact bits in the loaded structure's game state. NONE selects the structure's
   256 bits. An instance has eight bits of its own. */
byte *__fastcall breakable_surface_intact_mask(long instance_index);

/* Returns true if the surface is still whole. A bit of NONE (-1) always counts as intact.
   A surface that cannot break carries 255 instead. The console tests bit 255, which can
   belong to a later instance. The PC counts a bit outside the table as intact. */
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
