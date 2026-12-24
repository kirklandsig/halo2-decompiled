// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "path_sector_traces.h"
#include "unit_requests.h"
#include "actor_movement_goals.h"
#include "real_math_types.h"
#include <math.h>

/* slot type 0x5d */

struct s_slot_5d
{
	s_slot_header header;
	bool active;
	byte unknown0d[3];
	long element_index;
	byte unknown14[0x1c - 0x14];
	short flags;
	byte unknown1e[2];
	long vehicle_index;
	short place_index;
	byte unknown26[0x38 - 0x26];
	long sector_index;
	byte unknown3c[0x40 - 0x3c];
};

short __stdcall actor_behavior_vehicle_flip_priority(long actor_index);
short __stdcall actor_behavior_vehicle_flip_evaluate(long actor_index, s_slot *slot, bool active);
long __stdcall actor_behavior_vehicle_flip_join(long actor_index, s_slot *slot);
bool __stdcall actor_behavior_vehicle_flip_move(long actor_index, s_slot *slot, long index);
short __stdcall actor_behavior_vehicle_flip_invite(long actor_index, long joint_index, long a, long b);
point3f *object_get_world_position(long object_index, point3f *result);

/* an element of g_joint_states as slot type 0x5d sees it */
struct s_5d_element
{
	short unknown00;
	short state;
	byte unknown04[0x7c - 0x4];
	short participant_count;
	byte unknown7e[2];
	long object_index;
	short ready_count;
	short required_count;
	byte unknown88[0x94 - 0x88];
	short next_place_index;
};

/* the tag of the object a slot 0x5d joint is about */
struct s_5d_object_tag
{
	byte unknown000[0x244];
	short vehicle_class;
};

__declspec(noinline) bool vehicle_is_overturned(long object_index);

real vector3f_normalize_get_length(vector3f *v);
long pathfinding_get_current_block(void);

struct s_trace_path_globals
{
	byte unknown00[0xc4];
	long count;
	s_pathfinding_data *first;
};

// Finds a walkable point beside the vehicle in a direction, with room to its sides for more helpers.
// @retail 0x1bd400
bool vehicle_flip_trace_position(long object_index, long actor_index, s_path_node_position const *point,
	long node_index, vector3f const *direction, short selected, bool check_sides,
	s_path_node_position *out_point, long *out_node)
{
	s_slot_object_view *object = object_get(object_index);
	bool result = false;
	s_tag_element *element = actor_get_character_vehicle_entry(actor_index, object->tag_index);
	vector3f local_direction;
	s_sector_trace_result traces[3];
	path_node_vector_from_world(point->output_index, direction, &local_direction);
	if (element)
	{
		real distance = *(real *)((byte *)element + 0x14) * 0.8f;
		s_trace_path_globals *globals = (s_trace_path_globals *)g_loaded_level_section;
		s_pathfinding_data *pathfinding = NULL;
		if (globals->count > 0)
			pathfinding = globals->first;
		if (!path_trace_sectors(pathfinding, &point->point, node_index, NONE, &local_direction, distance, NULL,
			(s_path_trace_result *)&traces[0]))
		{
			if (check_sides)
			{
				path_node_vector_from_world(point->output_index, &object->forward, &local_direction);
				local_direction.k = 0.0f;
				if (vector3f_normalize_get_length(&local_direction) != 0.0f)
				{
					pathfinding = (s_pathfinding_data *)pathfinding_get_current_block();
					if (!path_trace_sectors(pathfinding, &traces[0].point, traces[0].sector_index,
						NONE, &local_direction, 0.5f, NULL, (s_path_trace_result *)&traces[1]))
					{
						local_direction.i *= -1.0f;
						local_direction.j *= -1.0f;
						local_direction.k *= -1.0f;
						pathfinding = (s_pathfinding_data *)pathfinding_get_current_block();
						result = !path_trace_sectors(pathfinding, &traces[0].point, traces[0].sector_index,
							NONE, &local_direction, 0.5f, NULL, (s_path_trace_result *)&traces[2]);
					}
				}
			}
			else
				result = true;
			if (result)
			{
				if (out_point)
				{
					out_point->point = traces[selected].point;
					out_point->output_index = point->output_index;
				}
				if (out_node)
					*out_node = traces[selected].sector_index;
			}
		}
	}
	return result;
}

/* the object's velocity is under 0.2 */
// @retail 0x1bd3b0
bool object_is_nearly_still(long object_index)
{
	bool result = false;

	if (magnitude3d(&object_get(object_index)->velocity) < 0.2f)
		result = true;
	return result;
}

struct s_vehicle_flip_place
{
    union
    {
        byte field_0;
        struct
        {
            word : 4;
            word has_push_position : 1;
            word : 11;
        };
    };
    byte field_2[2];
    long vehicle_index;
    word place_index;
    byte field_a[2];
    s_path_node_position approach_goal;
    long sector_index;
};

typedef char assert_1bd610_size[(sizeof(s_vehicle_flip_place) == 0x20) ? 1 : -1];

struct s_vehicle_flip_side
{
    byte field_0[6];
    short required_count;
    vector3f push_direction;
};

long actor_resolve_object_prop(long object_index, long actor_index, bool create);
void __stdcall prop_update_path_location(long arg_0);

// Chooses the side of the overturned vehicle to push from and the actor's place on it.
// @retail 0x1bd610
bool vehicle_flip_choose_side(s_vehicle_flip_place *arg_0, long arg_1, s_vehicle_flip_side *arg_2)
{
    bool local_0 = false;
    s_slot_object_view *local_1 = object_get(arg_0->vehicle_index);
    long local_2 = actor_resolve_object_prop(arg_0->vehicle_index, arg_1, false);
    if (local_2 != NONE)
    {
        s_prop_state_view *local_3 = prop_node_state(prop_node_get(local_2));
        prop_update_path_location(local_2);
        if (*(long *)((byte *)local_3 + 0x44) != NONE)
        {
            vector3f const *local_4 = (vector3f const *)((byte *)local_1 + 0x7c);
            vector3f local_5 = *local_4;
            local_5.k = 0.0f;
            if (vector3f_normalize_get_length(&local_5) == 0.0f)
            {
                real up_j = local_4->j;
                local_5.i = up_j * local_1->forward.k - local_1->forward.j * local_4->k;
                local_5.j = local_1->forward.i * local_4->k - local_1->forward.k * local_4->i;
                local_5.k = local_1->forward.j * local_4->i - local_1->forward.i * local_4->j;
            }
            path_node_vector_from_world(local_3->location.output_index, &local_5, &local_5);
            s_path_node_position local_6;
            long local_7;
            local_0 = vehicle_flip_trace_position(arg_0->vehicle_index, arg_1, &local_3->location,
                *(long *)((byte *)local_3 + 0x44), &local_5, arg_0->place_index,
                arg_2->required_count > 1, &local_6, &local_7);
            if (!local_0)
            {
                local_5.i = local_5.i * -1.0f;
                local_5.j = local_5.j * -1.0f;
                local_5.k = local_5.k * -1.0f;
                local_0 = vehicle_flip_trace_position(arg_0->vehicle_index, arg_1, &local_3->location,
                    *(long *)((byte *)local_3 + 0x44), &local_5, arg_0->place_index,
                    arg_2->required_count > 1, &local_6, &local_7);
            }
            if (local_0)
            {
                arg_0->approach_goal = local_6;
                arg_0->sector_index = local_7;
                arg_2->push_direction.i = local_5.i * -1.0f;
                arg_2->push_direction.j = local_5.j * -1.0f;
                arg_2->push_direction.k = local_5.k * -1.0f;
            }
        }
    }
    if (local_0)
        arg_0->has_push_position = true;
    else
        arg_0->has_push_position = false;
    return local_0;
}

// Returns the priority for accepting an invitation to turn a vehicle upright.
// @retail 0x1bd850
short __stdcall actor_behavior_vehicle_flip_priority(long actor_index)
{
	s_slot_entry_iterator iterator;
	short result = 0;

	iterator.actor_index = actor_index;
	iterator.reference.block_or_type = 0x5d;
	iterator.reference.entry_index = NONE;
	if (joint_next_unexpired_invitation(&iterator))
		result = 3;
	return result;
}

// Accepts such an invitation or starts a joint; some vehicles need three actors, others one.
// @retail 0x1bd890
long __stdcall actor_behavior_vehicle_flip_join(long actor_index, s_slot *slot)
{
	s_slot_5d *state = (s_slot_5d *)slot;
	s_actor_view *actor = actor_get(actor_index);
	long result = NONE;
	long object_index = NONE;

	if (state->flags & 1)
		object_index = state->vehicle_index;
	if (actor->prop_index != NONE && prop_node_view(prop_node_get(actor->prop_index)))
	{
		s_slot_entry_iterator iterator;
		s_slot_memory_entry *entry;

		iterator.actor_index = actor_index;
		iterator.reference.block_or_type = 0x5d;
		iterator.reference.entry_index = NONE;
		for (entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
		{
			if ((object_index == NONE || ((s_5d_element *)element_502424_get(entry->joint_index))->object_index == object_index) &&
				joint_accept_invitation(actor_index, iterator.reference.entry_index, (s_joint_behavior_state *)slot))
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
				state->active = true;
				state->element_index = created;
			}
			result = created;
		}
		if (result != NONE)
		{
			s_5d_element *element = (s_5d_element *)element_502424_get(result);

			if (state->active)
			{
				element->object_index = object_index;
				element->ready_count = 0;
				element->next_place_index = 0;
				element->required_count = (((s_5d_object_tag *)g_tag_instances[object_get(object_index)->tag_index & 0xffff].bytes)->vehicle_class > 0) ? 3 : 1;
			}
			state->flags = (state->flags & ~0x1e) | 1;
			state->vehicle_index = element->object_index;
			state->place_index = NONE;
		}
	}
done:
	return result;
}
// Ends when the vehicle is gone or upright again, or too few actors take part.
// @retail 0x1bda60
short __stdcall actor_behavior_vehicle_flip_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_continue;
	s_slot_5d *state = (s_slot_5d *)slot;
	s_5d_element *element = (s_5d_element *)element_502424_get(state->element_index);

	if (!(element->object_index != NONE && state->vehicle_index != NONE && element->participant_count >= element->required_count &&
		vehicle_is_overturned(element->object_index)))
	{
		element->state = 2;
		result = g_actor_behavior_result_none;
	}
	return result;
}

void actor_reset_movement_goal(long actor_index);
bool actor_has_arrived(long actor_index);
bool __stdcall vehicle_find_approach_point(long actor_index, long object_index, point3f const *point,
    s_path_node_position *out_point, long *out_node, bool create, bool *alternate);

struct s_vehicle_flip_effort
{
	long object_index;
	short count;
	short required_count;
	vector3f direction;
	short next_id;
};

// Brings the actor to its place at the vehicle and flips the vehicle when all are in place.
// @retail 0x1bdad0
bool __stdcall actor_behavior_vehicle_flip_move(long actor_index, s_slot *slot, long index)
{
	bool result = true;
	s_actor_view *actor = actor_get(actor_index);
	s_5d_element *element = (s_5d_element *)index;
	s_vehicle_flip_effort *target = (s_vehicle_flip_effort *)&element->object_index;
	s_vehicle_flip_place *movement = (s_vehicle_flip_place *)((byte *)slot + 0x1c);
	long object_index = target->object_index;

	if (object_index == NONE || ((s_slot_5d *)slot)->vehicle_index == NONE)
	{
		result = false;
		goto done;
	}
	{
	if ((short)movement->place_index == NONE)
	{
		if (element->state == 1)
			movement->place_index = target->next_id++;
		if ((short)movement->place_index == NONE)
			goto done;
	}
	{
		object_index = target->object_index;
		bool stationary = object_is_nearly_still(object_index);
		if (stationary)
		{
			if ((*(short *)movement) & 0x10)
			{
				if (!((*(short *)movement) & 2))
				{
					long prop_index = actor_resolve_object_prop(object_index, actor_index, false);
					real distance = path_point_distance((s_path_node_position const *)&actor->location,
						&movement->approach_goal);
					if (prop_index != NONE && *(short *)((byte *)prop_node_get(prop_index) + 0x1c) == 0 && distance < 0.4f)
						(*(short *)movement) |= 0xa;
					if (!((*(short *)movement) & 2) && ((*(short *)movement) & 8) && distance < 0.4f)
					{
						(*(short *)movement) |= 2;
						actor_reset_movement_goal(actor_index);
					}
					if (actor_has_arrived(actor_index))
						(*(short *)movement) |= 0xa;
				}
				vector3f const *direction = &target->direction;
				if (((*(short *)movement) & 2) && actor->forward.k * direction->k +
					actor->forward.j * direction->j + actor->forward.i * direction->i > 0.95f && !((*(short *)movement) & 4))
				{
					target->count++;
					(*(short *)movement) |= 4;
				}
			}
			else
			{
				(*(short *)movement) &= ~2;
				if ((*(short *)movement) & 4)
				{
					target->count--;
					(*(short *)movement) &= ~4;
				}
			}
			if (target->count == element->participant_count)
			{
				s_unit_request request;
				request.type = 0x21;
				*(long *)request.arguments = actor->unit_index;
				unit_request_dispatch(movement->vehicle_index, &request);
			}
		}
		else
		{
			if ((*(short *)movement) & 4)
			{
				target->count--;
				(*(short *)movement) &= ~4;
			}
			(*(short *)movement) &= ~0x12;
		}
		if (actor->can_update_path && stationary && !((*(short *)movement) & 2))
		{
			if (!vehicle_flip_choose_side(movement, actor_index,
				(s_vehicle_flip_side *)target))
			{
				result = false;
				goto done;
			}
			point3f world;
			s_path_node_position destination;
			long node_index;
			bool alternate = false;
			path_point_get_world_position(&movement->approach_goal, &world);
			if (vehicle_find_approach_point(actor_index, movement->vehicle_index, &world, &destination, &node_index, false, &alternate))
			{
				result = actor_set_point_goal(actor_index, &movement->approach_goal, movement->sector_index,
					alternate ? NONE : movement->vehicle_index, false);
				if (!result)
					actor_get(actor_index)->can_update_path = false;
			}
		}
	}	}
done:
	return result;
}


// Turns the actor to the vehicle once it stands in place; before that to its target.
// @retail 0x1bdd70
void __stdcall actor_behavior_vehicle_flip_control(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	s_actor_view *actor = actor_get(actor_index);
	s_slot_5d *state = (s_slot_5d *)slot;
	s_actor_joint_target *target = &element_502424_get(state->element_index)->target;

	if (list->count == 0)
	{
		actor->aiming_mode = 2;
		actor->aiming_direction_type = 2;
		if (actor->alert_state >= 7)
		{
			actor->wants_to_fire = true;
			actor->aiming_mode = 3;
			actor->aiming_direction_type = 2;
		}
	}
	else if ((state->flags & 2) && (state->flags & 0x10))
	{
		actor->aiming_mode = 3;
		actor->aiming_direction_type = 4;
		actor->aiming_target.point = target->point;
		actor->requests_precise_facing = true;
		actor->arrival_radius_override = 0.2f;
	}
	else
	{
		actor->looking_mode = 2;
		actor->looking_direction_type = 6;
		actor->looking_target.object_index = state->vehicle_index;
		actor->unknown444 = NONE;
	}
}

/* the joint behavior (g_joint_states) as actor_behavior_vehicle_flip_invite reads it */
struct s_vehicle_flip_joint
{
	byte unknown00[0x80];
	long object_index;
	short unknown84;
	short participant_count;
};

/* invites the clump members within 10 of the joint's object, the nearest
   first */
// @retail 0x1bde80
short __stdcall actor_behavior_vehicle_flip_invite(long actor_index, long joint_index, long a, long b)
{
	long count = 0;
	s_actor_view *actor = actor_get(actor_index);
	s_vehicle_flip_joint *joint = (s_vehicle_flip_joint *)element_502424_get(joint_index);
	point3f position;

	object_get_world_position(joint->object_index, &position);
	if (joint->participant_count > 1)
	{
		s_clump_member_iterator iterator;
		s_actor_view *other;
		iterator.next_index = element_502420_get(actor->clump_object_index)->first_actor_index;
		iterator.index = NONE;

		while ((other = element_502420_member_next(&iterator)) != 0)
		{
			if (other != actor)
			{
				vector3f delta;
				vector3d_from_points3d(&other->position, &position, &delta);
				real distance = (real)sqrt(delta.j * delta.j + (delta.i * delta.i + delta.k * delta.k));

				if (10.0f > distance && joint_add_candidate(joint_index, iterator.index, 3, 1.0f / (distance + 0.1f)))
					count++;
			}
		}
	}
	return (short)count;
}
// Clears the vehicle from the behavior and its joint when that object goes away.
// @retail 0x1bdfd0
void __stdcall actor_behavior_vehicle_flip_release(long actor_index, s_slot *slot, long index)
{
	s_slot_5d *state = (s_slot_5d *)slot;
	s_actor_joint_state *element = element_502424_get(state->element_index);

	if ((state->flags & 1) && state->vehicle_index == index || element->target.object_or_leader_index == index)
	{
		state->vehicle_index = NONE;
		state->flags &= ~0x11;
		element->target.object_or_leader_index = NONE;
	}
}

// Forgets the actor's place at the vehicle when its location is reset.
// @retail 0x1be020
void __stdcall actor_behavior_vehicle_flip_reset(long actor_index, s_slot *slot)
{
	s_slot_5d *state = (s_slot_5d *)slot;

	state->flags &= ~0x10;
	state->sector_index = 0;
}

long g_actor_behavior_vehicle_flip_mask = 0x7fc;

// retail sets mask at start-up from the constant at g_actor_behavior_vehicle_flip_mask
s_slot_handler_2x g_actor_behavior_vehicle_flip =
{
	{
		{
			0x5d, 2, 0, -2, 0,
			actor_behavior_vehicle_flip_priority, actor_behavior_vehicle_flip_evaluate, joint_initiate, joint_leave, 1, {0},
			0, 0, actor_behavior_vehicle_flip_release, actor_behavior_vehicle_flip_reset, 0, 0, 1
		},
		(t_slot_proc)joint_update, joint_activate, joint_deactivate
	},
	(t_slot_proc)actor_behavior_vehicle_flip_join, 0, (t_slot_release)actor_behavior_vehicle_flip_move, slot_release_nothing, actor_behavior_vehicle_flip_control, (t_slot_proc4)actor_behavior_vehicle_flip_invite,
	1, 3, 0.2f, 0
};
static c_slot_mask_initializer actor_vehicle_flip_initialize_mask(g_actor_behavior_vehicle_flip.base.head.mask, g_actor_behavior_vehicle_flip_mask);
