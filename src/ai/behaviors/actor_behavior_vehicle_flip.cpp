// @flags /O2 /arch:SSE /Gr
/* One actor or three try to turn an overturned vehicle upright (_behavior_vehicle_flip).
   They form a joint, the record of a behavior that several actors carry out together. An actor joins by
   accepting an invitation or starts a joint of its own and invites others from its clump, the group of
   nearby teammates. Each gets a place beside the vehicle, walks there and faces the push direction that
   all share. A flip request goes to the vehicle when the ready count equals the participant count.
   Start at actor_behavior_vehicle_flip_move, which moves one actor into place and requests a flip. The functions before
   it find the places to push from and form the group. Those after it set the aim, choose whom to invite and
   forget a vehicle or a position that is gone. */

#include "unit_request_dispatch.h"
#include "base_definitions.h"
#include "props.h"
#include "slot_handler.h"
#include "actor_behavior.h"
#include "actor_vehicle_slots.h"
#include "actor_path_maneuvers.h"
#include "vehicle_tag_definition.h"
#include "object_datum.h"
#include "path_sector_traces.h"
#include "unit_requests.h"
#include "actor_movement_goals.h"
#include "real_math_types.h"
#include <math.h>
#include "layout_checks.h"

#include "actor_behavior_vehicle_flip.h"
#include "path_node_bindings.h"
#include "simulation_entity_create.h"
#include "vehicle_overturn_test.h"
#include "vector_magnitudes.h"
#include "pathfinding_surfaces.h"
#include "actor_props.h"
#include "ai_path_locations.h"
#include "actor_path_movement.h"
#include "actor_path_planning.h"
#include "vehicle_approach.h"

enum
{
	/* The places beside the vehicle. The first actor takes the center. */
	_flip_center = 0,
	_flip_forward = 1,
	_flip_rear = 2,
	k_flip_place_count = 3,
	k_flip_solo_count = 1,
	k_flip_on_foot_mask = 0x7fc /* Alert states 2 through 9 on foot. */
};

#define k_flip_clearance_fraction 0.8f
#define k_flip_place_spacing 0.5f
#define k_flip_speed_limit 0.2f
#define k_flip_place_radius 0.4f
#define k_flip_facing_cosine 0.95f
#define k_flip_arrival_radius 0.2f
#define k_flip_invitation_radius 10.0f
#define k_flip_invitation_bias 0.1f
#define k_flip_invitation_seconds 0.2f

// What the group shares about the flip: the vehicle, how many actors are ready and required, the push
// direction and the number of the next free place. All places have the same push direction.
struct s_vehicle_flip_shared
{
	long object_index;
	short ready_count;
	short required_count;
	vector3f push_direction;
	short next_place_index;
};

// The joint as this behavior reads it. The joint callbacks pass a generic record, in which the data of
// the behavior follows the participant list. Each actor keeps its own place in its s_vehicle_flip_slot.
struct s_vehicle_flip_joint
{
	short salt;
	short state;
	joint_participant participants[k_maximum_joint_participants];
	short participant_count;
	byte unknown7e[2];
	s_vehicle_flip_shared shared;
};
CHECK_OFFSET(s_vehicle_flip_joint, participant_count, 0x7c);
CHECK_OFFSET(s_vehicle_flip_joint, shared, 0x80);
CHECK_OFFSET(s_vehicle_flip_joint, shared.required_count, 0x86);
CHECK_OFFSET(s_vehicle_flip_joint, shared.push_direction, 0x88);
CHECK_OFFSET(s_vehicle_flip_joint, shared.next_place_index, 0x94);

// Tests whether there is room to push the vehicle from one side and gives the point of the wanted place.
// Returns true if the actor has vehicle settings and the ground traces find room for all required places. This
// does not guarantee a route. The direction is converted from world space to the coordinates of the object node that
// point is bound to, if any. _flip_center lies 80% of the clearance radius from point along the converted direction.
// Without check_sides, use _flip_center for place_index when requesting either output.
// With check_sides, _flip_forward and _flip_rear must be clear too, 0.5 units each way from the center along the
// vehicle's horizontal forward axis. On success the optional outputs receive the selected point and its sector, a patch
// of walkable ground.
// @retail 0x1bd400
bool vehicle_flip_trace_position(long object_index, long actor_index, s_path_node_position const *point,
	long sector_index, vector3f const *direction, short place_index, bool check_sides,
	s_path_node_position *out_point, long *out_sector)
{
	s_slot_object_view *object = object_get(object_index);
	bool result = false;
	s_character_vehicle_entry *settings = actor_get_character_vehicle_entry(actor_index, object->tag_index);
	vector3f local_direction;
	s_path_trace_result traces[k_flip_place_count];
	// As in the original, the trace converts the direction a second time. The shared push uses the first conversion.
	path_node_vector_from_world(point->binding_index, direction, &local_direction);
	if (settings)
	{
		real distance = settings->clearance_radius * k_flip_clearance_fraction;
		s_structure_bsp_tag *structure = g_loaded_level_section;
		s_pathfinding_data *pathfinding = NULL;
		if (structure->pathfinding_count > 0)
			pathfinding = structure->pathfinding;
		if (!path_trace_sectors(pathfinding, &point->point, sector_index, NONE, &local_direction, distance, NULL,
			&traces[_flip_center]))
		{
			// A group needs both side positions even when this actor takes the center.
			if (check_sides)
			{
				path_node_vector_from_world(point->binding_index, &object->forward, &local_direction);
				local_direction.k = 0.0f;
				if (vector3f_normalize_get_length(&local_direction) != 0.0f)
				{
					pathfinding = pathfinding_get_current_block();
					if (!path_trace_sectors(pathfinding, &traces[_flip_center].point, traces[_flip_center].sector_index,
						NONE, &local_direction, k_flip_place_spacing, NULL, &traces[_flip_forward]))
					{
						local_direction.i *= -1.0f;
						local_direction.j *= -1.0f;
						local_direction.k *= -1.0f;
						pathfinding = pathfinding_get_current_block();
						result = !path_trace_sectors(pathfinding, &traces[_flip_center].point, traces[_flip_center].sector_index,
							NONE, &local_direction, k_flip_place_spacing, NULL, &traces[_flip_rear]);
					}
				}
			}
			else
				result = true;
			if (result)
			{
				if (out_point)
				{
					out_point->point = traces[place_index].point;
					out_point->binding_index = point->binding_index;
				}
				if (out_sector)
					*out_sector = traces[place_index].sector_index;
			}
		}
	}
	return result;
}

/* Tells whether the object's speed is under 0.2. */
// @retail 0x1bd3b0
bool object_is_nearly_still(long object_index)
{
	bool result = false;

	if (magnitude3d(&object_get(object_index)->velocity) < k_flip_speed_limit)
		result = true;
	return result;
}

// Chooses the side of the vehicle to push from. Returns true if either side offers the actor its
// assigned push position. Tries the side the roof faces first, then the opposite one.
// Success saves the position and sector and points the shared push direction from that side back
// at the vehicle. The shared direction is converted from world space only once. The trace converts
// its own copy again. Failure clears the push position flag.
// @retail 0x1bd610
bool vehicle_flip_choose_side(s_vehicle_flip_place *place, long actor_index, s_vehicle_flip_shared *shared)
{
	bool is_found = false;
	s_slot_object_view *vehicle = object_get(place->vehicle_index);
	// The actor's record of the vehicle (its prop reference) can lack a ground sector even after an update.
	long prop_ref_index = actor_resolve_object_prop(place->vehicle_index, actor_index, false);
	if (prop_ref_index != NONE)
	{
		s_prop_observation_view *prop_sighting = prop_node_observation(prop_node_get(prop_ref_index));
		prop_update_path_location(prop_ref_index);
		if (prop_sighting->sector_index != NONE)
		{
			// Use the side axis if the roof points nearly straight up or down.
			// Keep byte addressing so the cross product uses the same scalar loads.
			vector3f const *vehicle_up = (vector3f const *)((byte *)vehicle + (long)offsetof(s_object_common_datum, up));
			vector3f direction = *vehicle_up;
			direction.k = 0.0f;
			if (vector3f_normalize_get_length(&direction) == 0.0f)
			{
				real up_j = vehicle_up->j;
				direction.i = up_j * vehicle->forward.k - vehicle->forward.j * vehicle_up->k;
				direction.j = vehicle->forward.i * vehicle_up->k - vehicle->forward.k * vehicle_up->i;
				direction.k = vehicle->forward.j * vehicle_up->i - vehicle->forward.i * vehicle_up->j;
			}
			path_node_vector_from_world(prop_sighting->path_position.binding_index, &direction, &direction);
			s_path_node_position flip_push_place;
			long push_sector_index;
			is_found = vehicle_flip_trace_position(place->vehicle_index, actor_index, &prop_sighting->path_position,
				prop_sighting->sector_index, &direction, place->place_index,
				shared->required_count > k_flip_solo_count, &flip_push_place, &push_sector_index);
			// The opposite side may have more room.
			if (!is_found)
			{
				direction.i = direction.i * -1.0f;
				direction.j = direction.j * -1.0f;
				direction.k = direction.k * -1.0f;
				is_found = vehicle_flip_trace_position(place->vehicle_index, actor_index, &prop_sighting->path_position,
					prop_sighting->sector_index, &direction, place->place_index,
					shared->required_count > k_flip_solo_count, &flip_push_place, &push_sector_index);
			}
			if (is_found)
			{
				place->approach_goal = flip_push_place;
				place->sector_index = push_sector_index;
				shared->push_direction.i = direction.i * -1.0f;
				shared->push_direction.j = direction.j * -1.0f;
				shared->push_direction.k = direction.k * -1.0f;
			}
		}
	}
	if (is_found)
		place->has_push_position = true;
	else
		place->has_push_position = false;
	return is_found;
}

// Returns k_vehicle_invitation_priority if the actor has an unexpired invitation to flip a vehicle, or zero otherwise.
// @retail 0x1bd850
short __stdcall actor_behavior_vehicle_flip_priority(long actor_index)
{
	s_slot_entry_iterator iterator;
	short result = k_actor_priority_none;

	iterator.actor_index = actor_index;
	iterator.reference.block_or_type = _behavior_vehicle_flip;
	iterator.reference.entry_index = NONE;
	if (joint_next_unexpired_invitation(&iterator))
		result = k_vehicle_invitation_priority;
	return result;
}

// Joins or starts a flip group and returns the index of its joint, or NONE. The actor needs a tracked target.
// Without a specified vehicle it can accept any unexpired flip invitation but cannot start a group.
// A positive AI hazard rank requires three actors. Other ranks require one.
// @retail 0x1bd890
long __stdcall actor_behavior_vehicle_flip_join(long actor_index, s_slot *slot)
{
	s_vehicle_flip_slot *state = (s_vehicle_flip_slot *)slot;
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;
	long object_index = NONE;

	if (state->place.flags & k_flip_has_vehicle_flag)
		object_index = state->place.vehicle_index;
	if (actor->current_target_prop_ref_index != NONE && prop_node_view(prop_node_get(actor->current_target_prop_ref_index)))
	{
		s_slot_entry_iterator iterator;
		s_joint_invitation *entry;

		iterator.actor_index = actor_index;
		iterator.reference.block_or_type = _behavior_vehicle_flip;
		iterator.reference.entry_index = NONE;
		// Prefer an invitation for this vehicle before creating a joint.
		for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
		{
			if ((object_index == NONE ||
				((s_vehicle_flip_joint *)joint_state_get(entry->joint_index))->shared.object_index == object_index) &&
				joint_accept_invitation(actor_index, iterator.reference.entry_index, &state->joint))
			{
				result = entry->joint_index;
				break;
			}
		}
		if (result == NONE)
		{
			if (object_index == NONE)
				goto done;
			long created = joint_create(actor_index);
			if (created != NONE)
			{
				state->joint.is_initiator = true;
				state->joint.joint_index = created;
			}
			result = created;
		}
		if (result != NONE)
		{
			s_vehicle_flip_joint *joint = (s_vehicle_flip_joint *)joint_state_get(result);

			// Only the initiator sets the group size and resets the place counter.
			if (state->joint.is_initiator)
			{
				joint->shared.object_index = object_index;
				joint->shared.ready_count = 0;
				joint->shared.next_place_index = _flip_center;
				joint->shared.required_count = (((s_vehicle_tag_definition *)
					g_tag_instances[object_get(object_index)->tag_index & k_tag_index_mask].bytes)->ai_hazard_rank > 0) ?
					k_flip_place_count : k_flip_solo_count;
			}
			state->place.flags = (state->place.flags & ~(long)k_flip_progress_flags) | (long)k_flip_has_vehicle_flag;
			state->place.vehicle_index = joint->shared.object_index;
			state->place.signed_place_index = NONE;
		}
	}
done:
	return result;
}

// Decides whether the flip goes on. Returns the continue result if both vehicle indices are present,
// enough actors take part and the joint's vehicle is overturned. Otherwise marks the joint for
// termination and returns the none result. The count is checked even while invitations are open,
// so a flip that requires three actors ends if any participant evaluates it before both guests join.
// @retail 0x1bda60
short __stdcall actor_behavior_vehicle_flip_evaluate(long actor_index, s_slot *slot, bool candidate_slot_byte)
{
	short result = g_actor_behavior_result_continue;
	s_vehicle_flip_slot *state = (s_vehicle_flip_slot *)slot;
	s_vehicle_flip_joint *joint = (s_vehicle_flip_joint *)joint_state_get(state->joint.joint_index);

	if (!(joint->shared.object_index != NONE && state->place.vehicle_index != NONE &&
		joint->participant_count >= joint->shared.required_count && vehicle_is_overturned(joint->shared.object_index)))
	{
		joint->state = _joint_ending;
		result = g_actor_behavior_result_none;
	}
	return result;
}

// Reading the short through its address keeps the flag updates in their original order.
#define FLIP_FLAGS(place) (*(short *)((byte *)(place) + (long)offsetof(s_vehicle_flip_place, flags)))

// Moves the actor into place and returns true while the flip attempt can continue.
// A missing vehicle, failure to find a push position or a rejected movement goal returns false.
// Failure to find an approach point or rejection of the flip request leaves the attempt running.
// In place, the actor becomes ready when its forward vector dotted with the push direction
// exceeds 0.95. Turning away preserves readiness. Losing the position clears it.
// At vehicle speeds of 0.2 or more the actor gives up its position but keeps its place number.
// @retail 0x1bdad0
bool __stdcall actor_behavior_vehicle_flip_move(long actor_index, s_slot *slot, long joint_address)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_flip_joint *joint = (s_vehicle_flip_joint *)joint_address;
	s_vehicle_flip_shared *shared = &joint->shared;
	s_vehicle_flip_place *place = &((s_vehicle_flip_slot *)slot)->place;
	long object_index = shared->object_index;

	if (object_index == NONE || ((s_vehicle_flip_slot *)slot)->place.vehicle_index == NONE)
	{
		result = false;
		goto done;
	}
	{
		// Assign places on each actor's first update once invitations close.
		if (place->signed_place_index == NONE)
		{
			if (joint->state == _joint_active)
				place->place_index = shared->next_place_index++;
			if (place->signed_place_index == NONE)
				goto done;
		}
		{
			object_index = shared->object_index;
			bool nearly_still = object_is_nearly_still(object_index);

			// Below the speed limit the actor can take its place and turn to push.
			if (nearly_still)
			{
				if (FLIP_FLAGS(place) & k_flip_has_push_position_flag)
				{
					if (!(FLIP_FLAGS(place) & k_flip_in_place_flag))
					{
						long prop_ref_index = actor_resolve_object_prop(object_index, actor_index, false);
						real distance = path_point_distance(&actor->path_location.point,
							&place->approach_goal);
						// Contact near the push position can count as arrival before the route finishes. An actor that
						// was in place earlier only has to come near its position again. It drops its movement goal
						// if contact has not already counted as arrival. The full prop reference names the event.
						// The node lookup stays to match the original
						// code.
						if (prop_ref_index != NONE &&
							((s_prop_ref *)prop_node_get(prop_ref_index))->recent_event_type == _prop_event_contact &&
							distance < k_flip_place_radius)
							FLIP_FLAGS(place) |= (long)k_flip_arrival_flags;
						if (!(FLIP_FLAGS(place) & k_flip_in_place_flag) &&
							(FLIP_FLAGS(place) & k_flip_was_in_place_flag) && distance < k_flip_place_radius)
						{
							FLIP_FLAGS(place) |= (long)k_flip_in_place_flag;
							actor_reset_movement_goal(actor_index);
						}
						if (actor_has_arrived(actor_index))
							FLIP_FLAGS(place) |= (long)k_flip_arrival_flags;
					}
					vector3f const *direction = &shared->push_direction;
					if ((FLIP_FLAGS(place) & k_flip_in_place_flag) && actor->forward.k * direction->k +
						actor->forward.j * direction->j + actor->forward.i * direction->i > k_flip_facing_cosine &&
						!(FLIP_FLAGS(place) & k_flip_ready_flag))
					{
						shared->ready_count++;
						FLIP_FLAGS(place) |= (long)k_flip_ready_flag;
					}
				}
				else
				{
					FLIP_FLAGS(place) &= ~(long)k_flip_in_place_flag;
					if (FLIP_FLAGS(place) & k_flip_ready_flag)
					{
						shared->ready_count--;
						FLIP_FLAGS(place) &= ~(long)k_flip_ready_flag;
					}
				}

				// Departures reduce the participant count but leave the ready count unchanged.
				if (shared->ready_count == joint->participant_count)
				{
					s_unit_request request;
					request.type = _unit_request_vehicle_flip;
					request.vehicle_flip.flipper_index = actor->unit_index;
					unit_request_dispatch(place->vehicle_index, &request);
				}
			}
			else
			{
				if (FLIP_FLAGS(place) & k_flip_ready_flag)
				{
					shared->ready_count--;
					FLIP_FLAGS(place) &= ~(long)k_flip_ready_flag;
				}
				FLIP_FLAGS(place) &= ~((long)k_flip_in_place_flag | (long)k_flip_has_push_position_flag);
			}

			// Recheck the chosen side and the approach before setting the goal.
			if (actor->can_update_path && nearly_still && !(FLIP_FLAGS(place) & k_flip_in_place_flag))
			{
				if (!vehicle_flip_choose_side(place, actor_index, shared))
				{
					result = false;
					goto done;
				}
				point3f world;
				s_path_node_position destination;
				long sector_index;
				bool is_detour = false;
				path_point_get_world_position(&place->approach_goal, &world);
				// A detour drops the request to ignore the vehicle but keeps the push position
				// as the requested goal. A nearby existing goal can retain its old options.
				if (vehicle_find_approach_point(actor_index, place->vehicle_index, &world,
					&destination, &sector_index, false, &is_detour))
				{
					result = actor_set_point_goal(actor_index, &place->approach_goal, place->sector_index,
						is_detour ? NONE : place->vehicle_index, false);
					if (!result)
						actor_get(actor_index)->can_update_path = false;
				}
			}
		}
	}
done:
	return result;
}

#undef FLIP_FLAGS

// Sets the actor's aim, gaze and firing requests according to the stage of the flip.
// While invitations are open the actor aims at its target and requests fire at
// k_actor_combat_alertness or above.
// On its way it looks at the vehicle. In place it requests precise facing along the push direction.
// @retail 0x1bdd70
void __stdcall actor_behavior_vehicle_flip_control(long actor_index, s_slot *slot, s_joint_control_view *shared_joint)
{
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_flip_slot *state = (s_vehicle_flip_slot *)slot;
	s_actor_joint_target *target = &joint_state_get(state->joint.joint_index)->target;

	if (shared_joint->state == _joint_inviting)
	{
		actor->aiming_mode = _actor_aim_requested;
		actor->aiming_direction_type = _actor_direction_target;
		if (actor->alert_state >= k_actor_combat_alertness)
		{
			actor->wants_to_fire = true;
			actor->aiming_mode = _actor_aim_while_moving;
			actor->aiming_direction_type = _actor_direction_target;
		}
	}
	else if ((state->place.flags & k_flip_in_place_flag) && (state->place.flags & k_flip_has_push_position_flag))
	{
		actor->aiming_mode = _actor_aim_while_moving;
		actor->aiming_direction_type = _actor_direction_vector;
		// The joint's target.push_direction and shared.push_direction are the same bytes at 0x88.
		actor->aiming_target.point = target->push_direction;
		actor->requests_precise_facing = true;
		actor->arrival_radius_override = k_flip_arrival_radius;
	}
	else
	{
		actor->looking_mode = _actor_look_requested;
		actor->looking_direction_type = _actor_direction_object;
		actor->looking_target.object_index = state->place.vehicle_index;
		actor->unused_look_parameter = NONE;
	}
}

// Lists the actors to invite to a group flip and returns how many it added. Only other members of the
// actor's clump qualify. They must be less than 10 units from the vehicle. Closer members score higher.
// @retail 0x1bde80
short __stdcall actor_behavior_vehicle_flip_gather_candidates(long actor_index, long joint_index, long unused_behavior, long unused_request)
{
	long count = 0;
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_flip_joint *joint = (s_vehicle_flip_joint *)joint_state_get(joint_index);
	point3f position;

	object_get_world_position(joint->shared.object_index, &position);
	if (joint->shared.required_count > k_flip_solo_count)
	{
		s_clump_member_iterator iterator;
		s_actor_view *other;
		iterator.next_index = clump_get_by_index(actor->clump_index)->first_actor_index;
		iterator.index = NONE;

		while ((other = clump_next_member(&iterator)) != 0)
		{
			if (other != actor)
			{
				vector3f delta;
				vector3d_from_points3d(&other->position, &position, &delta);
				real distance = (real)sqrt(delta.j * delta.j + (delta.i * delta.i + delta.k * delta.k));

				if (k_flip_invitation_radius > distance && joint_add_candidate(joint_index, iterator.index,
					k_vehicle_invitation_priority, 1.0f / (distance + k_flip_invitation_bias)))
					count++;
			}
		}
	}
	return (short)count;
}

// Forgets the vehicle, in the actor's own state and in the joint, when that object is deleted.
// The joint's target.object_or_leader_index and shared.object_index are the same field at 0x80.
// @retail 0x1bdfd0
void __stdcall actor_behavior_vehicle_flip_release(long actor_index, s_slot *slot, long deleted_object_index)
{
	s_vehicle_flip_slot *state = (s_vehicle_flip_slot *)slot;
	s_actor_joint_state *joint = joint_state_get(state->joint.joint_index);

	if (((state->place.flags & k_flip_has_vehicle_flag) && state->place.vehicle_index == deleted_object_index) ||
		joint->target.object_or_leader_index == deleted_object_index)
	{
		state->place.vehicle_index = NONE;
		state->place.flags &= ~((long)k_flip_has_vehicle_flag | (long)k_flip_has_push_position_flag);
		joint->target.object_or_leader_index = NONE;
	}
}

// Forgets the position of the actor's place when the stored locations in the level are cleared.
// @retail 0x1be020
void __stdcall actor_behavior_vehicle_flip_reset(long actor_index, s_slot *slot)
{
	s_vehicle_flip_slot *state = (s_vehicle_flip_slot *)slot;

	state->place.flags &= ~(long)k_flip_has_push_position_flag;
	state->place.sector_index = 0;
}

// Alert states 2 to 9, on foot. The handler gets this mask at startup, as in the original.
long g_actor_behavior_vehicle_flip_mask = k_flip_on_foot_mask;

// The callbacks and limits of the vehicle flip behavior. One actor starts the joint. A positive AI
// hazard rank requires three actors, otherwise one. The minimum of one below holds for every vehicle.
// The evaluate callback checks for the three. A group has at most three actors, its leader included.
// Recruitment rejects guests beyond that, but they count until they leave.
// Invitations last 0.2 seconds rounded to ticks, at least two ticks.
// The slot table declares void callbacks. The joint code uses their return values for the
// joint index, the movement result and the number of candidates.
s_slot_joint_action_handler g_actor_behavior_vehicle_flip =
{
	{
		{
			_behavior_vehicle_flip, _slot_action, 0, k_initial_decision_stamp, 0,
			actor_behavior_vehicle_flip_priority, actor_behavior_vehicle_flip_evaluate, joint_initiate, joint_leave, _behavior_top, {0},
			0, 0, actor_behavior_vehicle_flip_release, actor_behavior_vehicle_flip_reset, 0, 0, k_behavior_is_joint
		},
		joint_update, joint_tick, joint_update_controls
	},
	(t_slot_proc)actor_behavior_vehicle_flip_join, 0, (t_slot_release)actor_behavior_vehicle_flip_move,
	slot_release_nothing, actor_behavior_vehicle_flip_control, (t_slot_proc4)actor_behavior_vehicle_flip_gather_candidates,
	k_vehicle_minimum_participants, k_flip_place_count, k_flip_invitation_seconds, 0
};
static c_slot_mask_initializer actor_vehicle_flip_initialize_mask(
	g_actor_behavior_vehicle_flip.base.head.mask, g_actor_behavior_vehicle_flip_mask);
