/* Tracks which breakable surfaces are intact and maps them to network slots in groups of 32.
   The host requests a network record called a simulation entity to share each group's state.
   A group counts as active even if the host fails to create its entity.
   The level structure and each placed copy of geometry (an instance) have their own surface numbers.
   A set bit in the game state means intact. A set bit in a network group means broken. */

#ifndef BREAKABLE_SURFACE_GROUPS_H
#define BREAKABLE_SURFACE_GROUPS_H

#include "base_definitions.h"

struct s_bsp3d;

/* The loaded section's collision tree. In s_collision_bsp_surface_view (structure_geometry.h),
   bit 3 of flags marks a breakable surface and breakable_index selects its intact bit. */
extern s_bsp3d *g_structure_collision_bsp;

/* Clears the group identifiers and active group count. Except on distributed clients,
   calls simulation_entity_delete for each identifier in use. That call checks the simulation
   state and local ownership before queuing deletion. */
void __fastcall breakable_surface_release_groups(void);

/* Rebuilds the groups for a new structure BSP, one section of the level.
   Only distributed games need them. */
void breakable_surface_initialize_for_bsp(void);

/* Releases the groups and clears both slot maps on BSP unload. These map surfaces to slots
   and slots back to surfaces. Keeps the assigned slot count. */
void breakable_surface_dispose_from_bsp(void);

/* Returns true if surface_index names an existing breakable collision surface whose intact bit
   number is breakable_index. instance_index selects a placed copy of the geometry, or NONE for
   the structure itself. */
bool __fastcall breakable_surface_matches_index(long instance_index, long surface_index, long breakable_index);

/* Returns the intact bits in the loaded structure's game state. NONE selects the structure's
   256 bits. An instance has eight bits of its own. */
byte *__fastcall breakable_surface_intact_mask(long instance_index);

/* Returns true if the intact bit is set or the bit number is NONE (-1).
   Rendering maps 255 to NONE. Bit 255 itself can belong to a later instance.
   Both versions test that bit if it falls within the table.
   Beyond the table, the PC assumes intact and the console still reads the bit. */
long __fastcall breakable_surface_is_intact(long instance_index, long bit);

/* Returns the identifier of the simulation entity for the group that holds this surface, or NONE if
   the group has none. An instance_index of NONE selects the structure itself. While a client builds
   its groups, the group number stands in for the identifier.
   An unmapped surface or breakable_index of NONE gives the identifier of group 7. Its slot number is
   the byte 0xff, whose unsigned value of 255 differs from NONE (-1) and falls in that group. */
long __fastcall breakable_surface_get_group_entity(long breakable_index, long instance_index);

/* Assigns network slots to the structure's breakable surfaces, then to instances by cluster.
   An instance can span several clusters, or regions of the level. The walk skips a surface
   if its group has an identifier. Once group 7 has one, even unmapped surfaces look assigned.
   If the host cannot create a group's entity, a surface encountered again can take another slot.
   The PC checks the 256-slot limit and each surface number against its owner's capacity.
   Clients clear the temporary identifiers and active group count but keep both slot maps
   and the assigned slot count. They receive the actual entity identifiers from the host. */
void __fastcall breakable_surface_build_groups();

#endif
