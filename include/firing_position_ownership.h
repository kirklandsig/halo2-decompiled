/* How actors claim and remember firing positions, choose a landing or perch, and rank props for tracking. */

#ifndef FIRING_POSITION_OWNERSHIP_H
#define FIRING_POSITION_OWNERSHIP_H

#include "base_definitions.h"
#include "layout_checks.h"

enum { k_firing_position_perch_flag = 0x20 };

struct s_reference;
union point3f;
union vector3f;

/* A position in a scenario zone or a dynamic set. Flag 8 calls for a cluster lookup and
   0x10 marks possible cover at an edge or an object marker. Flag 0x20 marks a perch and 0x40 allows standing.
   With neither, the position is in the air. Flag 0x80 makes it face straight up. */
struct s_firing_position_definition_view
{
	byte position_and_output_index[0xe];
	word flags;
	short area_index;
	short cluster_index;
	long sector_index; /* NONE outside the pathfinding sectors */
	byte yaw_and_pitch[0x20 - 0x18];
};
CHECK_SIZE(s_firing_position_definition_view, 0x20);
CHECK_OFFSET(s_firing_position_definition_view, flags, 0xe);
CHECK_OFFSET(s_firing_position_definition_view, sector_index, 0x14);

/* The high bit of block_or_type selects a dynamic set. The caller must supply a valid zone or set
   index. Returns NULL for g_firing_position_none, an out-of-range entry or an inactive dynamic entry. */
s_firing_position_definition_view *firing_position_resolve_reference(s_reference reference);

/* Writes the world point and horizontal unit facing. Fails for a missing position, a failed
   transform of the facing or a direction with no usable horizontal component. */
bool firing_position_get_perch_target(s_reference reference, point3f *point, vector3f *facing);

/* Returns false only for a missing position. Writes the world point, falling back to the stored
   coordinates if the supporting node is unavailable. The optional alignment direction is world up. */
bool firing_position_get_landing_target(s_reference reference, point3f *point, vector3f *alignment_direction);

/* Returns the resulting claim. An empty reference stops the actor and releases its claim.
   Otherwise remembers a different old position and stops other_actor_index if supplied and still present.
   A requested movement goal can reuse the search in scratch. Failure to start it releases the claim. */
s_reference actor_adopt_firing_position(long actor_index, s_reference reference, long other_actor_index,
	byte *scratch, bool has_valid_search_path, bool set_movement_goal);

/* A new position replaces the oldest of four. An existing mark can only be cleared.
   Ignores g_firing_position_none. */
void actor_remember_firing_position(long actor_index, s_reference reference, bool is_marked);

/* Counts both marked and unmarked entries. Always returns false for g_firing_position_none. */
bool __fastcall firing_position_is_in_history(long actor_index, s_reference reference);

/* Returns the actor that has claimed the position, or NONE. */
long __fastcall firing_position_lookup_claimant(s_reference reference);

/* Checks the squad's preferred areas, its search areas when in use and optionally its default areas.
   An order with no preferred areas includes defaults even when exclude_default_areas is true.
   Dynamic positions belong to no scenario area. */
bool __fastcall squad_has_firing_position(long actor_index, s_reference reference, bool exclude_default_areas);

/* Releases the old position. Claiming a new one clears its previous owner's claim but leaves
   that actor's movement goal alone. */
void __stdcall actor_claim_firing_position(long actor_index, s_reference reference);

/* Sorts tracking candidates by descending priority. Returns -1 even for equal priorities. */
int __cdecl prop_tracking_compare_priority(void const *first, void const *second);

#endif
