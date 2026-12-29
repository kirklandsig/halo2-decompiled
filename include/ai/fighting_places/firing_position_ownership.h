/* Declares the record of a firing position and the functions that find, claim and remember one.
   Firing positions are places AI actors fight from. An actor controls one unit or a swarm of creatures.
   Swarm actors skip the firing position search.
   Each position has one owner at most.
   Actors remember four positions. Squad areas restrict which positions they can use.
   Start with actor_adopt_firing_position, which claims a position and can make it the movement goal.
   actor_claim_firing_position leaves the previous owner's movement goal alone.
   actor_adopt_firing_position can change it if given the owner's index.
   firing_position_arrival.cpp supplies landing and perch targets. */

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
#define k_firing_position_cluster_lookup_flag 8
#define k_firing_position_cover_flag 0x10
#define k_firing_position_faces_up_flag 0x80

struct s_reference;
union point3f;
union vector3f;

/* A position in a scenario zone or a dynamic set created around an object. Scoring uses its prefix as
   s_firing_position_source_record. The writer uses s_dynamic_firing_position for the point copy.
   With k_firing_position_cluster_lookup_flag set, scoring looks up the level region (cluster)
   just above the firing position for the actor's view or just above the predicted aim origin
   for the view toward the target.
   k_firing_position_cover_flag marks possible cover at an edge or object marker.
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
			short binding_index; /* Index into g_path_node_bindings for the object and node. NONE means world coordinates. */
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

/* Claims a position, optionally sets the movement goal and returns the resulting claim.
   An empty reference asks only this actor to hold and releases its claim without recording it.
   Otherwise a switch records the old position. Any live actor named by other_actor_index
   gets a hold request and loses its claim, even on failure or if it owns another position.
   For either actor moving in forward flight, a hold requests a pass through its current point.
   A nearby existing point goal can keep its old movement options.
   With has_reusable_path_data set, scratch supplies a ground search or a fresh search
   initialized with cached flight points after selection.
   Failure to start the requested goal releases the claim. */
s_reference actor_adopt_firing_position(long actor_index, s_reference reference, long other_actor_index,
	byte *scratch, bool has_reusable_path_data, bool set_movement_goal);

/* Records a new position and its mark in the next of four slots, cycling back to the first.
   A repeat keeps its slot and can clear its mark but cannot set it. No code reads the mark.
   Ignores g_firing_position_none.
   When switching positions, actor_adopt_firing_position asks to mark the old one even if the new goal fails. */
void actor_remember_firing_position(long actor_index, s_reference reference, bool is_marked);

/* Tests whether the actor remembers the position, whether its entry is marked or not.
   Always returns false for g_firing_position_none. */
bool __fastcall firing_position_is_in_history(long actor_index, s_reference reference);

/* Returns the actor that has claimed the position, or NONE. */
long __fastcall firing_position_lookup_claimant(s_reference reference);

/* Tests whether the position lies in a squad area matching the actor's vehicle use.
   The search follows any orders that borrow areas from other squads. For the squad
   it reaches, it uses target areas if there is a target, otherwise the active order list
   or, without an order, the starting zone. Without an order, a missing or empty starting zone
   ends the search even if the squad has a target. Only the order list filters by type.
   It includes preferred areas, search areas if the actor uses them, and defaults unless
   excluded. Defaults always count if the active list has no preferred areas.
   Dynamic positions have no scenario area. */
bool __fastcall squad_has_firing_position(long actor_index, s_reference reference, bool exclude_default_areas);

/* Releases the actor's old position and claims the new one, or none for g_firing_position_none. Claiming one
   clears its previous owner's claim but leaves that actor's movement goal alone. */
void __stdcall actor_claim_firing_position(long actor_index, s_reference reference);

#endif
