/* Firing positions as actors use them: what a reference to one stands for, where to arrive at it, and which
   actor has claimed it. */

#ifndef FIRING_POSITION_OWNERSHIP_H
#define FIRING_POSITION_OWNERSHIP_H

#include "layout_checks.h"

enum { k_firing_position_perch_flag = 0x20 };

/* A scenario or dynamic firing position occupies 0x20 bytes. Flag 8 calls for a cluster lookup and
   0x10 marks potential edge cover. Flag 0x20 marks a perch and 0x40 allows standing. With neither,
   the position is in the air. Flag 0x80 makes it face straight up. */
struct s_firing_position_definition_view
{
	byte unknown00[0xe];
	word flags;
	short area_index;
	short cluster_index;
	long sector_index;
	byte unknown18[0x20 - 0x18];
};
CHECK_SIZE(s_firing_position_definition_view, 0x20);
CHECK_OFFSET(s_firing_position_definition_view, flags, 0xe);
CHECK_OFFSET(s_firing_position_definition_view, sector_index, 0x14);

s_firing_position_definition_view *firing_position_resolve_reference(s_reference reference);

/* A flying actor faces horizontally on a perch and uses the world up vector for a landing. */
bool firing_position_get_perch_target(s_reference reference, point3f *point, vector3f *vector);
bool firing_position_get_landing_target(s_reference reference, point3f *point, vector3f *facing);

/* Returns the actor's claim after the change. Switching to a different position records the old one
   in the history. other_actor_index identifies the owner to stop, or NONE. With set_movement_goal the actor
   sets a movement goal, using the path search in scratch if has_valid_search_path is set. */
s_reference actor_adopt_firing_position(long actor_index, s_reference reference, long other_actor_index, byte *scratch, bool has_valid_search_path, bool set_movement_goal);

/* Adds a new position to the four remembered ones. Passing false also clears an existing entry's mark. */
void actor_remember_firing_position(long actor_index, s_reference reference, bool is_marked);

struct s_reference;

bool __fastcall firing_position_is_in_history(long actor_index, s_reference reference);

/* Returns the actor that has claimed the position, or NONE. */
long __fastcall firing_position_lookup_claimant(s_reference reference);

bool __fastcall squad_has_firing_position(long actor_index, s_reference reference, bool exclude_default_areas);

/* Releases the actor's old position and records the new claim unless it is g_firing_position_none. */
void __stdcall actor_claim_firing_position(long actor_index, s_reference reference);

int __cdecl prop_tracking_compare_priority(void const *first, void const *second);

#endif
