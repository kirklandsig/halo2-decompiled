// @flags /O2 /arch:SSE /Gr
/* The formation, a behavior that 3 to 10 actors run together (0x7e). They gather in fixed places around their
   leader; once everyone stands ready, the leader moves off and the others keep their places while they
   fire. */

#include "base_definitions.h"
#include "slot_handler.h"
#include "ai_joint_behaviors.h"
#include "vector_magnitudes.h"
#include "vector2f_products.h"
#include "ai_script_commands.h"

/* The state of the behavior. element_index is the joint state that the members share, position_index the
   member's place. The two script points give a formation from a script its start and its end. */
struct s_slot_7e
{
	s_slot_header header;
	bool leads_group;
	byte unknown0d[3];
	long element_index;
	byte unknown14[0x1c - 0x14];
	short position_index;
	short mode;
	long invite_ai_index;
	bool is_scripted;
	byte unknown25[3];
	long start_point_index;
	long end_point_index;
	byte unknown30[0x40 - 0x30];
};

bool __stdcall actor_hold_position(long actor_index);
real normalize2d(point2f *v);

/* The scenario's script points. A reference to one has its set in the high word and its number in the low
   word. */
struct s_point_block
{
	byte unknown00[0x24];
	byte *points;
	byte unknown28[0x30 - 0x28];
};

struct s_point_globals
{
	long count;
	s_point_block *blocks;
};

struct s_scenario_formation_points
{
	byte unknown000[0x1dc];
	s_point_globals *points;
};

struct s_point_entry
{
	byte unknown00[0x20];
	s_path_node_position location;
	long sector_index;
	byte unknown34[0x3c - 0x34];
};

__forceinline s_point_entry *point_entry_get(long reference)
{
	s_point_block *block = &((s_scenario_formation_points *)g_scenario)->points->blocks[(reference >> 16) & 0xffff];

	return (s_point_entry *)block->points + (reference & 0xffff);
}

__forceinline point2f *point_get(long reference)
{
	return (point2f *)&point_entry_get(reference)->location;
}

vector2f *g_real_math_unit_i2d = (vector2f *)&g_matrix4x3_identity_transform.forward;

static inline real distance2d(point2f const *a, point2f const *b)
{
	real dx = a->x - b->x;
	real dy = a->y - b->y;
	real distance = dx * dx;

	distance += dy * dy;
	return (real)sqrt(distance);
}

short __stdcall actor_behavior_formation_priority(long actor_index);
bool __stdcall actor_behavior_formation_move(long actor_index, s_slot *slot, long index);

// Returns priority three when the actor has an invitation to a formation that has not expired.
// @retail 0x1b0cd0
short __stdcall actor_behavior_formation_priority(long actor_index)
{
	s_slot_entry_iterator iterator;
	long result = 0;

	iterator.actor_index = actor_index;
	iterator.reference.block_or_type = 0x7e;
	iterator.reference.entry_index = NONE;
	if (joint_next_unexpired_invitation(&iterator))
		result = 3;
	return result;
}

// Ends the behavior when the formation has lost its leader.
// @retail 0x1b0d10
short __stdcall actor_behavior_formation_evaluate(long actor_index, s_slot *slot, bool active)
{
	s_slot_7e *state = (s_slot_7e *)slot;
	short result = g_actor_behavior_result_continue;

	if (element_502424_get(state->element_index)->leader_index == NONE)
		result = g_actor_behavior_result_none;
	return result;
}

// Joins the formation the actor is invited to, or else creates one and leads it. Returns the index of the
// joint state, or NONE. A formation that no script asked for is a wedge (mode 5) without a start point.
// @retail 0x1b0d50
long __stdcall actor_behavior_formation_join(long actor_index, s_slot *slot)
{
	s_slot_7e *state = (s_slot_7e *)slot;
	s_slot_entry_iterator iterator;

	iterator.actor_index = actor_index;
	iterator.reference.block_or_type = 0x7e;
	iterator.reference.entry_index = NONE;
	for (s_slot_memory_entry *entry = joint_next_unexpired_invitation(&iterator); entry; entry = joint_next_unexpired_invitation(&iterator))
	{
		if (joint_accept_invitation(actor_index, iterator.reference.entry_index, (s_joint_behavior_state *)slot))
		{
			long entry_value = entry->joint_index;
			state->position_index = NONE;
			if (entry_value != NONE)
				return entry_value;
			break;
		}
	}

	long element_index = joint_create(actor_index);

	if (element_index != NONE)
	{
		state->leads_group = true;
		state->element_index = element_index;

		s_slot_target_list *list = (s_slot_target_list *)element_502424_get(element_index);

		state->position_index = 0;
		if (state->is_scripted)
		{
			list->mode = state->mode;
			list->start_point_index = state->start_point_index;
			list->end_point_index = state->end_point_index;
			list->is_ready_to_advance = false;
		}
		else
		{
			state->invite_ai_index = NONE;
			list->mode = 5;
			list->start_point_index = NONE;
			list->is_ready_to_advance = false;
		}
	}
	return element_index;
}

/* The place of a member in a wedge. The leader (0) is at the point; each further row is 0.225 units behind
   the one before and 0.45 wider to each side, with odd places on the left and even ones on the right. */
PRIVATE __forceinline void actor_formation_wedge_position(short index, vector2f const *left,
    vector2f const *forward, point2f const *origin, point2f *point)
{
	real row = (real)(short)((index + 1) / 2);
	real distance = row * -0.225f;

	point->x = forward->i * distance + origin->x;
	point->y = forward->j * distance + origin->y;

	real side = (index % 2 - 0.5) * (row * 0.9f);

	point->x += side * left->i;
	point->y += side * left->j;
}

// Gives the position of a place in the formation: in mode 0 on a line ahead of the origin, 0.45 units apart,
// in mode 5 in a wedge. Other modes leave the point unset; the result is true all the same.
// @retail 0x1b0e40
bool actor_formation_place_member(short index, point2f const *origin, vector2f const *forward, point2f *point,
	short mode, vector2f const *left)
{
	switch (mode)
	{
	case 0:
	{
		real distance = index * 0.45f;

		point->x = forward->i * distance + origin->x;
		point->y = forward->j * distance + origin->y;
		break;
	}
	case 5:
		actor_formation_wedge_position(index, left, forward, origin, point);
		break;
	}
	return true;
}

// Gets the heading of the formation from its start point to its end point, or else from its leader. If that
// vector is zero, the heading is the x axis.
// @retail 0x1b0f20
void actor_formation_get_direction(s_slot_target_list *list, vector2f *direction)
{
	if (command_script_point_is_valid(list->start_point_index) && command_script_point_is_valid(list->end_point_index))
	{
		point2f *end = point_get(*(long volatile *)&list->end_point_index);
		point2f *start = point_get(*(long volatile *)&list->start_point_index);

		direction->i = end->x - start->x;
		direction->j = end->y - start->y;
		if (normalize2d((point2f *)direction) != 0.0f)
			return;
	}
	else
	{
		s_actor_view *leader = actor_get(list->entries[0].actor_index);

		*direction = *(vector2f *)&leader->forward;
		if (normalize2d_fast(direction) != 0.0f)
			return;
	}
	*direction = *g_real_math_unit_i2d;
}

// Returns the current behavior slot of a participant who has accepted (status 3), or NULL if there is none.
// @retail 0x1b1080
s_slot *actor_formation_get_member_slot(short index, s_slot_target_list *list)
{
	s_slot *result = NULL;

	if (index >= 0 && index < list->entry_count)
	{
		s_slot_target_entry *entry = &list->entries[index];

		if (entry->actor_index != NONE && entry->type == 3)
		{
			s_actor_view *actor = actor_get(entry->actor_index);

			if (actor->current >= 0 && actor->current < 4)
				result = &actor->slots[actor->current];
		}
	}
	return result;
}

// Returns the formation place assigned to a member, or -1 if it has no active slot.
// @retail 0x1b10e0
short actor_formation_get_place_index(short index, s_slot_target_list *list)
{
	short result = NONE;
	s_slot_7e *state = (s_slot_7e *)actor_formation_get_member_slot(index, list);

	if (state)
		result = state->position_index;
	return result;
}

// Chooses the nearest place for the actor and stores it in its state; the leader always has place 0. A place
// that another member holds is taken from it unless that member is nearer to it by more than 0.1 units.
// @retail 0x1b1100
short actor_formation_choose_position(long actor_index, s_slot_7e *state, s_slot_target_list *list, point2f const *origin,
	vector2f const *forward, vector2f const *left, point2f *position)
{
	s_actor_view *actor = actor_get(actor_index);
	short result;

	if (state->leads_group)
	{
		result = 0;
	}
	else
	{
		real distances[10];
		point2f points[10];
		real best_distance = 3.4028235e38f;
		short best_index = NONE;
		short count = list->entry_count;

		for (short i = 1; i < count; i++)
		{
			if (actor_formation_place_member(i, origin, forward, &points[i], list->mode, left))
			{
				vector2f delta;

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
				distances[i] = 3.4028235e38f;
			}
		}
		bool done = false;

		while (!done && best_index != NONE)
		{
			short other_index = NONE;

			for (short j = 0; j < 10; j++)
			{
				s_slot_7e *other = (s_slot_7e *)actor_formation_get_member_slot(j, list);

				if (other && other->position_index == best_index)
				{
					other_index = j;
					break;
				}
			}
			if (other_index == NONE)
			{
				done = true;
			}
			else
			{
				s_actor_view *other_actor = actor_get(list->entries[other_index].actor_index);

				if (distance2d((point2f *)&other_actor->position, &points[best_index]) + 0.1f > distances[best_index])
				{
					/* The other member is not nearer by more than 0.1 units, so it loses the place. */
					((s_slot_7e *)&other_actor->slots[other_actor->current])->position_index = NONE;
					done = true;
				}
				else
				{
					distances[best_index] = 3.4028235e38f;
					best_index = NONE;
					best_distance = 3.4028235e38f;
					for (short k = 1; k < count; k++)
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
		if (best_index >= 0 && best_index < 10 && position)
			*position = points[best_index];
		state->position_index = best_index;
		result = best_index;
	}
	return result;
}

// Tells whether a member may fire at its target. In a wedge, a member other than the leader fires only at a
// target on its own side of the formation or nearly straight ahead (cosine of at least 0.9). Other modes set
// no limit.
// @retail 0x1b1970
bool actor_formation_can_fire(long actor_index, short index, short mode, vector2f const *forward,
	vector2f const *left)
{
	bool result = false;

	switch (mode)
	{
	case 0:
	case 1:
	case 2:
	case 3:
	case 4:
		result = true;
		break;
	case 5:
		if (index == 0)
		{
			result = true;
		}
		else
		{
			s_actor_view *actor = actor_get(actor_index);
			point3f *target = &prop_node_state(prop_node_get(actor->prop_index))->position;
			point2f direction;

			direction.x = target->x - actor->position.x;
			direction.y = target->y - actor->position.y;
			if (normalize2d(&direction) != 0.0f)
			{
				real forward_dot = forward->i * direction.x + forward->j * direction.y;

				if (index % 2 == 0)
					result = !(left->i * direction.x + left->j * direction.y > 0.0f) || forward_dot >= 0.9f;
				else
					result = !(left->i * direction.x + left->j * direction.y < 0.0f) || forward_dot >= 0.9f;
			}
		}
		break;
	}
	return result;
}

// Steers and aims a member. While the formation advances, a member walks straight to its place, or stops when
// the place is not ahead of it, crouches, and fires from alert state 7 on as actor_formation_can_fire allows.
// While the formation gathers, a member that has arrived faces the formation's heading, and one on its way
// holds its fire.
// @retail 0x1b1a90
void __stdcall actor_behavior_formation_steer_and_aim(long actor_index, s_slot *slot, s_slot_target_list *list)
{
	s_actor_view *actor = actor_get(actor_index);

	if (list->entries[0].actor_index == NONE)
		return;

	s_slot_7e *state = (s_slot_7e *)slot;
	s_actor_view *leader = actor_get(list->entries[0].actor_index);
	point2f const *origin = (point2f const *)&leader->position;
	vector2f forward;
	vector2f left;

	forward.i = leader->forward.i;
	forward.j = leader->forward.j;
	normalize2d_fast(&forward);
	left.i = 0.0f - forward.j;
	left.j = forward.i;
	if (list->is_ready_to_advance)
	{
		if (!state->leads_group)
		{
			if (actor->has_valid_path)
				actor_hold_position(actor_index);
			if (leader->is_moving)
			{
				point3f point;

				if (actor_formation_place_member(state->position_index, origin, &forward, (point2f *)&point,
					list->mode, &left))
				{
					point2f direction;

					direction.x = point.x - actor->position.x;
					direction.y = point.y - actor->position.y;
					normalize2d(&direction);
					if (dot_product2d((vector2f const *)&leader->forward, (vector2f const *)&direction) < 0.5f)
					{
						actor_hold_position(actor_index);
					}
					else
					{
						vector3f *facing = &actor->direct_movement_vector;

						actor->has_direct_movement = true;
						facing->i = direction.x;
						facing->j = direction.y;
						facing->k = 0.0f;
					}
				}
			}
		}
		if (actor->alert_state >= 7)
		{
			if (state->position_index != NONE)
				actor->wants_to_fire = actor_formation_can_fire(actor_index, state->position_index, list->mode, &forward, &left);
			else
				actor->wants_to_fire = false;
			actor->aiming_mode = 3;
			actor->aiming_direction_type = 2;
		}
		actor->should_crouch_while_moving = true;
		actor->should_crouch_at_rest = true;
	}
	else
	{
		actor->arrival_radius_override = 0.2f;
		if (actor_get(actor_index)->route_status == 2)
		{
			vector3f direction;

			actor_formation_get_direction(list, (vector2f *)&direction);
			direction.k = 0.0f;
			actor->aiming_direction_type = 4;
			actor->aiming_target.vector = direction;
			actor->requests_precise_facing = true;
			actor->aiming_mode = 3;
		}
		else if (actor->alert_state >= 7)
		{
			actor->wants_to_fire = false;
			actor->aiming_direction_type = 2;
			actor->aiming_mode = 3;
		}
	}
}

// Invites the actors of the ai group the script named, or else of the actor's squad, that are of the same
// actor type. Returns how many were added.
// @retail 0x1b1d90
short __stdcall actor_behavior_formation_invite(long actor_index, long leader_index, s_slot *slot, long unknown)
{
	long count = 0;
	s_actor_view *actor = actor_get(actor_index);
	s_slot_7e *state = (s_slot_7e *)slot;
	s_ai_actor_iterator group_iterator;

	if (state->invite_ai_index != NONE)
	{
		ai_actor_iterator_new(state->invite_ai_index, &group_iterator);
		for (s_actor_view *other = (s_actor_view *)ai_actor_iterator_next(&group_iterator); other;
			other = (s_actor_view *)ai_actor_iterator_next(&group_iterator))
		{
			if (other != actor && actor->behavior_class == other->behavior_class &&
				joint_add_candidate(leader_index, group_iterator.actor_index, 3, 1.0f))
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
			long index = squad_walk.actor_index;
			if (other != actor && actor->behavior_class == other->behavior_class &&
				joint_add_candidate(leader_index, index, 3, 1.0f))
			{
				count++;
			}
		}
	}
	return (short)count;
}

s_slot_handler_2x g_actor_behavior_formation =
{
	{
		{
			0x7e, 2, 0, -2, 0,
			actor_behavior_formation_priority, actor_behavior_formation_evaluate, joint_initiate, joint_leave, NONE, {0},
			0, 0, 0, 0, 0, 0, 1
		},
		(t_slot_proc)joint_update, joint_activate, joint_deactivate
	},
	(t_slot_proc)actor_behavior_formation_join, 0, (t_slot_release)actor_behavior_formation_move, 0, actor_behavior_formation_steer_and_aim, (t_slot_proc4)actor_behavior_formation_invite,
	3, 10, 1.0f, 0
};

#include "actor_firing_position_request.h"
#include "firing_position_ownership.h"
#include "actor_movement_goals.h"

bool actor_has_arrived(long actor_index);
long pathfinding_get_current_block(void);
long __stdcall path_find_sector_below(point3f const *point, s_path_node_position *output, long unused);
void path_point_vector_between(s_path_node_position const *start, s_path_node_position const *end, vector3f *vector);

// Moves the members of a formation; index holds the address of its target list. While it gathers, everyone
// goes to a place around the leader, or on a route from a script around the origin that the note below tells
// of. Once all stand within a squared distance of 0.2 of their places and face forward (cosine of at least
// 0.95), the leader goes to the script's end point, or without one to a firing position up to 50 units away.
// @retail 0x1b13b0
bool __stdcall actor_behavior_formation_move(long own_actor_index, s_slot *slot, long index)
{
    bool result = true;
    {
        s_actor_view *actor = actor_get(own_actor_index);
        s_slot_7e *state = (s_slot_7e *)slot;
        s_slot_target_list *list = (s_slot_target_list *)index;
        long leader_index = list->entries[0].actor_index;
        if (leader_index == NONE)
            { result = false; goto done; }
        if (list->count != 1)
            goto done;
        if (list->is_ready_to_advance)
        {
            if (!state->leads_group || !actor->can_update_path)
                goto done;
            if (command_script_point_is_valid(list->end_point_index))
            {
                s_point_entry *destination = point_entry_get(list->end_point_index);
                if (!actor_set_point_goal(own_actor_index, &destination->location, destination->sector_index, NONE, false))
                    result = false;
                goto done;
            }
            if (!REFERENCE_EQUAL(actor->claimed_firing_position, g_firing_position_none) && actor_has_arrived(own_actor_index))
                actor_remember_firing_position(own_actor_index, actor->claimed_firing_position, false);
            s_firing_position_request request;
            memset(&request, 0, sizeof(request));
            request.type = 4;
            request.allows_random_fallback = true;
            request.prefers_forward_positions = true;
            *(real *)((byte *)&request + 0x1c) = 50.0f;
            byte *scratch = ai_scratch_buffer_get();
            long owner_index;
            bool path_found;
            s_reference reference = actor_find_firing_position(own_actor_index, &request, 0, &owner_index, scratch, &path_found);
            reference = actor_adopt_firing_position(own_actor_index, reference, owner_index, scratch, path_found, true);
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
            if (list->start_point_index != NONE && command_script_point_is_valid(list->start_point_index) &&
                command_script_point_is_valid(list->end_point_index))
            {
                s_point_entry *start_point = point_entry_get(list->start_point_index);
                s_path_node_position *end_point = (s_path_node_position *)point_get(list->end_point_index);
                vector3f route_vector;
                path_point_vector_between(&start_point->location, end_point, &route_vector);
                heading.i = route_vector.i;
                heading.j = route_vector.j;
                if (normalize2d((point2f *)&heading) == 0.0f)
                    heading = *g_real_math_unit_i2d;
                /* The original does not set origin on this path. */
#if GAME_BUILD
                /* The original goes on with route_vector as origin, because it lies in the same memory. The
                   PC version copies it there and gives the point no object to be relative to. */
                *(vector3f *)&origin.point = route_vector;
                origin.output_index = NONE;
#endif
                origin_sector = start_point->sector_index;
                has_script_route = true;
            }
            else
            {
                actor_update_path_location(leader_index);
                origin = leader->location.point;
                heading.i = leader->forward.i;
                heading.j = leader->forward.j;
                if (normalize2d((point2f *)&heading) == 0.0f)
                    heading = *g_real_math_unit_i2d;
                origin_sector = NONE;
            }
            point3f world_origin;
            path_point_get_world_position(&origin, &world_origin);
            vector2f left;
            left.i = 0.0f - heading.j;
            left.j = heading.i;
            if (state->leads_group)
            {
                bool is_everyone_ready = true;
                if (has_script_route)
                {
                    real leader_offset_x = leader->position.x - world_origin.x;
                    real leader_offset_y = leader->position.y - world_origin.y;
                    if (leader_offset_y * leader_offset_y + leader_offset_x * leader_offset_x > 0.2f ||
                        1.0 - dot_product2d(&heading, (vector2f const *)&leader->forward) > 0.05f)
                    {
                        is_everyone_ready = false;
                        if (actor->can_update_path && !actor_set_point_goal(own_actor_index, &origin, origin_sector, NONE, false))
                            result = false;
                    }
                }
                if (is_everyone_ready)
                {
                    for (short member_index = 0; member_index < 10; ++member_index)
                    {
                        s_slot_target_entry *entry = &list->entries[member_index];
                        if (entry->type == 3 && entry->actor_index != own_actor_index)
                        {
                            short place_index = actor_formation_get_place_index(member_index, list);
                            if (place_index == NONE)
                            {
                                is_everyone_ready = false;
                                break;
                            }
                            s_actor_view *member = actor_get(entry->actor_index);
                            point2f member_place;
                            if (actor_formation_place_member(place_index, (point2f *)&world_origin, &heading, &member_place,
                                list->mode, &left))
                            {
                                real member_offset_x = member->position.x - member_place.x;
                                real member_offset_y = member->position.y - member_place.y;
                                if (member_offset_y * member_offset_y + member_offset_x * member_offset_x > 0.2f ||
                                    1.0 - dot_product2d(&heading, (vector2f const *)&member->forward) > 0.05f)
                                {
                                    is_everyone_ready = false;
                                    break;
                                }
                            }
                        }
                    }
                }
                list->is_ready_to_advance = is_everyone_ready;
                goto done;
            }
            if (!actor->can_update_path)
                goto done;
            {
                point3f own_place;
                bool has_place = false;
                if (state->position_index == NONE)
                {
                    if (actor_formation_choose_position(own_actor_index, state, list, (point2f *)&world_origin, &heading,
                        &left, (point2f *)&own_place) != NONE)
                        has_place = true;
                }
                else
                    has_place = actor_formation_place_member(state->position_index, (point2f *)&world_origin, &heading,
                        (point2f *)&own_place, list->mode, &left);
                if (!has_place)
                    { result = false; goto done; }
                own_place.z = actor->position.z;
                s_path_node_position ground_point;
                long ground_sector = path_find_sector_below(&own_place, &ground_point, pathfinding_get_current_block());
                if (ground_sector == NONE)
                    { result = false; goto done; }
                if (!actor_set_point_goal(own_actor_index, &ground_point, ground_sector, NONE, false))
                    result = false;
                goto done;
            }
        }
    }
done:
    return result;
}
