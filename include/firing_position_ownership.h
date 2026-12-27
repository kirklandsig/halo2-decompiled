/* Firing positions are the places that actors, the AI's side of its characters, fight from. This header has the
   record of a position, its lookup by reference, its ownership, each actor's memory of four positions and a test
   of the areas that a squad may use. Only one actor can claim a position at a time. Taking a claim leaves the
   previous owner's movement goal alone. firing_position_arrival.cpp has the two functions for flying actors,
   which land at a position or perch there. */

#ifndef FIRING_POSITION_OWNERSHIP_H
#define FIRING_POSITION_OWNERSHIP_H

#include "base_definitions.h"
#include "path_point_positions.h"
#include "vector_magnitudes.h"
#include "layout_checks.h"

#define k_firing_position_perch_bit 5
#define k_firing_position_standing_bit 6
#define k_firing_position_perch_flag (1 << k_firing_position_perch_bit)
#define k_firing_position_standing_flag (1 << k_firing_position_standing_bit)
#define k_firing_position_perch_or_standing_mask (k_firing_position_perch_flag | k_firing_position_standing_flag)
#define k_firing_position_cover_flag 0x10
#define k_firing_position_faces_up_flag 0x80

struct s_reference;
union point3f;
union vector3f;

/* A position in a scenario zone or a dynamic set. Scoring uses its prefix as
   s_firing_position_source_record. The writer uses s_dynamic_firing_position for the point copy.
   With flag 8 set, scoring looks up the region of the level (cluster) just above the position instead of using
   the stored cluster_index. k_firing_position_cover_flag marks possible cover at an edge or object marker.
   k_firing_position_perch_flag marks a perch and k_firing_position_standing_flag allows standing. With neither, the
   position is in the air. k_firing_position_faces_up_flag makes it face straight up. */
struct s_firing_position_definition_view
{
	/* The flags occupy the last two bytes of the path point. Copy the point first. */
	union
	{
		s_path_node_position point;
		struct
		{
			point3f position;
			short binding_index; /* Object node the point follows, or NONE for world coordinates. */
			union
			{
				word flags;
				byte flags_low;
			};
		};
	};
	short area_index; /* NONE for dynamic positions */
	short cluster_index;
	long sector_index; /* NONE outside the pathfinding sectors */
	union
	{
		vector2f facing_angles;
		struct { real yaw, pitch; };
	};
};
CHECK_SIZE(s_firing_position_definition_view, 0x20);
CHECK_OFFSET(s_firing_position_definition_view, point, 0);
CHECK_OFFSET(s_firing_position_definition_view, binding_index, 0xc);
CHECK_OFFSET(s_firing_position_definition_view, facing_angles, 0x18);
CHECK_OFFSET(s_firing_position_definition_view, yaw, 0x18);
CHECK_OFFSET(s_firing_position_definition_view, area_index, 0x10);
CHECK_OFFSET(s_firing_position_definition_view, cluster_index, 0x12);
CHECK_OFFSET(s_firing_position_definition_view, flags, 0xe);
CHECK_OFFSET(s_firing_position_definition_view, sector_index, 0x14);

/* Returns the firing position that the reference names. The high bit of block_or_type
   (k_dynamic_firing_position_flag) selects a dynamic set, otherwise it is the index of a scenario zone. The caller
   must supply a valid zone or set index. Returns NULL for g_firing_position_none, an out-of-range entry or an
   inactive dynamic entry. */
s_firing_position_definition_view *firing_position_resolve_reference(s_reference reference);

/* Finds the perch target and returns true if it supplies both a world point and a horizontal unit facing.
   Returns false if the position is missing, the facing cannot be transformed or the direction has no
   usable horizontal component. The point may already be written when the facing fails. */
bool firing_position_get_perch_target(s_reference reference, point3f *point, vector3f *facing);

/* Writes the landing point and returns true if the firing position exists.
   The point is in world coordinates unless the supporting node is unavailable, in which case
   the stored coordinates are used. The optional alignment direction is world up. */
bool firing_position_get_landing_target(s_reference reference, point3f *point, vector3f *alignment_direction);

/* Claims a position for the actor, sets it as the movement goal if requested and returns the resulting claim.
   An empty reference asks the actor to stop, releases its claim and returns without touching the other actor.
   With a nonempty reference, the actor remembers its old position if it differs from the new one.
   If other_actor_index names an actor that still exists, the function asks that actor to stop
   and releases its claim even if the stop request fails.
   A requested movement goal can reuse the search in scratch. Failure to start it releases the claim. */
s_reference actor_adopt_firing_position(long actor_index, s_reference reference, long other_actor_index,
	byte *scratch, bool has_valid_search_path, bool set_movement_goal);

/* Adds a position to the four that the actor remembers. A new one replaces the oldest.
   When the actor switches to a different position, actor_adopt_firing_position asks to mark the old one.
   A new entry gets the requested mark. A repeat can clear the mark but cannot set it.
   An empty reference passed to actor_adopt_firing_position skips history. A switch records the old
   position even if the new movement goal fails. The history test counts either kind of entry.
   Ignores g_firing_position_none. */
void actor_remember_firing_position(long actor_index, s_reference reference, bool is_marked);

/* Tests whether the actor remembers the position, whether its entry is marked or not.
   Always returns false for g_firing_position_none. */
bool __fastcall firing_position_is_in_history(long actor_index, s_reference reference);

/* Returns the actor that has claimed the position, or NONE. */
long __fastcall firing_position_lookup_claimant(s_reference reference);

/* Tests whether the position lies in one of the actor's squad areas.
   Checks the squad's preferred areas, its search areas when in use and optionally its default areas.
   An order with no preferred areas includes defaults even when exclude_default_areas is true.
   Dynamic positions belong to no scenario area. */
bool __fastcall squad_has_firing_position(long actor_index, s_reference reference, bool exclude_default_areas);

/* Releases the actor's old position and claims the new one, or none for g_firing_position_none. Claiming one
   clears its previous owner's claim but leaves that actor's movement goal alone. */
void __stdcall actor_claim_firing_position(long actor_index, s_reference reference);

#endif
