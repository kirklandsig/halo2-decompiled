// @flags /O2 /arch:SSE /Gr
/* The rules by which an actor chooses among firing positions. Each rule adds to the score of the candidates
   or flags those that break it, and applies to some types of search only. The first table of rules runs over
   all candidates. The second, with the rules that need to know what can be seen from a position, runs over
   the best candidates one by one. */

#include "base_definitions.h"
#include "firing_position_scoring.h"
#include "globals.h"
#include "data_array.h"
#include "slot_handler.h"
#include "firing_position_ownership.h"
#include "object_surface_lighting.h"
#include "unit_weapon_views.h"
#include "actor_shared_records.h"
#include "normalize3d.h"
#include "structure_cluster_visibility.h"

#define MAX(a, b) ((a) > (b) ? (a) : (b))

typedef bool (__stdcall *firing_position_evaluate_proc)(long, s_firing_position_search_context *, s_firing_position_candidate *);
typedef void (__stdcall *firing_position_pre_evaluate_proc)(long, s_firing_position_search_context *, short, s_firing_position_candidate *);

/* A rule for all candidates. flags has a bit for each type of search that it applies to. */
struct firing_position_pre_evaluator
{
	short flags;
	firing_position_pre_evaluate_proc proc;
};

/* Each rule returns whether the candidate remains valid. Without a candidate it adds its maximum bonus
   to remaining_score_bonus or returns false to prevent an early stop. */
struct firing_position_post_evaluator
{
	short flags;
	firing_position_evaluate_proc proc;
};

s_firing_position_candidate *g_firing_position_candidate_table;
extern firing_position_pre_evaluator g_firing_position_pre_evaluator_table[12];
extern firing_position_post_evaluator g_firing_position_post_evaluator_table[];

void __stdcall firing_position_apply_common_scores(long actor_index, s_firing_position_search_context *context, short count, s_firing_position_candidate *positions);
void __stdcall firing_position_score_weapon_range(long actor_index, s_firing_position_search_context *context, short count, s_firing_position_candidate *positions);
void __stdcall firing_position_score_squad_spacing(long actor_index, s_firing_position_search_context *context, short count, s_firing_position_candidate *positions);
void __stdcall firing_position_score_cover_edges(long actor_index, s_firing_position_search_context *context, short count, s_firing_position_candidate *positions);
bool __stdcall firing_position_score_access(long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *position);

/* The fields of an actor that the rules read. predicted_hazard_position is where the hazard will be in 1.5
   seconds, and hazard_midpoint lies halfway to it. */
struct s_actor_firing_view
{
	byte unknown000[0x18];
	long unit_index;
	byte unknown01c[0x24 - 0x1c];
	short team;
	byte unknown026[0x30 - 0x26];
	long squad_index;
	byte unknown034[0x54 - 0x34];
	long character_index;
	byte unknown058[0x238 - 0x58];
	point3f position;
	byte unknown244[0x26c - 0x244];
	long vehicle_index;
	byte unknown270[0x36c - 0x270];
	real hazard_radius;
	point3f hazard_position;
	byte unknown37c[0x388 - 0x37c];
	point3f predicted_hazard_position;
	real hazard_distance;
	real hazard_midpoint_distance_squared;
	real hazard_bounds_radius;
	point3f hazard_midpoint;
	byte unknown3ac[0x888 - 0x3ac];
};

bool prop_search_has_visited_area(long index, short unknown0, short unknown2);
bool firing_position_is_in_history(long actor_index, s_reference reference);
void *actor_get_character_variant(long actor_index);
void *actor_get_current_weapon_settings(long actor_index);
short ai_rate_firing_line_proximity(point3f const *point, vector3f const *direction, point3f const *position, real *distance, vector3f *unknown);
void actor_follow_squared_distances(long actor_index, long object_index, real *distance_squared, real *maximum_distance_squared);

/* In g_squads, zone_index selects the squad's orders in the scenario. */
struct s_squad_firing_view
{
	byte unknown00[0x2a];
	short zone_index;
	byte unknown2c[0x80 - 0x2c];
	long leader_index;
	byte unknown84[0x98 - 0x84];
};

/* The orders of a squad, in the scenario. Flag 0x10 makes the squad follow its leader, as does 0x20 when
   there is a linked squad. */
struct s_firing_zone_view
{
	byte unknown00[0x24];
	dword flags;
	byte unknown28[0x4e - 0x28];
	short linked_squad_index;
	byte unknown50[0x7c - 0x50];
};

struct s_scenario_zone_view
{
	byte unknown000[0x244];
	s_firing_zone_view *zones;
};

struct s_unit_team_view
{
	byte unknown000[0x138];
	short team;
};

/* The movement settings of a character. Flag 4 makes it stay near allies. */
struct s_character_cover
{
	dword flags;
};

struct s_character_cover_view
{
	byte unknown00[8];
	long parent_tag_index;
	byte unknown0c[0x5c - 0xc];
	long cover_count;
	s_character_cover *cover;
};

extern s_record_pool *g_squads;

/* Mask 0x08 in the second byte of flags_and_surface_index marks an edge that can give cover. */
struct s_pathfinding_face_view
{
	byte unknown0[5];
	byte flags;
	byte unknown6[0x10 - 0x6];
};

struct s_pathfinding_faces_view
{
	byte unknown00[0xc];
	s_pathfinding_face_view *faces;
};

/* A cover marker: where a position of a dynamic set has its cover (cover_markers of the search). */
struct s_firing_cover_view
{
	byte unknown00[0x54];
	vector3f normal;
	point3f point;
	byte unknown6c[0x70 - 0x6c];
};

bool firing_position_find_cover_corner(long index, s_pathfinding_data *pathfinding, s_firing_position_source_record *definition, vector3f const *direction,
	point3f *point, vector3f *normal, char *side);
long pathfinding_get_current_block(void);

struct s_unit_actor_view
{
	byte unknown000[0x12c];
	long actor_index;
};

/* What actor_get_character_variant returns. weapon_range_override is 0 or the number of a range setting plus
   1, and takes the place of default_index. */
struct s_firing_style_view
{
	byte unknown00[0x24];
	short default_index;
	byte unknown26[0x31 - 0x26];
	char weapon_range_override;
};

real point_to_segment_distance_squared(point3f const *b, point3f const *a, vector3f const *d);
real segment_to_segment_distance_squared(point3f const *a, vector3f const *da, point3f const *b, vector3f const *db);
point3f *object_get_world_position(long object_index, point3f *result);
bool firing_position_has_flight_access(byte *unknown, long target_index, s_firing_position_source_record *definition, s_reference reference, long *unknown6a0);

// Hashes a reference for g_firing_position_owners: four times its low byte, which fits the 0x400 buckets.
// @retail 0x25dd20
long __stdcall firing_position_hash_owner_key(long key)
{
	return (key & 0xff) << 2;
}

// @retail 0x25dd30
bool __stdcall firing_position_is_same_key(long a, long b)
{
	return a == b;
}

// Flags remembered positions. Hazard checks also flag unsafe approaches. Avoiding the spheres earns
// up to 10 points. Preferred flags and areas favored on foot can each add 4, and the preferred position
// adds 10. Searches that favor forward movement also score the direction of approach.
// @retail 0x25dd50
void __stdcall firing_position_apply_common_scores(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	s_actor_firing_view *actor = (s_actor_firing_view *)actor_get(actor_index);

	for (short position_index = 0; position_index < count; position_index++)
	{
		s_firing_position_candidate *position = &positions[position_index];

		if (!position->is_valid)
		{
			continue;
		}

		if (firing_position_is_in_history(actor_index, position->reference))
		{
			position->is_flagged = true;
			if (!context->allows_flagged_positions)
			{
				position->is_valid = false;
				continue;
			}
		}

		if (context->checks_hazards)
		{
			vector3f segment;
			vector3f offset;
			real reach;

			vector3d_from_points3d(&actor->hazard_position, &actor->predicted_hazard_position, &segment);
			vector3d_from_points3d(&actor->hazard_midpoint, &position->position, &offset);
			reach = actor->hazard_bounds_radius + 2.5f;
			// Only points inside this bound earn a clearance bonus. It rises to 20 at 2.5 units
			// outside the hazard radius. Points inside the hazard are flagged.
			if (length_sq3f(&offset) < reach * reach)
			{
				real distance;

				if ((real)sqrt(length_sq3f(&segment)) > 0.f)
				{
					distance = point_to_segment_distance_squared(&position->position, &actor->hazard_position, &segment);
				}
				else
				{
					vector3f delta;

					vector3d_from_points3d(&position->position, &actor->hazard_position, &delta);
					// The original compares plain distance with squared radii for a stationary hazard.
					distance = (real)sqrt(length_sq3f(&delta));
				}

				real bonus = 0.f;
				if (actor->hazard_radius * actor->hazard_radius > distance)
				{
					position->is_flagged = true;
					if (!context->allows_flagged_positions)
					{
						position->is_valid = false;
						continue;
					}
				}
				else if ((actor->hazard_radius + 2.5f) * (actor->hazard_radius + 2.5f) > distance)
				{
					bonus = ((real)sqrt(distance) - actor->hazard_radius) * 8.f;
				}
				else
				{
					bonus = 20.f;
				}
				position->score += bonus;
			}

			// If the actor is nearby but clear, flag an initial 3-unit move into the hazard's path.
			reach = actor->hazard_bounds_radius + 3.f;
			if (reach * reach > actor->hazard_midpoint_distance_squared && actor->hazard_distance > actor->hazard_radius)
			{
				real radius = actor->hazard_radius;

				if (point_to_segment_distance_squared(&actor->position, &actor->hazard_position, &segment) > radius * radius)
				{
					vector3f movement;

					vector3f_scale(&position->initial_travel_direction, 3.f, &movement);
					if (length_sq3f(&movement) > 0.0001f)
					{
						real movement_radius = actor->hazard_radius;

						if (segment_to_segment_distance_squared(&actor->position, &movement, &actor->hazard_position, &segment) <
							movement_radius * movement_radius)
						{
							position->is_flagged = true;
							if (!context->allows_flagged_positions)
							{
								position->is_valid = false;
								continue;
							}
						}
					}
				}
			}
		}

		if (context->sphere_count > 0)
		{
			real nearest = 1.f;

			for (short j = 0; j < context->sphere_count; j++)
			{
				real ratio = 3.4028235e38f;
				vector3f delta;

				vector3d_from_points3d(&position->position, &context->spheres[j].center, &delta);
				if (context->spheres[j].radius > 0.0)
				{
					ratio = length_sq3f(&delta) / (context->spheres[j].radius * context->spheres[j].radius);
				}
				if (nearest > ratio)
				{
					nearest = ratio;
				}
			}

			real bonus = 10.f;
			if (1.f > nearest)
			{
				bonus = (real)sqrt(nearest) * 10.f;
			}
			position->score += bonus;
		}
	}
	for (short position_index_1 = 0; position_index_1 < count; position_index_1++)
	{
		s_firing_position_candidate *position = &positions[position_index_1];

		if (position->is_valid)
		{
			// Every usage flag must be preferred. A position with no flags also qualifies.
			if (context->scores_position_flags &&
				(context->preferred_flags & position->definition->usage_flags) == position->definition->usage_flags)
			{
				position->score += 4.f;
			}
			if (position->has_on_foot_bonus && actor->vehicle_index == NONE)
			{
				position->score += 4.f;
			}
		}
	}

	if (context->favors_forward_movement)
	{
		s_slot_object_view *object;

		if (actor->vehicle_index != NONE)
		{
			object = object_get(actor->vehicle_index);
		}
		else
		{
			object = object_get(actor->unit_index);
		}

		point3f origin;

		object_get_world_position(actor->unit_index, &origin);
		for (short position_index_2 = 0; position_index_2 < count; position_index_2++)
		{
			s_firing_position_candidate *position = &positions[position_index_2];

			if (position->is_valid)
			{
				vector3f delta;
				real distance_squared;

				vector3d_from_points3d(&origin, &position->position, &delta);
				distance_squared = delta.j * delta.j + delta.k * delta.k + delta.i * delta.i;
				// Within 30 units, straight ahead earns the full forward_score_weight or 10 by default.
				// Within 8 units, a turn over 45 degrees is flagged if the unit or vehicle moves faster
				// than 2.5 units per second or the search requires a forward approach.
				if (!(fabs(distance_squared) < 0.0001f) && 900.f > distance_squared)
				{
					real cosine = dot3f(&delta, &object->forward) / (real)sqrt(distance_squared);

					if ((context->requires_forward_approach ||
						object->velocity.j * object->velocity.j + object->velocity.k * object->velocity.k +
						object->velocity.i * object->velocity.i > 6.25f) &&
						64.f > distance_squared && cosine < 0.70710677f)
					{
						position->is_flagged = true;
						if (!context->allows_flagged_positions)
						{
							position->is_valid = false;
							continue;
						}
					}

					real scale = context->forward_score_weight > 0.f ? context->forward_score_weight * 0.5f : 5.f;
					real bonus = scale;

					if (0.f > cosine)
					{
						bonus = scale - scale * cosine * -1.f;
					}
					else if (cosine > 0.8660254f)
					{
						bonus = ((cosine - 0.8660254f) * 7.4641008f + 1.f) * scale;
					}
					position->score += bonus;
				}
			}
		}
	}

	if (context->has_preferred_position)
	{
		for (short position_index_3 = 0; count > position_index_3; position_index_3++)
		{
			s_firing_position_candidate *position = &positions[position_index_3];

			if (*(long *)&position->reference == context->preferred_reference && position->is_valid)
			{
				position->score += 10.f;
			}
		}
	}
}

/* A dynamic position needs a marker whose normal points less than 45 degrees away from the direction
   from the target to the position. Converts the marker to the position's local coordinates. */
static __forceinline bool firing_position_cover_side(s_firing_position_search_context *context, s_firing_position_candidate *position,
	point3f *point, vector3f *normal, char *side)
{
	s_firing_cover_view *covers = (s_firing_cover_view *)context->cover_markers;

	if (!covers)
	{
		return false;
	}

	short cover_index = position->reference.entry_index;

	*normal = covers[cover_index].normal;
	if (dot3f(&position->direct_target_direction, normal) > 0.70710677f)
	{
		if (!path_node_point_from_world(position->definition->output_index, &covers[cover_index].point, point) ||
			!path_node_vector_from_world(position->definition->output_index, normal, normal))
		{
			return false;
		}
		*side = (char)position->cover_side;
		return true;
	}
	else
	{
		position->cover_side = 0;
		return false;
	}
}

// Adds 4 for a usable cover marker or corner. For scenario positions the 0.35-unit trace toward the
// target must hit a cover edge. In combat and inspection with a target, the visibility test then uses
// a point 0.15 units back from the corner and 0.25 units past it. Dynamic markers leave the point alone.
// @retail 0x25e430
void __stdcall firing_position_score_cover_edges(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	if (!context->uses_direct_target_direction)
	{
		return;
	}

	for (short i = 0; i < count; i++)
	{
		s_firing_position_candidate *position = &positions[i];
		point3f point;
		vector3f normal;
		char side;

		if (!position->is_valid || !(position->definition->flags & 0x10))
		{
			continue;
		}

		if (!(position->reference.block_or_type & 0x8000))
		{
			s_pathfinding_data *pathfinding = (s_pathfinding_data *)pathfinding_get_current_block();
			vector3f direction;
			s_path_trace_result trace;

			if (!pathfinding)
			{
				continue;
			}

			direction.i = position->direct_target_direction.i * -1.f;
			direction.j = position->direct_target_direction.j * -1.f;
			direction.k = position->direct_target_direction.k * -1.f;
			if (!path_trace_sectors(position->definition->sector_index, (point3f *)position->definition, &trace, pathfinding,
					(point3f *)position->definition, NONE, &direction, 0.35f, 0) ||
				!*(bool *)&trace.blocked || *(long *)&trace.sector_and_edge_indices[4] == 0xffff ||
				!(((s_pathfinding_faces_view *)pathfinding)->faces[*(long *)&trace.sector_and_edge_indices[4]].flags & 8))
			{
				continue;
			}

			s_firing_position_source_record *definition = position->definition;

			if (!firing_position_find_cover_corner(*(long *)&trace.sector_and_edge_indices[4], pathfinding, definition, &direction, &point, &normal, &side))
			{
				continue;
			}
		}
		else if (!firing_position_cover_side(context, position, &point, &normal, &side))
		{
			continue;
		}

		if (!side)
		{
			continue;
		}

		position->cover_side = side;
		position->cover_point = point;
		position->cover_normal = normal;
		position->score += 4.f;
		if (!(position->reference.block_or_type & 0x8000) && context->has_point &&
			(*(short *)context == 0 || *(short *)context == 3) && (side == 1 || side == 2))
		{
			point3f target;
			vector3f perpendicular;

			perpendicular.i = 0.f - normal.j;
			perpendicular.j = normal.i;
			perpendicular.k = 0.f;
			target.x = point.x - normal.i * 0.15f;
			target.y = point.y - normal.j * 0.15f;
			target.z = point.z - normal.k * 0.15f;
			switch (side)
			{
			case 1:
				target.x -= perpendicular.i * 0.25f;
				target.y -= perpendicular.j * 0.25f;
				target.z -= perpendicular.k * 0.25f;
				break;
			case 2:
				target.x += (perpendicular.i * 0.25f);
				target.y += perpendicular.j * 0.25f;
				target.z += perpendicular.k * 0.25f;
				break;
			}
			path_node_point_to_world(position->definition->output_index, &target, &position->position);
		}
	}
}

// Both the path distance from the inspection point and the approach clearance must meet the minimum.
// Awards 20 within the preferred path distance, falling to zero over the next 20 units. A nonpositive
// preference gives the full bonus at any qualifying distance.
// @retail 0x25e780
void __stdcall firing_position_score_inspection_range(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	for (short i = 0; i < count; i++)
	{
		s_firing_position_candidate *position = &positions[i];

		if (position->is_valid &&
			!((real)context->minimum_inspection_distance > position->target_path_distance) &&
			!((real)context->minimum_inspection_distance > position->path_clearance))
		{
			real value = 0.f;
			real time = (real)context->preferred_inspection_distance;

			if (time <= 0.f || time > position->target_path_distance)
			{
				value = 20.f;
			}
			else
			{
				real difference = time + 20.f - position->target_path_distance;
				if (difference > 0.f)
				{
					value = difference;
				}
			}

			position->score += value;
		}
	}
}

// When checking visited areas, treats dynamic positions as already visited and flags them too.
// A short approach earns 5 points, or 1 when following a leader, falling to zero over the second
// half of the travel range. A target also brings distance and direction tests.
// @retail 0x25e800
void __stdcall firing_position_score_search_area(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	long prop_index = NONE;
	short cached_sector = NONE;
	short cached_area = NONE;
	bool cached_result = false;
	bool use_normal = false;
	bool use_facing = false;

	if (context->has_preferred_direction && length_sq3f(&context->preferred_direction) > 0.f)
	{
		use_normal = context->uses_direct_target_direction;
		use_facing = context->uses_target_path_direction;
	}

	if (context->checks_visited_areas)
	{
		prop_index = context->search_prop_index;
	}

	for (short i = 0; i < count; i++)
	{
		s_firing_position_candidate *position = &positions[i];

		if (prop_index != NONE)
		{
			short sector = position->reference.block_or_type;
			bool blocked = true;

			if (!(sector & 0x8000))
			{
				short area = NONE;
				s_reference reference = position->reference;
				s_firing_position_definition_view *result = firing_position_resolve_reference(reference);
				if (result)
				{
					area = result->area_index;
				}

				if (sector != cached_sector || area != cached_area)
				{
					cached_result = prop_search_has_visited_area(prop_node_get(prop_index)->prop_index, sector, area);
					cached_sector = sector;
					cached_area = area;
				}
				blocked = cached_result;
			}

			if (blocked)
			{
				position->is_flagged = true;
				if (!context->allows_flagged_positions)
				{
					position->is_valid = false;
					continue;
				}
			}
		}

		if (position->is_valid)
		{
			real value = 5.f;
			if (context->is_following_leader)
			{
				value = 1.f;
			}

			if (!(context->travel_score_range * 0.5f > position->approach_length))
			{
				if (context->travel_score_range > position->approach_length)
				{
					value = (context->travel_score_range - position->approach_length) * (1.f / (context->travel_score_range * 0.5f)) * value;
				}
				else
				{
					value = 0.f;
				}
			}
			position->score += value;

			if (context->has_point)
			{
				// Proximity earns up to 5. At 20 units or more only followers escape a flag.
				if (20.f > position->target_path_distance)
				{
					position->score = (20.f - position->target_path_distance) * 0.25f + position->score;
				}
				else if (!context->is_following_leader)
				{
					position->is_flagged = true;
					if (!context->allows_flagged_positions)
					{
						position->is_valid = false;
						continue;
					}
				}

				// Each enabled direction earns 15 times the dot product times the square root of 2.
				// A negative dot product flags the position instead.
				if (use_facing)
				{
					real dot = dot3f(&position->target_path_direction, &context->preferred_direction);
					real facing = 0.f;

					if (0.f > dot)
					{
						position->is_flagged = true;
						if (!context->allows_flagged_positions)
						{
							position->is_valid = false;
							continue;
						}
					}
					else
					{
						dot *= 1.4142135f;
						if (0.f > dot)
						{
							dot = 0.f;
						}
						facing = dot * 15.f;
					}
					position->score += facing;
				}

				if (use_normal)
				{
					real dot = dot3f(&position->direct_target_direction, &context->preferred_direction);

					if (0.f > dot)
					{
						position->is_flagged = true;
						if (!context->allows_flagged_positions)
						{
							position->is_valid = false;
						}
					}
					else
					{
						dot *= 1.4142135f;
						if (0.f > dot)
						{
							dot = 0.f;
						}
						position->score += dot * 15.f;
					}
				}
			}
		}
	}
}

// Written this way to match the original's code: in double precision and in this order.
PRIVATE __forceinline double vector3d_dot_product_double(vector3f const *first, vector3f const *second)
{
	double product = (double)second->k * first->k;
	product += (double)first->j * second->j;
	product += (double)second->i * first->i;
	return product;
}

// Weights the score by alignment of the initial path from the target with the preferred direction.
// Either parallel direction keeps the full score. A perpendicular path reduces it to zero.
// @retail 0x25eb00
void __stdcall firing_position_weight_alignment(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	if (context->has_point && context->uses_target_path_direction && context->has_preferred_direction)
	{
		for (short i = 0; i < count; i++)
		{
			s_firing_position_candidate *position = &positions[i];

			if (position->is_valid)
			{
				position->score *= (real)fabs(vector3d_dot_product_double(&context->preferred_direction, &position->target_path_direction));
			}
		}
	}
}

// Nothing up to the smallest travel distance, 8 at twice that, and down to 0 at the greatest.
static inline real firing_position_travel_bonus(s_firing_position_search_context const *context, s_firing_position_candidate const *position)
{
	real value = 0.f;
	if (context->range08 > position->approach_length)
		return value;
	if (context->range08 * 2.f > position->approach_length)
		value = (position->approach_length - context->range08) / context->range08 * 8.f;
	else if (context->range18 > position->approach_length)
		value = (context->range18 - position->approach_length) * 8.f / (context->range18 - context->range08 * 2.f);
	return value;
}

// Adds firing_position_travel_bonus and up to 10 for straight-line distance to the target.
// The distance bonus rises from zero at the minimum to 10 at the preferred distance.
// @retail 0x25eb70
void __stdcall firing_position_score_reposition_distance(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	for (short i = 0; i < count; i++)
	{
		s_firing_position_candidate *position = &positions[i];

		if (position->is_valid)
		{
			position->score += firing_position_travel_bonus(context, position);

			if (context->has_point)
			{
				real distance_value;

				if (context->range0c * context->range0c > position->target_distance_squared)
				{
					distance_value = 0.f;
				}
				else if (context->range10 * context->range10 > position->target_distance_squared)
				{
					distance_value = (real)((sqrt(position->target_distance_squared) - context->range0c) * 10.f / (context->range10 - context->range0c));
				}
				else
				{
					distance_value = 10.f;
				}
				position->score += distance_value;
			}
		}
	}
}

// Gives up to 8 for a short way, 0 at the end of the travel range. When the search is restricted to an area,
// flags the positions outside it.
// @retail 0x25ec90
void __stdcall firing_position_score_area_proximity(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	if (context->travel_score_range > 0.f)
	{
		for (short i = 0; i < count; i++)
		{
			s_firing_position_candidate *position = &positions[i];

			if (position->is_valid)
			{
				real value = (1.f - position->approach_length / context->travel_score_range) * 8.f;
				if (0.f > value)
				{
					value = 0.f;
				}
				position->score += value;
			}
		}
	}

	if (context->restricts_to_area)
	{
		for (short j = 0; j < count; j++)
		{
			s_firing_position_candidate *position = &positions[j];

			if (position->is_valid)
			{
				if ((position->reference.block_or_type & 0x8000) ||
					position->reference.block_or_type != context->required_zone_index ||
					position->definition->area_index != context->required_area_index)
				{
					position->is_flagged = true;
					if (!context->allows_flagged_positions)
					{
						position->is_valid = false;
					}
				}
			}
		}
	}
}

// Gives up to 8 for being near the target, 0 from 20 units on.
// @retail 0x25ed60
void __stdcall firing_position_score_target_proximity(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	for (short i = 0; i < count; i++)
	{
		s_firing_position_candidate *position = &positions[i];

		if (position->is_valid)
		{
			real value = position->target_path_distance * 0.05f;
			value = (1.f - value) * 8.f;
			if (0.f > value)
			{
				value = 0.f;
			}
			position->score = value + position->score;
		}
	}
}

// Flags approaches that pass closer than 40 percent of the current distance to the threat.
// Clearance earns the full 8 points at 80 percent of that distance or when no clearance was measured.
// @retail 0x25edd0
void __stdcall firing_position_score_threat_clearance(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	if (context->has_point && context->target_distance > 0.f)
	{
		for (short i = 0; i < count; i++)
		{
			s_firing_position_candidate *position = &positions[i];

			if (position->is_valid)
			{
				real value;

				if (position->path_clearance < 3.4028235e38f)
					value = position->path_clearance / (context->target_distance * 0.8f);
				else
					value = 1.f;
				if (0.5f > value)
				{
					position->is_flagged = true;
					if (!context->allows_flagged_positions)
					{
						position->is_valid = false;
						continue;
					}
				}
				if (0.f > value)
					value = 0.f;
				else if (value > 1.f)
					value = 1.f;
				position->score += value * 8.f;
			}
		}
	}
}

/* Uses the actor's weapon settings or, in a vehicle without those settings, the rider weapon with the
   shortest maximum firing range. Awards 10 through 80 percent of that range and less beyond it, plus
   up to 10 for being at least 2 units inside the preferred range. */
// @retail 0x25eea0
void __stdcall firing_position_score_weapon_range(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	s_character_weapon *weapon = (s_character_weapon *)actor_get_current_weapon_settings(actor_index);

	if (!weapon)
	{
		s_actor_firing_view *actor = (s_actor_firing_view *)actor_get(actor_index);
		s_object_child_iterator iterator;

		if (actor->vehicle_index == NONE)
		{
			return;
		}

		unit_rider_iterator_begin(&iterator, actor->vehicle_index);
		while (unit_rider_iterator_next(&iterator))
		{
			long unit_index = iterator.child_index;
			s_unit_weapon_view *unit = unit_weapon_view_get(unit_index);

			if (unit->type == 0)
			{
				long unit_weapon_index = unit_find_controlled_weapon(unit_index);

				if (unit_weapon_index != NONE)
				{
					long tag_index = unit_weapon_view_get(unit_weapon_index)->tag_index;
					long owner_index = ((s_unit_actor_view *)unit)->actor_index;
					s_character_weapon *candidate = (s_character_weapon *)actor_get_character_weapon_settings(owner_index != NONE ? owner_index : actor_index,
						tag_index);

					if (candidate && (!weapon || weapon->maximum_firing_range > candidate->maximum_firing_range))
					{
						weapon = candidate;
					}
				}
			}
		}

		if (!weapon)
		{
			return;
		}
	}

	s_firing_style_view *style = (s_firing_style_view *)actor_get_character_variant(actor_index);
	real maximum_range = weapon->default_maximum_range;
	real minimum_range = weapon->default_minimum_range;

	if (style)
	{
		short mode = style->weapon_range_override <= 0 ? style->default_index : style->weapon_range_override - 1;

		switch (mode)
		{
		case 1:
			maximum_range = weapon->first_override_maximum_range;
			minimum_range = weapon->first_override_minimum_range;
			break;
		case 2:
			maximum_range = weapon->second_override_maximum_range;
			minimum_range = weapon->second_override_minimum_range;
			break;
		}
	}

	for (short i = 0; i < count; i++)
	{
		s_firing_position_candidate *position = &positions[i];

		if (!position->is_valid)
		{
			continue;
		}

		if (context->has_point)
		{
			real distance = (real)sqrt(position->target_distance_squared);

			if (weapon->maximum_firing_range > 0.f)
			{
				real range = weapon->maximum_firing_range * 0.8f;

				position->score += range > distance ? 10.f : 10.f * (range / distance);
			}

			if (maximum_range > 0.f && maximum_range > distance)
			{
				real margin;

				if (!(minimum_range > context->minimum_target_distance))
				{
					minimum_range = context->minimum_target_distance;
				}
				margin = maximum_range - distance;
				if (minimum_range > 0.f && margin > distance - minimum_range)
				{
					margin = distance - minimum_range;
				}
				real bonus = 0.f;
				if (margin > 2.f)
				{
					bonus = 10.f;
				}
				else if (margin > 0.f)
				{
					bonus = 10.f * (margin / 2.f);
				}
				position->score += bonus;
			}

			// Matching path node bindings earn 20 points, including when both are NONE.
			if (position->definition->output_index == context->target_output_index)
			{
				position->score += 20.f;
			}
		}

		if (context->clearance_line_count > 0)
		{
			real nearest = 3.4028235e38f;

			for (short j = 0; j < context->line_count; j++)
			{
				if (context->lines[j].type == 2)
				{
					vector3f const *direction = &context->lines[j].direction;
					vector3f offset;
					real t;

					vector3d_from_points3d(&context->lines[j].point, &position->position, &offset);
					t = dot3f(direction, &offset);
					if (t > 0.f)
					{
						vector3f closest;
						real nt = 0.f - t;

						closest.i = direction->i * nt + offset.i;
						closest.j = direction->j * nt + offset.j;
						closest.k = nt * direction->k + offset.k;
						real length_squared = length_sq3f(&closest);

						if (nearest > length_squared)
						{
							nearest = length_squared;
						}
					}
				}
			}

			// Only forward projections onto type 2 lines count. At 3.5 units the bonus jumps from
			// a quarter of the distance to 6, also awarded when no projection qualifies.
			real bonus = 6.f;

			if (12.25f > nearest)
			{
				bonus = (real)sqrt(nearest) * 0.25f;
			}
			position->score += bonus;
		}
	}
}

/* Skips searches that favor forward movement. A short approach earns up to 12 points, with the
   maximum dropping as low as 4 beyond weapon range. Also scores spacing from the leader and allies
   and how well the position avoids lines of fire. */
// @retail 0x25f290
void __stdcall firing_position_score_squad_spacing(
	long actor_index,
	s_firing_position_search_context *context,
	short count,
	s_firing_position_candidate *positions)
{
	s_actor_firing_view *actor = (s_actor_firing_view *)actor_get(actor_index);
	short i;
	bool scored = false;

	if (context->favors_forward_movement)
	{
		return;
	}

	real weight = 12.f;

	if (context->has_point)
	{
		/* Written this way to match the original's code. */
#pragma inline_depth(0)
		s_character_weapon *weapon = (s_character_weapon *)actor_get_current_weapon_settings(actor_index);
#pragma inline_depth()

		if (weapon)
		{
			if (!(context->target_distance > weapon->maximum_firing_range * 1.5f))
			{
				if (context->target_distance > weapon->maximum_firing_range)
				{
					weight = (1.f - (context->target_distance - weapon->maximum_firing_range) * weapon->maximum_firing_range * 2.f) * weight;
				}
			}
			else
			{
				weight = 4.f;
			}
			if (!(weight > 4.f))
			{
				weight = 4.f;
			}
		}
	}

	if (weight > 0.f)
	{
		for (i = 0; i < count; i++)
		{
			s_firing_position_geometry *geometry = &positions[i].geometry;

			if (positions[i].is_valid && context->travel_score_range > geometry->approach_length)
			{
				real fraction = geometry->approach_length / context->travel_score_range;

				positions[i].score += MAX(0.f, 1.f - fraction) * weight;
			}
		}
	}

	if (actor->squad_index != NONE)
	{
		s_squad_firing_view *squad = (s_squad_firing_view *)(g_squads->data + (actor->squad_index & 0xffff) * sizeof(s_squad_firing_view));
		s_firing_zone_view *zone = squad->zone_index != NONE ? &((s_scenario_zone_view *)g_scenario)->zones[squad->zone_index] : NULL;

		if (zone && ((zone->flags & 0x10) || ((zone->flags & 0x20) && zone->linked_squad_index != NONE)) &&
			squad->leader_index != NONE &&
			!game_is_team_hostile(actor->team, object_get(squad->leader_index)->team))
		{
			long leader_index = squad->leader_index;
			real inner_squared;
			real outer_squared;
			point3f origin;

			actor_follow_squared_distances(actor_index, leader_index, &inner_squared, &outer_squared);
			real inner = (real)sqrt((double)inner_squared);
			real outer = (real)sqrt((double)outer_squared);
			object_get_world_position(leader_index, &origin);
			for (i = 0; i < count; i++)
			{
				s_firing_position_geometry *geometry = &positions[i].geometry;

				if (positions[i].is_valid)
				{
					vector3f delta;
					real distance;
					real bonus = 12.f;

					vector3d_from_points3d(&origin, &geometry->position, &delta);
					distance = magnitude3d(&delta);
					// The leader bonus falls from 12 toward zero between the two follow distances.
					// At the outer distance it jumps back to 12, as in the original.
					if (!(inner > distance) && outer > distance)
					{
						bonus = (1.f - (distance - inner) / (outer - inner)) * 12.f;
					}
					positions[i].score += bonus;
				}
			}
			scored = true;
		}
	}

	if (context->firing_line_count > 0)
	{
		for (i = 0; i < count; i++)
		{
			s_firing_position_candidate *position = &positions[i];
			s_firing_position_geometry *geometry = &position->geometry;
			short behind_cover = 0;
			short exposed = 0;
			short moving = 0;

			if (!position->is_valid)
			{
				continue;
			}

			real nearest = 3.4028235e38f;

			for (short j = 0; j < context->line_count; j++)
			{
				short type = context->lines[j].type;
				real distance = 0.f;

				if (type == 0 || type == 1)
				{
					short result = ai_rate_firing_line_proximity(&context->lines[j].point, &context->lines[j].direction, &geometry->position, &distance, 0);

					if (nearest > distance)
					{
						nearest = distance;
					}
					if (context->lines[j].type == 0)
					{
						if (exposed <= result)
						{
							exposed = result;
						}
					}
					else if (context->lines[j].type == 1)
					{
						if (behind_cover <= result)
						{
							behind_cover = result;
						}
					}

					// Only a clear firing line gets a second test for standing behind the ally
					// as seen from the target.
					if (result == 0 && context->uses_direct_target_direction)
					{
						result = ai_rate_firing_line_proximity(&context->lines[j].point, &geometry->direct_target_direction, &geometry->position, NULL, 0);
						if (moving <= result)
						{
							moving = result;
						}
					}
				}
			}

			// Avoiding players' lines takes priority over actors' lines for the first 10 points.
			// The second test is worth up to 6 more.
			positions[i].score += behind_cover >= 2 ? 0.f : behind_cover >= 1 ? 1.5f : exposed >= 2 ? 4.f : exposed >= 1 ? 6.5f : 10.f;
			positions[i].score += moving >= 2 ? 0.f : moving >= 1 ? 3.f : 6.f;

			// Without a leader bonus, characters that stay near allies earn 10 within 3 horizontal
			// units of the nearest firing line origin, falling to zero at 15.
			if (!scored)
			{
				long tag_index = actor->character_index;

				while (tag_index != NONE)
				{
					s_character_cover_view *character = (s_character_cover_view *)g_tag_instances[tag_index & 0xffff].bytes;

					if (character->cover_count > 0)
					{
						if (character->cover && (character->cover->flags & 4) && 15.f > nearest)
						{
							real cover_bonus = 10.f;

							if (nearest > 3.f)
							{
								cover_bonus *= 1.f - (nearest - 3.f) * 0.083333336f;
							}
							positions[i].score += cover_bonus;
						}
						break;
					}
					tag_index = character->parent_tag_index;
				}
			}
		}
	}
}
#pragma inline_depth(255)

PRIVATE __forceinline s_actor_view *firing_position_get_actor(long actor_index)
{
	return (s_actor_view *)(g_actors->data + (actor_index & 0xffff) * sizeof(s_actor_view));
}

// For actors that fly there: gives 15 when they can fly straight to the position or to a flight point linked
// to its area, else flags it.
// @retail 0x25fb60
bool __stdcall firing_position_score_access(long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *position)
{
	s_actor_view *actor = firing_position_get_actor(actor_index);

	if (context->uses_flight_paths ||
		(context->flies_to_perches && (!position || position->is_perch)) ||
		(context->flies_to_nonlanding_points && (!position || position->skips_landing)))
	{
		if (!position)
		{
			context->remaining_score_bonus += 15.f;
		}
		else if (position->is_valid)
		{
			if (firing_position_has_flight_access(context->flight_origin, actor->vehicle_index, position->definition, position->reference, &context->flight_point_cache))
			{
				position->score += 15.f;
			}
			else
			{
				position->is_flagged = true;
				if (!context->allows_flagged_positions)
				{
					position->is_valid = false;
				}
			}
		}
	}
	bool result = true;
	if (position)
	{
		result = position->is_valid;
	}
	return result;
}

// Unless following a leader, the search favors points outside clear view or at least 6 units away by
// path. They earn 30 points plus 15 if visible points are allowed. If visible points are forbidden,
// clear points closer than 6 units are flagged. Even followers cannot stop the search early.
// @retail 0x25fc30
bool __stdcall firing_position_score_search_visibility(
	long unused,
	s_firing_position_search_context *context,
	s_firing_position_candidate *position)
{
	bool result;
	if (position)
	{
		if (!context->is_following_leader)
		{
			long time = g_game_time_globals->game_time;
			short x = 0;
			long start = NONE;
			s_game_time_globals *globals = g_game_time_globals;
			bool flag = true;

			// The original uses only the current tick or NONE for start and 7 or 0 for x.
			// The time and count bonuses therefore give either zero or their full 10 and 20.
			if (position->type == 0 && position->approach_length < 6.f)
			{
				start = time;
				x = 7;
				flag = false;
			}

			if (context->allows_visible_points)
			{
				if (flag)
				{
					position->score += 15.f;
				}
			}
			else if (!flag)
			{
				position->is_flagged = true;
				if (!context->allows_flagged_positions)
				{
					position->is_valid = false;
				}
			}

			if (position->is_valid)
			{
				real maximum_seconds = 10.f;
				real a = 0.f;

				if (start != NONE)
				{
					long rounded = real_to_long(globals->ticks_per_second * maximum_seconds);

					if (start + rounded < time)
						goto use_full;
					if (start < time)
						a = (time - start) * globals->rate;
				}
				else
				{
use_full:
					a = maximum_seconds;
				}
				position->score += a;

				real b = 0.f;
				if (x < 4)
				{
					b = (4 - x) * 5.f;
				}
				position->score += b;
			}
		}

		result = position->is_valid;
	}
	else
	{
		result = false;
	}

	return result;
}

// Scores how well the position is hidden from the threat, most for a line that is blocked close to the
// position. One in clear or partial view is flagged, except on a perch, and except in partial view at an edge
// that gives cover.
// @retail 0x25fd50
bool __stdcall firing_position_score_concealment(
	long unused,
	s_firing_position_search_context *context,
	s_firing_position_candidate *position)
{
	if (context->has_point)
	{
		if (!position)
		{
			context->remaining_score_bonus += 15.f;
		}
		else
		{
			real value = 0.f;

			if (position->is_perch)
			{
				switch (position->type)
				{
				case 2:
					value = 15.f;
					break;
				case 3:
					value = 8.f;
					break;
				case 0:
				case 1:
					value = 6.f;
					break;
				case 4:
					value = 12.f;
					break;
				}
			}
			else
			{
				switch (position->type)
				{
				case 2:
					value = 12.f;
					break;
				case 4:
					value = 10.f;
					break;
				case 3:
					value = 4.f;
					break;
				case 1:
					if (position->definition->flags & 0x10)
					{
						break;
					}
				case 0:
					position->is_flagged = true;
					if (!context->allows_flagged_positions)
					{
						position->is_valid = false;
					}
					break;
				}
			}

			position->score += value;
		}
	}

	if (!position)
	{
		return true;
	}

	return position->is_valid;
}

// Gives 10 for a clear view and 2 for a partial view or visibility type 4, including invisible clusters.
// @retail 0x25fe50
bool __stdcall firing_position_score_reposition_visibility(
	long unused,
	s_firing_position_search_context *context,
	s_firing_position_candidate *position)
{
	if (context->has_point)
	{
		if (!position)
		{
			context->remaining_score_bonus += 10.f;
		}
		else
		{
			real value = 0.f;

			switch (position->type)
			{
			case 1:
			case 4:
				value = 2.f;
				break;
			case 0:
				value = 10.f;
				break;
			case 2:
			case 3:
				value = 0.f;
				break;
			}

			position->score += value;
		}
	}

	if (!position)
	{
		return true;
	}

	return position->is_valid;
}

// Gives 20 for a clear view of the place to inspect and 10 for a partial one. A position without a view is
// flagged unless it is at least 7.5 units nearer to the place than the actor is now.
// @retail 0x25fee0
bool __stdcall firing_position_score_inspection_visibility(
	long unused,
	s_firing_position_search_context *context,
	s_firing_position_candidate *position)
{
	if (context->has_point)
	{
		if (!position)
		{
			context->remaining_score_bonus += 20.f;
		}
		else
		{
			real value_storage = 0.f;
			real &value = value_storage;

			switch (position->type)
			{
			case 0:
				value = 20.f;
				break;
			case 1:
				value = 10.f;
				break;
			default:
				{
					real d = context->target_distance - 7.5f;
					if (d < 0.f || position->target_distance_squared > d * d)
					{
						position->is_flagged = true;
						if (!context->allows_flagged_positions)
						{
							position->is_valid = false;
						}
					}
				}
				break;
			}

			position->score += value;
		}
	}

	if (!position)
	{
		return true;
	}

	return position->is_valid;
}

// Gives 15 for a clear view of the target and 5 for a partial one, and flags positions without a view. When
// the search allows blocked views it gives only 6 and 2.5 and flags none.
// @retail 0x25ff90
bool __stdcall firing_position_score_combat_visibility(
	long unused,
	s_firing_position_search_context *context,
	s_firing_position_candidate *position)
{
	if (context->has_point)
	{
		if (!position)
		{
			context->remaining_score_bonus += context->allows_blocked_views ? 6.f : 15.f;
		}
		else
		{
			real value = 0.f;

			switch (position->type)
			{
			default:
				if (!context->allows_blocked_views)
				{
					position->is_flagged = true;
					if (!context->allows_flagged_positions)
					{
						position->is_valid = false;
					}
				}
				break;
			case 1:
				value = context->allows_blocked_views ? 2.5f : 5.f;
				break;
			case 0:
				value = context->allows_blocked_views ? 6.f : 15.f;
				break;
			}

			position->score += value;
		}
	}

	if (!position)
	{
		return true;
	}

	return position->is_valid;
}

// Applies the first table of rules. a is the actor, b the number of candidates and position the first of
// them.
// @retail 0x260060
void firing_position_score_candidates(
	long a,
	short b,
	s_firing_position_search_context *context,
	s_firing_position_candidate *position)
{
	for (firing_position_pre_evaluator *e = g_firing_position_pre_evaluator_table; e->proc; e++)
	{
		if ((1 << context->type) & e->flags)
		{
			e->proc(a, context, b, position);
		}
	}
}

// Applies the second table of rules to one candidate, up to the first rule that rejects it. a is the actor.
// @retail 0x2600a0
bool firing_position_finalize_candidate(
	long a,
	s_firing_position_search_context *context,
	s_firing_position_candidate *position)
{
	bool result = true;

	for (firing_position_post_evaluator *e = g_firing_position_post_evaluator_table; result && e->proc; e++)
	{
		if ((1 << context->type) & e->flags)
		{
			result = e->proc(a, context, position);
		}
	}

	return result;
}

// The order for sorting: true when candidate a comes after b. Valid ones come first, then those without a
// flag, then those with the higher score. a and b are indices in g_firing_position_candidate_table.
// @retail 0x2600e0
bool __stdcall firing_position_is_ranked_lower(
	long a,
	long b,
	void *unused)
{
	s_firing_position_candidate *pa = &g_firing_position_candidate_table[a];
	s_firing_position_candidate *pb = &g_firing_position_candidate_table[b];

	if (pa->is_valid != pb->is_valid)
	{
		return (pa->is_valid ? -1 : 1) > 0;
	}
	if (pa->is_flagged != pb->is_flagged)
	{
		return (pa->is_flagged ? 1 : -1) > 0;
	}
	if (pa->score > pb->score)
	{
		return false;
	}
	if (pb->score > pa->score)
	{
		return true;
	}
	return false;
}

firing_position_pre_evaluator g_firing_position_pre_evaluator_table[12] =
{
	{-1, firing_position_apply_common_scores},
	{0x1, firing_position_score_weapon_range},
	{0x4d, firing_position_score_squad_spacing},
	{0x1, firing_position_weight_alignment},
	{0x10, firing_position_score_area_proximity},
	{0x100, firing_position_score_target_proximity},
	{0x82, firing_position_score_reposition_distance},
	{0x20, firing_position_score_search_area},
	{0x8, firing_position_score_inspection_range},
	{0x6, firing_position_score_threat_clearance},
	{0xd, firing_position_score_cover_edges},
};

firing_position_post_evaluator g_firing_position_post_evaluator_table[] =
{
	{0x41, firing_position_score_combat_visibility},
	{0x8, firing_position_score_inspection_visibility},
	{0x6, firing_position_score_concealment},
	{0x20, firing_position_score_search_visibility},
	{0x80, firing_position_score_reposition_visibility},
	{-1, firing_position_score_access},
	{0, NULL},
};

bool (__stdcall *g_comparator)(long, long, void *) = firing_position_is_ranked_lower;

void actor_predict_aim_origin(long object_index, long mode, point3f const *reference,
	void const *unknown0, void const *unknown1, point3f *position);
short __stdcall structure_find_cluster_above_point(s_match_globals *structure, point3f const *point);
short __stdcall ai_rate_line_of_sight(short source_cluster, point3f const *source, point3f const *target, short target_cluster,
	long ignore_object_index, long probe_mode, bool ignores_breakable_surfaces, bool ignores_vehicles, bool accepts_any_hit, long *blocker_index);
real normalize2d(point2f *v);

/* In the result of collision_trace_line, t is the fraction of the line traversed before the hit. */
struct s_firing_position_sight_hit
{
	long type;
	real t;
	point3f point;
	byte unknown14[0x24 - 0x14];
	short material_type;
	byte unknown26[0x5c - 0x26];
};

/* Rates the line from origin to target: 0 clear, 2 blocked within 1 unit of origin, 4 blocked farther away or
   out of sight. A blocked line shorter than 1 unit is a 4 as well. With parented (the actor is in a vehicle)
   vehicles do not block it. */
static __forceinline short target_sight_type(point3f const *origin, short origin_cluster, short target_cluster,
	point3f const *target, bool parented)
{
	short type;
	if (structure_cluster_is_potentially_visible(origin_cluster, target_cluster))
	{
		s_firing_position_sight_hit collision;
		collision.material_type = NONE;
		long flags = 0x15808c2f;
		if (parented)
			flags = 0x15808c0f;
		vector3f direction;
		vector3d_from_points3d(origin, target, &direction);
		if (!collision_trace_line(flags, origin, &direction, NONE, NONE, (s_collision_test_result *)&collision))
		{
			type = 0;
		}
		else
		{
			real fraction = collision.t;
			vector3f offset;
			vector3d_from_points3d(origin, target, &offset);
			real distance = (real)sqrt(length_sq3f(&offset));
			if (distance < 1.f)
				type = 4;
			else if (distance * fraction < 1.f)
				type = 2;
			else
				type = 4;
		}
	}
	else
	{
		type = 4;
	}
	return type;
}

// Rates the view from the candidate to the target. When type 5 is not following a leader, it looks
// from the actor to the candidate's predicted standing aim point. It assigns 4 without a trace if the
// approach is at least 6 units long.
// @retail 0x25f7b0
void __stdcall firing_position_classify_visibility(long actor_index, s_firing_position_search_context *context, s_firing_position_candidate *candidate)
{
	s_actor_view *actor = actor_get(actor_index);
	short search_type = *(short *)context;
	if (search_type == 5 && !context->is_following_leader)
	{
		if (candidate->approach_length < 6.f)
		{
			point3f sight_point;
			actor_predict_aim_origin(actor->unit_index, 1, &candidate->position, NULL, NULL, &sight_point);
			long position_cluster;
			if (candidate->definition->flags & 8)
				position_cluster = structure_find_cluster_above_point(g_loaded_level_section, &candidate->position);
			else
				position_cluster = candidate->definition->cluster_index;
			candidate->type = target_sight_type((point3f *)((byte *)actor + 0x22c), *(short *)((byte *)actor + 0x254),
				(short)position_cluster, &sight_point, actor->vehicle_index != NONE);
		}
		else
		{
			candidate->type = 4;
		}
	}
	else
	{
		long probe_mode = 0;
		void const *weapon_offset;
		vector3f const *facing;
		vector3f target_direction;
		long aim_mode;
		// Retreat and cover use crouching aim height. Other tests use the weapon offset if available,
		// otherwise standing height. Weapon flag 0x02 overrides all three choices with crouching height.
		if (search_type == 1 || search_type == 2)
		{
			aim_mode = 2;
			facing = NULL;
			weapon_offset = NULL;
		}
		else if (*((byte *)context + 0x5fc))
		{
			aim_mode = 3;
			weapon_offset = (byte *)context + 0x600;
			vector3d_from_points3d(&candidate->position, (point3f *)((byte *)context + 0x62c), &target_direction);
			if (normalize2d((point2f *)&target_direction) > 0.f)
			{
				target_direction.k = 0.f;
				facing = &target_direction;
			}
			else
				facing = &actor->forward;
		}
		else
		{
			aim_mode = 1;
			facing = NULL;
			weapon_offset = NULL;
		}
		byte *weapon_settings = (byte *)actor_get_current_weapon_settings(actor_index);
		if (weapon_settings && (*weapon_settings & 2))
			aim_mode = 2;
		point3f aim_origin;
		actor_predict_aim_origin(actor->unit_index, aim_mode, &candidate->position, facing, weapon_offset, &aim_origin);
		if ((short)aim_mode == 2 && candidate->cover_side == 3)
			aim_origin.z -= 0.1f;
		switch (*(short *)context)
		{
		case 1:
		case 3:
			probe_mode = 1;
			break;
		case 2:
			probe_mode = 0;
			if (!(candidate->definition->flags & 0x10))
				probe_mode = 1;
			break;
		}
		bool accepts_any_hit = *(short *)context != 2 && *(short *)context != 1;
		short aim_cluster;
		if (candidate->definition->flags & 8)
			aim_cluster = structure_find_cluster_above_point(g_loaded_level_section, &aim_origin);
		else
			aim_cluster = candidate->definition->cluster_index;
		candidate->type = ai_rate_line_of_sight(aim_cluster, &aim_origin, (point3f const *)((byte *)context + 0x638),
			*(short *)((byte *)context + 0x660), *(long *)((byte *)context + 0x648),
			probe_mode, true, actor->vehicle_index != NONE, accepts_any_hit, NULL);
	}
}
