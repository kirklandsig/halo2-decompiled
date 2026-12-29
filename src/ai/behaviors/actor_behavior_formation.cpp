// @flags /O2 /arch:SSE /Gr
/* The formation behavior gathers actors in assigned places and lets them advance together with a leader.
   The joint is the record the members share. Its participant list, route and readiness flag are
   read together as s_joint_control_view. A participant keeps the same index in the joint
   even if another actor takes its place in the line or wedge. The actor's behavior slot,
   read here as s_formation_slot, holds its place and the index of the joint.
   Start at actor_behavior_formation_move, at the end. actor_behavior_formation_steer_and_aim
   controls how followers keep up and which members can fire. */

#include "base_definitions.h"
#include "ai_joint_behaviors.h"
#include "vector_magnitudes.h"
#include "vector2f_products.h"
#include "ai_script_commands.h"
#include "actor_behavior.h"
#include "actor_behavior_formation.h"
#include "actor_path_movement.h"
#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include "actor_movement_goals.h"
#include "path_node_bindings.h"
#include "view_projection_and_weather.h"
#include "actor_path_planning.h"
#include "pathfinding_surfaces.h"
#include "path_sector_traces.h"
#include "path_point_positions.h"
#include "ai.h"
#include "command_scripts.h"
#include "ai_path_locations.h"
#include "port_differences.h"

enum
{
	_formation_line = 0,
	// These modes allow fire in any direction but have no placement rule here.
	_formation_unplaced_1 = 1,
	_formation_unplaced_2 = 2,
	_formation_unplaced_3 = 3,
	_formation_unplaced_4 = 4,
	_formation_wedge = 5
};

enum
{
	k_formation_leader_entry = 0,
	k_formation_leader_place = 0,
	k_formation_first_follower = 1,
	k_formation_minimum_participants = 3
};

#define k_formation_invitation_seconds 1.0f
#define k_line_spacing 0.45f
#define k_wedge_row_offset -0.225f
#define k_wedge_row_width_step 0.9f
#define k_formation_unavailable_distance k_real_max
#define k_formation_claim_margin 0.1f
#define k_wedge_forward_fire_cosine 0.9f
#define k_formation_steering_dot_minimum 0.5f
#define k_formation_arrival_radius 0.2f
#define k_formation_ready_distance_squared 0.2f
#define k_formation_heading_error_limit 0.05f
#define k_formation_advance_distance 50.0f

// Returns the scenario point named by a script reference. The high word selects the set and the low
// word selects the point. Keep the point set in a local and force the lookup inline for the original compiler.
__forceinline s_scenario_script_point *formation_script_point(long reference)
{
	s_scenario_point_set *set =
		&g_scenario->scripting_data->point_sets[
			(reference >> k_high_word_shift) & k_point_reference_mask];

	return set->points + (reference & k_point_reference_mask);
}

// Return a pointer to the script point's first two coordinates.
// These are the coordinates used to find the horizontal heading.
__forceinline point2f *formation_point_xy(long reference)
{
	return (point2f *)&formation_script_point(reference)->position.point;
}

// The identity transform supplies the default heading along positive x. The point2f and
// vector2f casts below use only the horizontal components of positions and directions.
vector2f *g_real_math_unit_i2d = (vector2f *)&g_matrix4x3_identity_transform.forward;

// Returns the horizontal distance. The first two coordinates of a world point give its position in this plane.
static inline real distance2d(point2f const *from, point2f const *to)
{
	real dx = from->x - to->x;
	real dy = from->y - to->y;
	real distance_squared = dx * dx;

	distance_squared += dy * dy;
	return (real)sqrt(distance_squared);
}

bool __stdcall actor_behavior_formation_move(long own_actor_index, s_slot *slot, long formation_address);

// Give the formation high priority if the actor has an unexpired invitation
// to join it. Otherwise give it zero priority.
// @retail 0x1b0cd0
short __stdcall actor_behavior_formation_priority(long actor_index)
{
	s_slot_entry_iterator iterator;
	long result = k_actor_priority_none;

	iterator.actor_index = actor_index;
	iterator.reference.block_or_type = _behavior_hold_formation;
	iterator.reference.entry_index = NONE;
	if (joint_next_unexpired_invitation(&iterator))
		result = k_actor_priority_high;
	return result;
}

// Returns continue while the formation has a leader, or NONE to stop.
// @retail 0x1b0d10
short __stdcall actor_behavior_formation_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	s_formation_slot *state = (s_formation_slot *)slot;
	short result = g_actor_behavior_result_continue;

	if (joint_state_get(state->joint_index)->leader_index == NONE)
		result = g_actor_behavior_result_none;
	return result;
}

// Accepts the first unexpired invitation or starts a formation as leader. Returns the joint index
// or NONE on failure. An unscripted formation is a wedge without a start point.
// @retail 0x1b0d50
long __stdcall actor_behavior_formation_join(long actor_index, s_slot *slot)
{
	s_formation_slot *state = (s_formation_slot *)slot;
	s_slot_entry_iterator iterator;

	iterator.actor_index = actor_index;
	iterator.reference.block_or_type = _behavior_hold_formation;
	iterator.reference.entry_index = NONE;
	for (s_joint_invitation *entry = joint_next_unexpired_invitation(&iterator); entry;
		entry = joint_next_unexpired_invitation(&iterator))
	{
		// The formation slot starts with the fields shared by all joint behaviors.
		if (joint_accept_invitation(actor_index, iterator.reference.entry_index, (s_joint_behavior_state *)slot))
		{
			long invited_joint_index = entry->joint_index;
			state->position_index = NONE;
			if (invited_joint_index != NONE)
				return invited_joint_index;
			break;
		}
	}

	long joint_index = joint_create(actor_index);

	if (joint_index != NONE)
	{
		state->is_initiator = true;
		state->joint_index = joint_index;

		s_joint_control_view *formation = (s_joint_control_view *)joint_state_get(joint_index);

		state->position_index = k_formation_leader_place;
		if (state->is_scripted)
		{
			formation->mode = state->mode;
			formation->start_point_index = state->start_point_index;
			formation->end_point_index = state->end_point_index;
			formation->is_ready_to_advance = false;
		}
		else
		{
			state->invite_ai_index = NONE;
			formation->mode = _formation_wedge;
			formation->start_point_index = NONE;
			formation->is_ready_to_advance = false;
		}
	}
	return joint_index;
}

/* Write the position of a member in a wedge. The leader (0) is at the point.
   Each further row is 0.225 units behind the one before and 0.45 wider to each side.
   Odd follower places are on the left and even ones on the right. */
PRIVATE __forceinline void actor_formation_wedge_position(short place_index, vector2f const *left,
	vector2f const *forward, point2f const *origin, point2f *point)
{
	real row = (real)(short)((place_index + 1) / 2);
	real distance = row * k_wedge_row_offset;

	point->x = forward->i * distance + origin->x;
	point->y = forward->j * distance + origin->y;

	real side = (place_index % 2 - 0.5) * (row * k_wedge_row_width_step);

	point->x += side * left->i;
	point->y += side * left->j;
}

// Compute a member's position for a line or wedge and always return true.
// A line extends ahead of the origin and a wedge extends behind it.
// Other modes leave the point untouched despite the true result.
// @retail 0x1b0e40
bool actor_formation_place_member(short place_index, point2f const *origin, vector2f const *forward, point2f *point,
	short mode, vector2f const *left)
{
	switch (mode)
	{
	case _formation_line:
	{
		real distance = place_index * k_line_spacing;

		point->x = forward->i * distance + origin->x;
		point->y = forward->j * distance + origin->y;
		break;
	}
	case _formation_wedge:
		actor_formation_wedge_position(place_index, left, forward, origin, point);
		break;
	}
	return true;
}

// Gets the horizontal aim heading from the stored script points, without world conversion,
// or from the leader if either point is invalid. Lengths below 0.0001 give the positive x axis.
// @retail 0x1b0f20
void actor_formation_get_direction(s_joint_control_view *formation, vector2f *direction)
{
	if (command_script_point_is_valid(formation->start_point_index) && command_script_point_is_valid(formation->end_point_index))
	{
		// The volatile reads fetch the end index before the start index to match the original's code.
		point2f *end = formation_point_xy(*(long volatile *)&formation->end_point_index);
		point2f *start = formation_point_xy(*(long volatile *)&formation->start_point_index);

		direction->i = end->x - start->x;
		direction->j = end->y - start->y;
		if (normalize2d(&direction->xy) != 0.0f)
			return;
	}
	else
	{
		s_actor_view *leader = actor_get(formation->entries[k_formation_leader_entry].actor_index);

		direction->xy = leader->forward.xy;
		if (normalize2d_fast(direction) != 0.0f)
			return;
	}
	*direction = *g_real_math_unit_i2d;
}

// Returns the current behavior slot of a participant who has accepted, or NULL. Indices at or above the
// participant count are skipped even if occupied.
// @retail 0x1b1080
s_slot *actor_formation_get_member_slot(short participant_index, s_joint_control_view *formation)
{
	s_slot *result = NULL;

	if (participant_index >= 0 && participant_index < formation->participant_count)
	{
		s_joint_participant_view *entry = &formation->entries[participant_index];

		if (entry->actor_index != NONE && entry->status == _participant_accepted)
		{
			s_actor_view *actor = actor_get(entry->actor_index);

			if (actor->deepest_slot_index >= 0 && actor->deepest_slot_index < k_actor_behavior_depth)
				result = &actor->slots[actor->deepest_slot_index];
		}
	}
	return result;
}

// Returns the member's assigned place or NONE if its slot or assignment is missing.
// A follower starts without a place and loses its place when another member takes it.
// The lookup skips indices at or above the participant count.
// @retail 0x1b10e0
short actor_formation_get_place_index(short participant_index, s_joint_control_view *formation)
{
	short result = NONE;
	s_formation_slot *state = (s_formation_slot *)actor_formation_get_member_slot(participant_index, formation);

	if (state)
		result = state->position_index;
	return result;
}

// Claims the nearest available follower place and saves and returns its index, or NONE.
// On success, fills position if supplied. Modes 1 through 4 leave coordinates uninitialized.
// A holder found by the slot lookup keeps its place only if at least 0.1 units closer.
// The leader gets the first place without changing the slot or writing coordinates.
// @retail 0x1b1100
short actor_formation_choose_position(long actor_index, s_formation_slot *state, s_joint_control_view *formation, point2f const *origin,
	vector2f const *forward, vector2f const *left, point2f *position)
{
	s_actor_view *actor = actor_get(actor_index);
	short result;

	if (state->is_initiator)
	{
		result = k_formation_leader_place;
	}
	else
	{
		real distances[k_maximum_joint_participants];
		point2f points[k_maximum_joint_participants];
		real best_distance = k_formation_unavailable_distance;
		short best_index = NONE;
		short count = formation->participant_count;

		// Ignore places at or above participant_count, even if still claimed.
		for (short i = k_formation_first_follower; i < count; i++)
		{
			if (actor_formation_place_member(i, origin, forward, &points[i], formation->mode, left))
			{
				vector2f delta;

				// Modes 1 through 4 leave these coordinates uninitialized, as in the original.
				delta.i = actor->position.x - points[i].x;
				delta.j = actor->position.y - points[i].y;

				real distance = magnitude2d(&delta);

				distances[i] = distance;
				if (best_distance > distance)
				{
					best_index = i;
					best_distance = distance;
				}
			}
			else
			{
				distances[i] = k_formation_unavailable_distance;
			}
		}

		// Check whether another member already holds the nearest place.
		bool place_available = false;

		while (!place_available && best_index != NONE)
		{
			short holder_participant_index = NONE;

			for (short j = 0; j < k_maximum_joint_participants; j++)
			{
				s_formation_slot *other = (s_formation_slot *)actor_formation_get_member_slot(j, formation);

				if (other && other->position_index == best_index)
				{
					holder_participant_index = j;
					break;
				}
			}
			if (holder_participant_index == NONE)
			{
				place_available = true;
			}
			else
			{
				s_actor_view *other_actor = actor_get(formation->entries[holder_participant_index].actor_index);

				// Displace the holder unless it is closer by at least the claim margin.
				if (distance2d((point2f *)&other_actor->position, &points[best_index]) +
					k_formation_claim_margin > distances[best_index])
				{
					((s_formation_slot *)&other_actor->slots[other_actor->deepest_slot_index])->position_index = NONE;
					place_available = true;
				}
				else
				{
					// Remove the defended place and try the nearest one left.
					distances[best_index] = k_formation_unavailable_distance;
					best_index = NONE;
					best_distance = k_formation_unavailable_distance;
					for (short k = k_formation_first_follower; k < count; k++)
					{
						if (best_distance > distances[k])
						{
							best_distance = distances[k];
							best_index = k;
						}
					}
				}
			}
		}

		// Remember the choice even when the caller needs no coordinates.
		if (best_index >= 0 && best_index < k_maximum_joint_participants && position)
			*position = points[best_index];
		state->position_index = best_index;
		result = best_index;
	}
	return result;
}

// Returns true if the member's place permits fire. Modes 0 through 4 and the wedge leader always do.
// Wedge followers need a target at least 0.0001 units away horizontally, on their side or the center line,
// or with a forward dot product of at least 0.9. A zero left vector admits either side.
// For a wedge follower the console assumes a target exists. The port returns false without one.
// @retail 0x1b1970
bool actor_formation_can_fire(long actor_index, short place_index, short mode, vector2f const *forward,
	vector2f const *left)
{
	bool result = false;

	switch (mode)
	{
	case _formation_line:
	case _formation_unplaced_1:
	case _formation_unplaced_2:
	case _formation_unplaced_3:
	case _formation_unplaced_4:
		result = true;
		break;
	case _formation_wedge:
		if (place_index == k_formation_leader_place)
		{
			result = true;
		}
		else
		{
			s_actor_view *actor = actor_get(actor_index);
			PORT_BREAK_IF(actor->current_target_prop_ref_index == NONE); // alertness can outlast the target used to choose a side
			point3f *target = &prop_node_observation(prop_node_get(actor->current_target_prop_ref_index))->position;
			point2f direction;

			direction.x = target->x - actor->position.x;
			direction.y = target->y - actor->position.y;
			if (normalize2d(&direction) != 0.0f)
			{
				real forward_dot = forward->i * direction.x + forward->j * direction.y;

				if (place_index % 2 == 0)
					result = !(left->i * direction.x + left->j * direction.y > 0.0f) || forward_dot >= k_wedge_forward_fire_cosine;
				else
					result = !(left->i * direction.x + left->j * direction.y < 0.0f) || forward_dot >= k_wedge_forward_fire_cosine;
			}
		}
		break;
	}
	return result;
}

// Sets steering, aim, fire and crouch requests as the formation gathers and advances.
// No member requests fire while the formation gathers, even after arrival. During the advance,
// members at combat alertness or higher may fire if their place permits it.
// Followers steer toward their places only while the leader moves and the direction to the place
// gives a dot product of at least 0.5 with the leader's unnormalized horizontal forward vector.
// @retail 0x1b1a90
void __stdcall actor_behavior_formation_steer_and_aim(long actor_index, s_slot *slot, s_joint_control_view *formation)
{
	s_actor_view *actor = actor_get(actor_index);

	if (formation->entries[k_formation_leader_entry].actor_index == NONE)
		return;

	s_formation_slot *state = (s_formation_slot *)slot;
	s_actor_view *leader = actor_get(formation->entries[k_formation_leader_entry].actor_index);
	point2f const *origin = (point2f const *)&leader->position;
	vector2f forward;
	vector2f left;

	// Build the horizontal axes from the leader's current heading.
	forward.i = leader->forward.i;
	forward.j = leader->forward.j;
	normalize2d_fast(&forward);
	left.i = 0.0f - forward.j;
	left.j = forward.i;
	if (formation->is_ready_to_advance)
	{
		// Followers with a path request a stop even if the leader stands still. A moving follower
		// in forward flight gets a point to pass through.
		if (!state->is_initiator)
		{
			if (actor->has_valid_path)
				actor_hold_position(actor_index);
			if (leader->is_moving)
			{
				point3f point;

				if (actor_formation_place_member(state->position_index, origin, &forward, (point2f *)&point,
					formation->mode, &left))
				{
					point2f direction;

					direction.x = point.x - actor->position.x;
					direction.y = point.y - actor->position.y;
					normalize2d(&direction);
					// The dot product takes vectors. Normalization takes the same two components as a point.
					if (dot_product2d((vector2f const *)&leader->forward, (vector2f const *)&direction) <
						k_formation_steering_dot_minimum)
					{
						actor_hold_position(actor_index);
					}
					else
					{
						vector3f *movement_direction = &actor->direct_movement_vector;

						actor->has_direct_movement = true;
						movement_direction->i = direction.x;
						movement_direction->j = direction.y;
						movement_direction->k = 0.0f;
					}
				}
			}
		}

		// Check the firing lane at combat alertness or higher. Request a crouch at any alertness.
		if (actor->alert_state >= k_actor_combat_alertness)
		{
			if (state->position_index != NONE)
				actor->wants_to_fire = actor_formation_can_fire(actor_index, state->position_index, formation->mode, &forward, &left);
			else
				actor->wants_to_fire = false;
			actor->aiming_mode = _actor_aim_while_moving;
			actor->aiming_direction_type = _actor_direction_target;
		}
		actor->should_crouch_while_moving = true;
		actor->should_crouch_at_rest = true;
	}
	else
	{
		// Face the formation heading on route arrival, regardless of the assigned place.
		actor->arrival_radius_override = k_formation_arrival_radius;
		if (actor_get(actor_index)->route_status == k_route_arrived)
		{
			vector3f direction;

			// The heading fills the two horizontal components of the aim vector.
			actor_formation_get_direction(formation, (vector2f *)&direction);
			direction.k = 0.0f;
			actor->aiming_direction_type = _actor_direction_vector;
			actor->aiming_target.vector = direction;
			actor->requests_precise_facing = true;
			actor->aiming_mode = _actor_aim_while_moving;
		}
		else if (actor->alert_state >= k_actor_combat_alertness)
		{
			actor->wants_to_fire = false;
			actor->aiming_direction_type = _actor_direction_target;
			actor->aiming_mode = _actor_aim_while_moving;
		}
	}
}

// Gathers candidates of the same behavior class from the scripted group or, by default, the actor's
// squad. Returns the number added. The class selects the actor's list of behavior choices.
// The leader sends invitations only if at least two candidates join the list. Otherwise the leader
// leaves the formation.
// @retail 0x1b1d90
short __stdcall actor_behavior_formation_gather_candidates(long actor_index, long joint_index, s_slot *slot, long request_address)
{
	long count = 0;
	s_actor_view *actor = actor_get(actor_index);
	s_formation_slot *state = (s_formation_slot *)slot;
	s_ai_actor_iterator group_iterator;

	// Both iterators return actor records. The actor view exposes their behavior class.
	if (state->invite_ai_index != NONE)
	{
		ai_actor_iterator_new(state->invite_ai_index, &group_iterator);
		for (s_actor_view *other = (s_actor_view *)ai_actor_iterator_next(&group_iterator); other;
			other = (s_actor_view *)ai_actor_iterator_next(&group_iterator))
		{
			if (other != actor && actor->behavior_class == other->behavior_class &&
				joint_add_candidate(joint_index, group_iterator.actor_index, k_joint_invitation_priority, k_joint_default_invitation_score))
			{
				count++;
			}
		}
	}
	else if (actor->squad_index != NONE)
	{
		s_squad_actor_iterator squad_walk;

		squad_begin_member_walk(&squad_walk, actor->squad_index);
		s_actor_view *other;

		while ((other = (s_actor_view *)squad_actors_next(&squad_walk)) != NULL)
		{
			long candidate_actor_index = squad_walk.actor_index;
			if (other != actor && actor->behavior_class == other->behavior_class &&
				joint_add_candidate(joint_index, candidate_actor_index, k_joint_invitation_priority, k_joint_default_invitation_score))
			{
				count++;
			}
		}
	}
	return (short)count;
}

// The casts fit the handler's generic callbacks. In ai_joint_behaviors.cpp, joint_initiate
// uses the joint index from join and the count from gather_candidates. joint_update uses
// the result of move to decide whether this actor continues.
s_slot_joint_action_handler g_actor_behavior_formation =
{
	{
		{
			_behavior_hold_formation, _slot_action, 0, k_initial_decision_stamp, 0,
			actor_behavior_formation_priority, actor_behavior_formation_evaluate, joint_initiate, joint_leave, NONE, {0},
			0, 0, 0, 0, 0, 0, k_behavior_is_joint
		},
		joint_update, joint_tick, joint_update_controls
	},
	(t_slot_proc)actor_behavior_formation_join, 0, (t_slot_release)actor_behavior_formation_move, 0,
	actor_behavior_formation_steer_and_aim, (t_slot_proc4)actor_behavior_formation_gather_candidates,
	k_formation_minimum_participants, k_maximum_joint_participants, k_formation_invitation_seconds, 0
};

// Gather the formation and direct its advance. Return true to continue or wait.
// Without a scripted route, members gather around the leader's path location. With one, the vector
// from the start point to the end point is read as a position and they gather around that, not
// around the start point. This is a fault of the original.
// Once ready, the leader heads for the end point if valid. Otherwise it seeks a firing position
// with an approach under 50 units. A random fallback can be farther away.
// Return false if the leader is missing, this follower lacks a place or ground sector,
// or this actor cannot set a goal or adopt a firing position.
// @retail 0x1b13b0
bool __stdcall actor_behavior_formation_move(long own_actor_index, s_slot *slot, long formation_address)
{
	bool result = true;
	{
		s_actor_view *actor = actor_get(own_actor_index);
		s_formation_slot *state = (s_formation_slot *)slot;
		s_joint_control_view *formation = (s_joint_control_view *)formation_address;
		long leader_index = formation->entries[k_formation_leader_entry].actor_index;

		// Wait for the joint to start. Losing the leader ends the formation.
		if (leader_index == NONE)
		{
			result = false;
			goto done;
		}
		if (formation->state != _joint_active)
			goto done;
		if (formation->is_ready_to_advance)
		{
			// The leader checks only the end point. An unscripted formation leaves its reference
			// at zero, which names the first point in the first set if that point exists.
			if (!state->is_initiator || !actor->can_update_path)
				goto done;
			if (command_script_point_is_valid(formation->end_point_index))
			{
				s_scenario_script_point *destination = formation_script_point(formation->end_point_index);
				if (!actor_set_point_goal(own_actor_index, &destination->position, destination->sector_index, NONE, false))
					result = false;
				goto done;
			}

			// Remember the position on arrival and favor positions ahead within 30 units.
			if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) && actor_has_arrived(own_actor_index))
				actor_remember_firing_position(own_actor_index, actor->claimed_firing_position, false);
			s_firing_position_request request;
			memset(&request, 0, sizeof(request));
			request.type = _firing_position_search_squad_area;
			request.allows_random_fallback = true;
			request.prefers_forward_positions = true;
			request.maximum_distance = k_formation_advance_distance;
			byte *scratch = ai_scratch_buffer_get();
			long displaced_actor_index;
			bool has_valid_search_path;
			s_reference reference = actor_find_firing_position(own_actor_index, &request, NULL,
				&displaced_actor_index, scratch, &has_valid_search_path);
			reference = actor_adopt_firing_position(own_actor_index, reference, displaced_actor_index,
				scratch, has_valid_search_path, true);
			if (REFERENCE_EQUAL(reference, g_firing_position_none))
				result = false;
			ai_scratch_buffer_release(scratch);
			goto done;
		}
		else
		{
			s_actor_view *leader = actor_get(leader_index);
			s_path_node_position origin;
			vector2f heading;
			long origin_sector;
			bool has_script_route = false;

			// A point bound to a moving object travels with it. The route uses the world
			// direction between points. Without a route, the leader supplies the heading.
			if (formation->start_point_index != NONE && command_script_point_is_valid(formation->start_point_index) &&
				command_script_point_is_valid(formation->end_point_index))
			{
				s_scenario_script_point *start_point = formation_script_point(formation->start_point_index);
				s_path_node_position *end_point = &formation_script_point(formation->end_point_index)->position;
				vector3f route_vector;
				path_point_vector_between(&start_point->position, end_point, &route_vector);
				heading.i = route_vector.i;
				heading.j = route_vector.j;
				if (normalize2d(&heading.xy) == 0.0f)
					heading = *g_real_math_unit_i2d;
				// The original does not set origin on this path and goes on with route_vector, which lies in the same memory.
				PORT_SET(origin.point, route_vector.xyz);
				PORT_SET(origin.binding_index, NONE);
				origin_sector = start_point->sector_index;
				has_script_route = true;
			}
			else
			{
				actor_update_path_location(leader_index);
				origin = leader->path_location.point;
				heading.i = leader->forward.i;
				heading.j = leader->forward.j;
				if (normalize2d(&heading.xy) == 0.0f)
					heading = *g_real_math_unit_i2d;
				origin_sector = NONE;
			}

			// Place the formation in world space with its left axis across the heading.
			point3f world_origin;
			path_point_get_world_position(&origin, &world_origin);
			vector2f left;
			left.i = 0.0f - heading.j;
			left.j = heading.i;
			if (state->is_initiator)
			{
				/* Readiness requires a squared horizontal offset of at most 0.2 and a forward dot product
				   of at least 0.95. Only a scripted route requires the leader to pass these tests too. */
				bool is_everyone_ready = true;
				if (has_script_route)
				{
					real leader_offset_x = leader->position.x - world_origin.x;
					real leader_offset_y = leader->position.y - world_origin.y;
					if (leader_offset_y * leader_offset_y + leader_offset_x * leader_offset_x > k_formation_ready_distance_squared ||
						1.0 - dot_product2d(&heading, (vector2f const *)&leader->forward) > k_formation_heading_error_limit)
					{
						is_everyone_ready = false;
						if (actor->can_update_path && !actor_set_point_goal(own_actor_index, &origin, origin_sector, NONE, false))
							result = false;
					}
				}

				// Every accepted follower must have a place, be in position and face along the formation.
				if (is_everyone_ready)
				{
					for (short member_index = 0; member_index < k_maximum_joint_participants; ++member_index)
					{
						s_joint_participant_view *entry = &formation->entries[member_index];
						if (entry->status == _participant_accepted && entry->actor_index != own_actor_index)
						{
							short place_index = actor_formation_get_place_index(member_index, formation);
							if (place_index == NONE)
							{
								is_everyone_ready = false;
								break;
							}
							s_actor_view *member = actor_get(entry->actor_index);
							point2f member_place;
							if (actor_formation_place_member(place_index, (point2f *)&world_origin, &heading, &member_place,
								formation->mode, &left))
							{
								real member_offset_x = member->position.x - member_place.x;
								real member_offset_y = member->position.y - member_place.y;
								if (member_offset_y * member_offset_y + member_offset_x * member_offset_x >
									k_formation_ready_distance_squared ||
									1.0 - dot_product2d(&heading, (vector2f const *)&member->forward) >
									k_formation_heading_error_limit)
								{
									is_everyone_ready = false;
									break;
								}
							}
						}
					}
				}
				formation->is_ready_to_advance = is_everyone_ready;
				goto done;
			}

			// Followers keep their assignment until another member takes it.
			if (!actor->can_update_path)
				goto done;
			{
				point3f own_place;
				bool has_place = false;
				if (state->position_index == NONE)
				{
					if (actor_formation_choose_position(own_actor_index, state, formation, (point2f *)&world_origin, &heading,
						&left, (point2f *)&own_place) != NONE)
						has_place = true;
				}
				else
					has_place = actor_formation_place_member(state->position_index, (point2f *)&world_origin, &heading,
						(point2f *)&own_place, formation->mode, &left);
				if (!has_place)
				{
					result = false;
					goto done;
				}

				// Placement supplies only x and y. The ground search starts half a unit above the actor's height.
				// The sector identifies the walkable area at the landing point.
				own_place.z = actor->position.z;
				s_path_node_position ground_point;
				long ground_sector = path_find_sector_below(&own_place, &ground_point, pathfinding_get_current_block());
				if (ground_sector == NONE)
				{
					result = false;
					goto done;
				}
				if (!actor_set_point_goal(own_actor_index, &ground_point, ground_sector, NONE, false))
					result = false;
				goto done;
			}
		}
	}
done:
	return result;
}
