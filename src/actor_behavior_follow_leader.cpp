// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include "game_loop.h"
#include "firing_position_scoring.h"
#include "slot_handler.h"
#include "firing_position_ownership.h"
#include "actor_firing_position_request.h"
#include "actor_shared_records.h"

/* slot type 6 */

/* g_squads: 0x98 byte elements, each naming an entry (0x7c bytes) of the
   table at +0x244 of g_scenario */
struct s_squad_follow_view
{
	byte unknown00[0x2a];
	short entry_index;
	byte unknown2c[0x80 - 0x2c];
	long leader_object_index;
	byte unknown84[0x98 - 0x84];
};

struct s_squad_follow_definition
{
	byte unknown00[0x24];
	dword flags;
	byte unknown28[0x4e - 0x28];
	short linked_squad_index;
	byte unknown50[0x7c - 0x50];
};

struct s_hs_scenario_strings_view
{
	byte unknown000[0x244];
	s_squad_follow_definition *entries;
};

short __stdcall actor_behavior_follow_priority(long actor_index);
bool __stdcall actor_behavior_follow_move(long actor_index, s_slot *slot);


point3f *object_get_world_position(long object_index, point3f *result);

void actor_update_path_location(long actor_index);
void path_find_root_ground_point(long object_index, long *location_index, s_location_view *location);
real vector3f_normalize_get_length(vector3f *v);

// Chooses a firing position using the location and direction of travel of the squad leader.
// @retail 0x1b0ab0
bool __stdcall actor_behavior_follow_move(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);
	if (actor->can_update_path && actor->squad_index != NONE)
	{
		s_squad_follow_view *element = (s_squad_follow_view *)(g_squads->data + (actor->squad_index & 0xffff) * sizeof(s_squad_follow_view));
		if (element->leader_object_index != NONE)
		{
			s_slot_object_view *object = object_get(element->leader_object_index);
			s_firing_position_request request;
			s_firing_position_search_context *context = (s_firing_position_search_context *)&request;
			memset(&request, 0, sizeof(request));
			*(short volatile *)&request.type = 5;
			*((bool volatile *)&request + 0x20) = true;
			object_get_world_position(((volatile s_squad_follow_view *)element)->leader_object_index, (point3f *)((byte *)&request + 0x24));
			s_location_view *location = (s_location_view *)((byte *)&request + 0x30);
			location->sector_index = NONE;
			*(short *)((byte *)&request + 0x44) = ((s_object_location_view *)object)->location.cluster_index;
			context->is_following_leader = true;
			request.allows_perches = 1;
			context->has_preferred_direction = true;
			context->preferred_direction = object->velocity;
			vector3f_normalize_get_length(&context->preferred_direction);
			if (object->actor_index != NONE)
			{
				s_actor_view *other = actor_get(object->actor_index);
				actor_update_path_location(object->actor_index);
				location->sector_index = other->location.sector_index;
				location->point = other->location.point;
			}
			else
			{
				path_find_root_ground_point(((volatile s_squad_follow_view *)element)->leader_object_index, &location->sector_index, location);
			}
			byte *scratch = ai_scratch_buffer_get();
			long other_index;
			bool unknown;
			s_reference reference = firing_position_search_with_fallback((s_prop_search *)&request, actor_index, NULL, &other_index, scratch, &unknown);
			if (!REFERENCE_EQUAL(reference, g_firing_position_none))
				actor_adopt_firing_position(actor_index, reference, other_index, scratch, unknown, true);
			ai_scratch_buffer_release(scratch);
		}
	}
	return true;
}

/* the squared distances within which the actor follows the object */
// @retail 0x1b0710
void actor_follow_squared_distances(long actor_index, long object_index, real *distance_squared, real *maximum_distance_squared)
{
	real result = 100.0f;

	if (object_get(object_index)->seat_index == NONE && actor_get(actor_index)->vehicle_index == NONE)
		result = 16.0f;
	if (distance_squared)
		*distance_squared = result;
	if (maximum_distance_squared)
		*maximum_distance_squared = result * 2.25f;
}

// Gives priority three when a distant friendly leader has a nearby firing position the actor can use.
// @retail 0x1b0780
short __stdcall actor_behavior_follow_priority(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	short result = 0;

	if (actor->squad_index != NONE)
	{
		s_squad_follow_view *element = (s_squad_follow_view *)(g_squads->data + (actor->squad_index & 0xffff) * sizeof(s_squad_follow_view));

		s_squad_follow_definition *entry = element->entry_index != NONE ? &((s_hs_scenario_strings_view *)g_scenario)->entries[element->entry_index] : NULL;

		if (entry && ((entry->flags & 0x10) || (entry->flags & 0x20) && entry->linked_squad_index != NONE) &&
			element->leader_object_index != NONE &&
			!game_is_team_hostile(actor->team, object_get(element->leader_object_index)->team))
		{
			real maximum_distance_squared;
			point3f position;

			actor_follow_squared_distances(actor_index, element->leader_object_index, NULL, &maximum_distance_squared);
			object_get_world_position(element->leader_object_index, &position);
			vector3f offset;
			vector3d_from_points3d(&position, &actor->position, &offset);
			if (length_sq3f(&offset) > maximum_distance_squared &&
				(*(long *)&actor->claimed_firing_position == *(long *)&g_firing_position_none || !actor->is_moving ||
				path_point_world_distance_squared((s_path_node_position *)firing_position_resolve_reference(actor->claimed_firing_position), &actor->position) > maximum_distance_squared))
			{
				s_firing_position_candidate_view entries[0x200];
				short count = firing_position_collect_candidates(actor_index, entries, 0x200, NULL);

				for (short i = 0; i < count; i++)
				{
					vector3f entry_offset;
					vector3d_from_points3d(&position, &entries[i].point, &entry_offset);
					if (maximum_distance_squared > length_sq3f(&entry_offset))
					{
						result = 3;
						break;
					}
				}
			}
		}
	}
	return result;
}

// Resets movement and saved path state when the behavior starts.
// @retail 0x1b09b0
bool __stdcall actor_behavior_start_reset_movement(long actor_index, s_slot *slot)
{
	actor_reset_state(actor_index);
	return true;
}

// Continues until the actor arrives or its squad no longer has a leader to follow.
// @retail 0x1b0a10
short __stdcall actor_behavior_follow_evaluate(long actor_index, s_slot *slot, bool active)
{
	short result = g_actor_behavior_result_none;

	if (actor_get(actor_index)->route_status != 2 && actor_get(actor_index)->squad_index != NONE)
	{
		s_squad_follow_view *element = (s_squad_follow_view *)(g_squads->data + (actor_get(actor_index)->squad_index & 0xffff) * sizeof(s_squad_follow_view));

		if (element->entry_index != NONE)
		{
			s_squad_follow_definition *entry = &((s_hs_scenario_strings_view *)g_scenario)->entries[element->entry_index];

			if (entry && ((entry->flags & 0x10) || (entry->flags & 0x20) && entry->linked_squad_index != NONE) &&
				element->leader_object_index != NONE)
			{
				result = g_actor_behavior_result_continue;
			}
		}
	}
	return result;
}

// Makes the actor look along its path and allows fire at high alert.
// @retail 0x1b0c70
void __stdcall actor_behavior_escort_face_path(long actor_index, s_slot *slot)
{
	s_actor_view *actor = actor_get(actor_index);

	if (actor->steering_mode != 4)
	{
		if (actor->alert_state >= 7)
		{
			actor->wants_to_fire = true;
			actor->aiming_mode = 3;
			actor->aiming_direction_type = 2;
		}
		else
		{
			actor->aiming_mode = 2;
			actor->aiming_direction_type = 2;
		}
	}
}

long g_actor_behavior_follow_mask = 0xfff;

// retail sets mask at start-up from the constant at g_actor_behavior_follow_mask
s_slot_handler_2 g_actor_behavior_follow_leader =
{
	{
		6, 2, 0, -2, 0,
		actor_behavior_follow_priority, actor_behavior_follow_evaluate, actor_behavior_start_reset_movement, 0, NONE, {0},
		0, 0, 0, 0, 0, 0, 0
	},
	(t_slot_proc)actor_behavior_follow_move, slot_proc_nothing, actor_behavior_escort_face_path
};
static c_slot_mask_initializer actor_follow_leader_initialize_mask(g_actor_behavior_follow_leader.head.mask, g_actor_behavior_follow_mask);
