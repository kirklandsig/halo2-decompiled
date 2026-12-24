// @flags /O2 /arch:SSE /Gr
/* The life of an actor: its creation from a placement, the strength and weapons of its unit, its update every
   tick and its removal. Also what it caches about its unit, its reactions to damage, impulses and weapon
   trades, its arrival radius and the search for actors near a point. */

#include "base_definitions.h"
#include "ai_dialogue_requests.h"
#include "props.h"
#include "ai_actor.h"
#include "globals.h"
#include "hud_messages.h"
#include "slot_handler.h"
#include "actor_path_movement.h"
#include "vector_products.h"
#include <math.h>
#include <string.h>
#include "ai_actor_traversal.h"
#include "ai_clumps.h"

long character_movement_settings_get(long index);

/* the parts of the actor used here; a, b and c are the directions it faces, aims and looks in */
struct s_actor_reset_view_x
{
	byte field_000[0x290];
	vector3f a;
	vector3f b;
	vector3f c;
	byte field_2b4[0x7fc - 0x2b4];
	long animation_mode;
	long field_800;
	byte field_804[0xc];
	dword flags;
	vector3f movement;
	real primary_weapon_trigger;
	real secondary_weapon_trigger;
	vector3f output_reference;
	vector3f output_aiming;
	vector3f output_looking;
};

// Starts the controls for a new tick: no movement, no action and no trigger pulled, the default animation
// mode, and the directions in which the actor faces, aims and looks now.
// @retail 0x1e3860
void actor_reset_unit_controls(long actor_index)
{
	s_actor_reset_view_x *actor = (s_actor_reset_view_x *)actor_get(actor_index);
	actor->output_reference = actor->a;
	actor->output_aiming = actor->b;
	actor->output_looking = actor->c;
	actor->flags = 0;
	actor->primary_weapon_trigger = 0.0f;
	actor->secondary_weapon_trigger = 0.0f;
	actor->movement = *g_real_math_zero_vector3d;
	actor->field_800 = NONE;
	actor->animation_mode = 0x6000086;
}

/* the movement settings of a character (character_movement_settings_get) */
struct s_character_movement_view
{
	byte unknown0[8];
	real arrival_radius;
};

// Returns how near the actor must come to count as arrived: its override if it has one, else the radius from
// the settings for its vehicle or from its character, else 0.5 for a vehicle and 0.3 for others. It is never
// less than 0.2.
// @retail 0x1e3920
real actor_get_arrival_radius(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	real radius = actor->arrival_radius_override;

	if (radius == 0.0f)
	{
		s_moving_object *unit = moving_object_get(actor->unit_index);

		if (actor->vehicle_index != NONE)
		{
			s_tag_element *element = actor_get_character_vehicle_entry(actor_index, moving_object_get(actor->vehicle_index)->tag_index);

			if (element)
				radius = *(real *)((byte *)element + 0x18);
			if (radius <= 0.0f)
				radius = 0.5f;
		}
		else
		{
			s_tag_element *element;

			if (actor->is_flying && (element = actor_get_character_vehicle_entry(actor_index, unit->tag_index)) != 0)
			{
				radius = *(real *)((byte *)element + 0x18);
				if (radius <= 0.0f) radius = 0.3f;
			}
			else
			{
				s_character_movement_view *movement = (s_character_movement_view *)character_movement_settings_get(actor->tag_index);

				if (movement)
					radius = movement->arrival_radius;
			}
			if (radius <= 0.0f)
				radius = 0.3f;
		}
	}

	if (radius > 0.2f)
		return radius;
	return 0.2f;
}

/* A search for the actors near a point: the walk over the clumps, the filter and the last actor found.
   mode is a team, and type says which clumps count: 0 those that are not hostile to the team, 1 the
   hostile ones, 2 all. */
struct s_actor_point_request
{
	byte field_0[0x14];
	s_record_pool *pool;
	long iterator_index;
	long datum_index;
	long group_index;
	s_clump_member_iterator actors;
	short type;
	short mode;
	real radius;
	real radius_squared;
	long index;
	point3f point;
	long result_index;
	real squared_distance;
};

/* the part of a clump (g_clumps) that the search reads */
struct s_actor_point_group
{
	long field_0;
	point3f point;
	short field_10;
	short team;
	byte field_14[4];
	long first_actor;
	byte field_1c[0x50 - 0x1c];
};

bool game_is_team_hostile(short first, short second);

// Moves the search on to the next clump. Returns NULL after the last one and while the AI is not active.
PRIVATE __forceinline s_actor_point_group *actor_point_next_group(s_actor_point_request *request)
{
	s_actor_point_group *result = NULL;
	if (g_ai_shared_state->active)
	{
		s_record_pool *pool = request->pool;
		long index = record_pool_get_next_used_index(pool, request->datum_index + 1);
		s_actor_point_group *group;
		if (index != NONE)
		{
			group = (s_actor_point_group *)(pool->data + pool->size * index);
			request->datum_index = index;
			request->iterator_index = (*(short *)group << 16) | index;
		}
		else
		{
			request->datum_index = pool->maximum_count;
			request->iterator_index = NONE;
			group = NULL;
		}
		*(s_actor_point_group **)((byte *)request + 0x10) = group;
		if (group)
			result = group;
		request->group_index = request->iterator_index;
	}
	return result;
}

// Returns the next actor within the radius and records its index and squared distance, or returns NULL when
// there is none left. A clump is skipped when its position is more than the radius plus 6 away.
// @retail 0x1e47d0
s_actor_moving *actor_find_next_nearby(s_actor_point_request *request)
{
	s_actor_view *actor;
	for (;;)
	{
		if (request->index == NONE)
		{
			bool eligible = false;
			s_actor_point_group *group;
			while ((group = actor_point_next_group(request)) != NULL)
			{
				switch (request->type)
				{
				case 0: eligible = !game_is_team_hostile(group->team, request->mode); break;
				case 1: eligible = game_is_team_hostile(group->team, request->mode); break;
				case 2: eligible = true; break;
				}
				if (eligible)
				{
					vector3f delta;
					vector3d_from_points3d(&request->point, &group->point, &delta);
					if (sqrt(length_sq3f(&delta)) < request->radius + 6.0)
					{
						request->index = request->group_index;
						request->actors.next_index = ((s_actor_point_group *)g_clumps->data)[request->index & 0xffff].first_actor;
						break;
					}
				}
			}
		}
		if (request->index == NONE)
		{
			actor = NULL;
			break;
		}
		while ((actor = element_502420_member_next(&request->actors)) != NULL)
		{
			vector3f delta;
			vector3d_from_points3d(&actor->position, &request->point, &delta);
			real squared = length_sq3f(&delta);
			if (squared < request->radius_squared)
			{
				request->result_index = request->actors.index;
				request->squared_distance = squared;
				goto done;
			}
		}
		request->index = NONE;
	}
done:
	return (s_actor_moving *)actor;
}

__forceinline void actor_point_iterator_initialize(s_record_pool_iterator *iterator)
{
	if (g_ai_shared_state->active)
	{
		iterator->data = g_clumps;
		iterator->index = NONE;
		iterator->datum_index = NONE;
	}
}

// Starts a search for actors near a point. mode is a team and type the filter, as s_actor_point_request has
// them.
// @retail 0x1e4770
void actor_radius_iterator_initialize(s_actor_point_request *request, short mode, const point3f *point, short type, real radius)
{
	const short *type_reference = &type;
	request->mode = mode;
	request->type = *type_reference;
	request->radius = radius;
	request->radius_squared = radius * radius;
	request->point = *point;
	request->index = NONE;
	request->result_index = NONE;
	actor_point_iterator_initialize((s_record_pool_iterator *)&request->pool);
	request->index = NONE;
}

long character_vitality_settings_get(long index);
real vector3f_normalize_get_length(vector3f *vector);

struct s_actor_impulse_view
{
	byte field_0[0x18];
	long unit_index;
	byte field_1c[0x54 - 0x1c];
	long tag_index;
	byte field_58[0x3b8 - 0x58];
	bool active;
	byte field_3b9[3];
	real magnitude;
	vector3f direction;
};

struct s_character_impulse_view
{
	byte field_0[0x50];
	real threshold;
};

// Records the strength and unit direction of an impulse on the actor if it is above the threshold of its
// character. An impulse without a direction counts as one along the world's forward axis.
// @retail 0x1e28b0
void actor_record_impulse(long actor_index, const vector3f *direction, real magnitude)
{
	s_actor_impulse_view *actor = (s_actor_impulse_view *)actor_moving_get(actor_index);
	s_character_impulse_view *definition = (s_character_impulse_view *)character_vitality_settings_get(actor->tag_index);
	if (definition && magnitude > definition->threshold)
	{
		actor->active = true;
		actor->magnitude = magnitude;
		actor->direction = *direction;
		if (vector3f_normalize_get_length(&actor->direction) == 0.0f)
			actor->direction = *g_real_math_forward3d;
	}
}

__forceinline void actor_direction_between_points(const point3f *position, const s_path_node_position *target, vector3f *direction)
{
	path_point_vector_from_world(position, target, direction);
}

// Writes a unit vector along the current movement or, for an actor that stands still, toward the
// destination of its path. Returns false for a swarm, without either of the two, or when the vector has no
// length.
// @retail 0x1e3370
bool actor_get_movement_direction(long actor_index, void *unknown)
{
	vector3f *direction = (vector3f *)unknown;
	s_actor_moving *actor = actor_moving_get(actor_index);
	bool result = false;
	if (!actor->is_swarm)
	{
		if (actor->is_moving)
			*direction = actor->steering_vector;
		else if (actor->has_valid_path)
		{
			const s_path_node_position *target = &actor->destination;
			const point3f *position = &actor->position;
			actor_direction_between_points(position, target, direction);
		}
		else
			goto done;
		result = true;
		if (vector3f_normalize_get_length(direction) == 0.0f)
			result = false;
	}
done:
	return result;
}

short actor_behavior_find_level(long owner_index, short type);

// Returns the direction in which the actor aims while it runs the combat group (type 14) against a target
// that it tracks well. Returns false when that direction is zero. The helpers stay out of line here to
// match the original's code.
#pragma inline_depth(0)
// @retail 0x1e1e50
bool actor_get_firing_direction(long actor_index, vector3f *direction)
{
	const long *index_reference = &actor_index;
	s_actor_moving *actor = (s_actor_moving *)(g_actors->data + (*index_reference & 0xffff) * sizeof(s_actor_moving));
	bool result = false;
	if (actor->prop_index != NONE)
	{
		s_prop_tracking_view *view = prop_view_get_by_index(actor->prop_index);
		if (view && *(short *)view > 6 && actor_behavior_find_level(*index_reference, 14) != NONE && actor->target_type > 0)
		{
			*direction = *(vector3f *)((byte *)actor + 0x758);
			result = direction->i * direction->i + direction->j * direction->j + direction->k * direction->k > 0.0f;
		}
	}
	return result;
}
#pragma inline_depth()

/* the two kinds of turn an actor waits for, with the ticks since it last had each; update_first is the
   actor's can_update_path */
struct s_actor_periodic_view
{
	byte field_0[0x40];
	bool update_first;
	byte field_41;
	short first_ticks;
	bool update_second;
	byte field_45;
	short second_ticks;
};

/* the same turns in the AI's global state: the longest wait left over from the tick before (threshold), the
   longest so far in this tick (maximum), and whether this tick's turn is taken */
struct s_ai_periodic_view
{
	byte field_0[6];
	short first_threshold;
	short first_maximum;
	bool first_used;
	byte field_b;
	short second_threshold;
	short second_maximum;
	bool second_used;
};

bool actor_can_update_path_location(long actor_index);

// Hands out two kinds of turn, each to at most one actor per tick, the first being the turn to update the
// path. A turn goes to an actor that has waited more than half a second and longer than any actor that was
// left without one on the tick before. An actor in the air waits for the first kind without being counted.
// @retail 0x1e3790
void actor_schedule_periodic_updates(long actor_index)
{
	s_actor_periodic_view *actor = (s_actor_periodic_view *)actor_moving_get(actor_index);
	actor->first_ticks++;
	actor->second_ticks++;
	bool first = false;
	bool eligible = actor_can_update_path_location(actor_index);
	if (eligible)
	{
		s_game_time_globals *time = g_game_time_globals;
		if (!((s_ai_periodic_view *)g_ai_shared_state)->first_used && actor->first_ticks > ((s_ai_periodic_view *)g_ai_shared_state)->first_threshold &&
			actor->first_ticks * time->rate > 0.5f)
		{
			actor->first_ticks = 0;
			((s_ai_periodic_view *)g_ai_shared_state)->first_used = true;
			first = true;
		}
		else if (actor->first_ticks > ((s_ai_periodic_view *)g_ai_shared_state)->first_maximum)
			((s_ai_periodic_view *)g_ai_shared_state)->first_maximum = actor->first_ticks;
	}
	actor->update_first = first;
	bool second = false;
	s_game_time_globals *time = g_game_time_globals;
	if (!((s_ai_periodic_view *)g_ai_shared_state)->second_used && actor->second_ticks > ((s_ai_periodic_view *)g_ai_shared_state)->second_threshold &&
		actor->second_ticks * time->rate > 0.5f)
	{
		actor->second_ticks = 0;
		((s_ai_periodic_view *)g_ai_shared_state)->second_used = true;
		second = true;
	}
	else if (actor->second_ticks > ((s_ai_periodic_view *)g_ai_shared_state)->second_maximum)
		((s_ai_periodic_view *)g_ai_shared_state)->second_maximum = actor->second_ticks;
	actor->update_second = second;
}

/* the jump height class in the character's movement settings */
struct s_actor_height_definition
{
	byte field_0[0x1a];
	short height_index;
};

/* the globals tag's height for each jump height class from 1 to 6 */
struct s_height_table
{
	byte field_0[0x98];
	real heights[6];
};

struct s_height_globals
{
	byte field_0[0xc8];
	long count;
	s_height_table *table;
};

// Returns the vertical speed for the jump height class of the character. Class 7 has no limit and gives
// 100000, and class 0 gives 0.
// @retail 0x1e20b0
real actor_get_jump_speed(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_actor_height_definition *definition = (s_actor_height_definition *)character_movement_settings_get(actor->tag_index);
	short height_index = definition->height_index;
	real result;
	if (height_index == 7)
		result = 100000.0f;
	else
	{
		short index = (height_index < 6 ? height_index : 6) - 1;
		real height = 0.0f;
		s_height_globals *globals = (s_height_globals *)g_globals_tag;
		if (index >= 0 && index < 6 && globals && globals->count > 0)
			height = globals->table->heights[index];
		result = (real)sqrt((height * 2.0f) * 6.417322635650635f);
	}
	return result;
}

/* The controls a unit takes for a tick: name is the animation mode, the two scales are the
   triggers, and forward, first and second the directions to face, aim and look in. */
struct s_actor_control_request
{
	long name;
	short mode;
	byte field_6[0x10 - 6];
	dword flags;
	vector3f movement;
	real first_scale;
	real second_scale;
	vector3f forward;
	vector3f first;
	vector3f second;
	vector3f third;
	byte field_58[0x7c - 0x58];
};

/* the same controls as the actor holds them */
struct s_actor_control_view
{
	byte field_0[8];
	bool reset;
	byte field_9[0x18 - 9];
	long unit_index;
	byte field_1c[0x7fc - 0x1c];
	long name;
	byte field_800[0xc];
	short mode;
	byte field_80e[2];
	dword flags;
	vector3f movement;
	real first_scale;
	real second_scale;
	vector3f forward;
	vector3f first;
	vector3f second;
	vector3f third;
};

struct s_unit_control_view
{
	byte field_0[0x130];
	long simulation_index;
	byte field_134[8];
	long player_index;
};

struct s_unit_control_input;
class c_simulation_world_state;
void unit_control_state_set_defaults(s_unit_control_input *state);
void unit_apply_control_state(long object_index, void *control);
void __stdcall unit_set_active(long unit_index, bool active);
void simulation_world_set_actor_control(c_simulation_world_state *world, long actor_index, const dword *state);

// Hands the actor's controls to its unit, and to the simulation world when the unit has an entry there. A
// unit with a player is left alone unless a flag of the local player assignments is set.
// @retail 0x1e4390
void actor_apply_unit_controls(long actor_index)
{
	s_actor_control_view *actor = (s_actor_control_view *)actor_moving_get(actor_index);
	s_unit_control_view *unit = (s_unit_control_view *)moving_object_get(actor->unit_index);
	if (unit->player_index == NONE || *((byte *)g_local_player_assignments + 6))
	{
		s_actor_control_request state;
		unit_control_state_set_defaults((s_unit_control_input *)&state);
		state.name = actor->name;
		state.flags = actor->flags;
		state.movement = actor->movement;
		state.first_scale = actor->first_scale;
		state.second_scale = actor->second_scale;
		state.mode = actor->mode;
		state.forward = actor->forward;
		state.first = actor->first;
		state.second = actor->second;
		state.third = actor->third;
		if (actor->reset)
		{
			unit_set_active(actor->unit_index, true);
			actor->reset = false;
		}
		unit_apply_control_state(actor->unit_index, &state);
		if (unit->simulation_index != NONE && !g_simulation_halted && *(long *)((byte *)g_simulation_shared_game + 8) != 0)
			simulation_world_set_actor_control((c_simulation_world_state *)g_simulation_shared_game, unit->simulation_index, (const dword *)&state);
	}
}

#include "object_markers.h"
#include "location_zones.h"
#include "object_tag_definitions.h"

struct s_actor_object_sample
{
	point3f point;
	point3f center;
	vector3f direction;
	dword location[2];
	vector3f velocity;
};

long character_general_settings_get(long index);
void actor_sample_object_motion(long object_index, s_actor_object_sample *sample);
void swarm_refresh_actor_motion(long index);
void unit_get_body_marker_position(long unit_index, point3f *position);
long object_get_controlling_parent(long object_index);
long __stdcall unit_find_usable_weapon(long object_index, long *holder_index);
void *actor_get_character_weapon_settings(long actor_index, long key);
void object_get_facing_vector(long object_index, vector3f *forward);
real normalize2d(point2f *vector);
real unit_get_combat_strength(long object_index);


/* Refreshes what the actor caches about its unit: its position and motion, whether its body marker lies
   in its cluster's zone, the vehicle it is in and its part there (driver, gunner or passenger), whether
   it flies or is in the air, its vitality and combat strength, and the directions it faces, aims and
   looks in. A swarm takes its motion from its creatures.
   The steering mode (+0x270) is 0 without a vehicle to drive and else follows from the vehicle's
   definition: 2 and 4 for flying vehicles that can or can't move sideways, 3 for ground vehicles that
   can, 5 for others that turn along arcs, 1 for the rest, which the actor does not steer. */
// @retail 0x1e3b60
void actor_refresh_movement_state(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	byte *actor_bytes = (byte *)actor;
	if (actor->is_swarm)
	{
		swarm_refresh_actor_motion(*(long *)(actor_bytes + 0x1c));
	}
	else
	{
		byte *movement = (byte *)character_general_settings_get(actor->tag_index);
		byte *object = (byte *)moving_object_get(actor->unit_index);
		long parent_index = *(long *)(object + 0x14);
		byte *parent = parent_index == NONE ? NULL : (byte *)moving_object_get(parent_index);
		short type = *(signed char *)(object + 0xaa);
		actor_sample_object_motion(actor->unit_index, (s_actor_object_sample *)(actor_bytes + 0x22c));
		point3f point;
		unit_get_body_marker_position(actor->unit_index, &point);
		actor_bytes[0x265] = location_point_in_zone_inline((s_location *)(actor_bytes + 0x250), &point, NULL);
		actor->is_flying = (movement[0] & 2) != 0 ||
			(type == 0 && *((byte *)moving_object_get(actor->unit_index) + 0x3dc) == 2);
		actor->is_driver = false;
		actor_bytes[0x267] = 0;
		actor->is_gunner = false;
		actor_bytes[0x269] = 0;
		actor->vehicle_index = NONE;
		*(short *)(actor_bytes + 0x270) = 0;
		actor->weapon_holder_index = NONE;
		/* the vehicle is the parent of the unit, or the unit itself */
		long carrier = parent && *(byte *)(parent + 0xaa) == 1 ? parent_index :
			*(byte *)(object + 0xaa) == 1 ? actor->unit_index : NONE;
		if (carrier != NONE)
		{
			long resolved = carrier;
			long root = object_get_controlling_parent(carrier);
			if (((s_moving_object_header *)g_object_headers->data)[root & 0xffff].type == 1)
				resolved = root;
			byte *carrier_object = (byte *)moving_object_get(resolved);
			actor->vehicle_index = resolved;
			if (*(long *)(carrier_object + 0x248) == actor->unit_index)
			{
				byte *definition = g_tag_instances[*(long *)carrier_object & 0xffff].bytes;
				if (*(short *)(definition + 0x1f0) != 6)
				{
					actor->is_driver = true;
					*(short *)(actor_bytes + 0x270) = 1;
					if ((bool)((*(dword *)(definition + 0x1ec) >> 11) & 1))
					{
						if ((bool)((*(dword *)(definition + 0x1ec) >> 12) & 1))
						{
							actor->is_flying = true;
							*(short *)(actor_bytes + 0x270) = ((bool)((*(dword *)(definition + 0x1ec) >> 13) & 1)) ? 2 : 4;
						}
						else if ((bool)((*(dword *)(definition + 0x1ec) >> 13) & 1))
							*(short *)(actor_bytes + 0x270) = 3;
						else
						{
							short mode = *(short *)(definition + 0x1f0);
							if (mode == 1 || mode == 0 || mode == 2)
								*(short *)(actor_bytes + 0x270) = 5;
						}
					}
				}
			}
		}
		parent_index = *(long *)(object + 0x14);
		if (parent_index != NONE)
		{
			s_moving_object_header *header = &((s_moving_object_header *)g_object_headers->data)[parent_index & 0xffff];
			if ((1 << header->type) & 3)
			{
				parent = header->object;
				if (*(long *)(parent + 0x24c) == actor->unit_index)
				{
					long holder = NONE;
					long held = unit_find_usable_weapon(parent_index, &holder);
					if (held != NONE && actor_get_character_weapon_settings(actor_index, *(long *)moving_object_get(held)))
					{
						actor->is_gunner = true;
						actor->weapon_holder_index = holder;
					}
				}
				if (!actor->is_gunner && !actor->is_driver && *(short *)(object + 0x1fc) != NONE)
				{
					s_unit_definition const *definition = (s_unit_definition const *)g_tag_instances[*(long *)parent & 0xffff].bytes;
					actor_bytes[0x269] = (byte)((*(dword *)((byte *)definition->unit.seats.address + *(short *)(object + 0x1fc) * 0xb0) >> 11) & 1);
				}
			}
		}
		if (*(long *)(object + 0x14) != NONE)
			actor_bytes[0x267] = !actor->is_driver;
		if (actor_can_update_path_location(actor_index))
		{
			actor->sector_index = NONE;
			actor_bytes[0x278] = 0;
		}
		/* a biped counts as airborne after 0.2 seconds in the air, unless it holds a pose */
		actor->is_airborne = false;
		if (*(byte *)(object + 0xaa) == 0 && actor->vehicle_index == NONE)
		{
			byte *unit = (byte *)moving_object_get(actor->unit_index);
			if (*(signed char *)(unit + 0x399) * g_game_time_globals->rate >= 0.2f &&
				*(short *)(unit + *(short *)(unit + 0x346) + 0x36) == 0)
				actor->is_airborne = true;
		}
		if (actor->is_driver)
			object_get_facing_vector(actor->vehicle_index, &actor->forward);
		else
			object_get_facing_vector(actor->unit_index, &actor->forward);
		if (!actor->is_flying)
		{
			if (normalize2d((point2f *)&actor->forward) > 0.0f)
				actor->forward.k = 0.0f;
			else
				actor->forward = *g_real_math_forward3d;
		}
		if (actor->is_gunner)
		{
			long held_index = actor->weapon_holder_index;
			s_moving_object_header *header = &((s_moving_object_header *)g_object_headers->data)[held_index & 0xffff];
			byte *held = header->object;
			byte held_bit = 0;
			if (header->type == 1)
				held_bit = (byte)((*(dword *)(g_tag_instances[*(long *)held & 0xffff].bytes + 0x1ec) >> 8) & 1);
			if (held_bit)
				object_get_facing_vector(held_index, (vector3f *)(actor_bytes + 0x29c));
			else
				*(vector3f *)(actor_bytes + 0x29c) = *(vector3f *)(held + 0x168);
		}
		else
			*(vector3f *)(actor_bytes + 0x29c) = *(vector3f *)(object + 0x168);
		*(vector3f *)(actor_bytes + 0x2a8) = *(vector3f *)(object + 0x18c);
		/* the left and up directions that go with the looking direction */
		vector3f *left = (vector3f *)(actor_bytes + 0x2b4);
		vector3f *forward = (vector3f *)(actor_bytes + 0x2c0);
		cross3f_staged(g_real_math_up3d, (vector3f *)(actor_bytes + 0x2a8), left);
		vector3f_normalize_get_length(left);
		cross3f_staged((vector3f *)(actor_bytes + 0x2a8), left, forward);
		*(long *)(actor_bytes + 0x2d0) = *(long *)(object + 0xec);
		*(long *)(actor_bytes + 0x2d4) = *(long *)(object + 0xf0);
		*(long *)(actor_bytes + 0x2d8) = *(long *)(object + 0x100);
		*(long *)(actor_bytes + 0x2dc) = *(long *)(object + 0xfc);
	}
	*(real *)(actor_bytes + 0x2cc) = unit_get_combat_strength(actor->unit_index);
	actor_bytes[0x2e0] = 0;
}

/* the part of a projectile definition that says how many of it may be attached before the unit reacts */
struct s_actor_child_limit_view
{
	byte field_0[0xbc];
	dword : 3;
	dword limited : 1;
	dword : 28;
	byte field_c0[0xe6 - 0xc0];
	short limit;
};

long actor_resolve_object_prop(long object_index, long actor_index, bool create);
long prop_tracking_ensure(long actor_index, long prop_ref_index, short mode);
void actor_force_prop_update(long actor_index, long prop_ref_index);
void actor_react_to_attacker(long actor_index, long prop_ref_index, vector3f const *direction);
short ai_player_index_get(long player_index);
void unit_animation_channel_blend_set(long object_index, short channel, real value, real time);
bool actor_behavior_queue_request(long index, short a, short b, long unknown, short c, short d, short e);

// Reacts to damage: starts to track the attacker, adds the damage to what that one has done (a fifth of it
// for a player) and to the actor's total, and asks for dialogue line 3 at most once a second. An actor in a
// vehicle that pays attention to the friendly player who hits it does so for 0.6 seconds more. Damage of
// type 11 requests behavior 0xc (flee projectile) once the unit carries as many attached projectiles as the
// first limited one allows.
// @retail 0x1e2570
void __stdcall actor_on_damage(long actor_index, word type, long object_index, real amount, long direction)
{
	long prop_ref_index = NONE;
	if (object_index != NONE)
	{
		prop_ref_index = actor_resolve_object_prop(object_index, actor_index, true);
		if (prop_ref_index != NONE)
		{
			s_prop_datum *reference = prop_ref_get(prop_ref_index);
			if (reference->tracking_index == NONE && g_ai_prop_types_table[reference->type].tracking_mode == 2)
				prop_tracking_ensure(actor_index, prop_ref_index, 3);
			actor_force_prop_update(actor_index, prop_ref_index);
			s_prop_tracking_view *view = NULL;
			if (reference->tracking_index != NONE)
			{
				s_prop_tracking *tracking = tracking_get(reference->tracking_index);
				if (tracking)
					view = &tracking->view;
			}
			s_ai_prop *prop = prop_get(reference->prop_index);
			if (view)
			{
				if (prop->is_player_controlled)
					view->weighted_damage_taken = amount * 0.2f + view->weighted_damage_taken;
				else
					view->weighted_damage_taken = amount + view->weighted_damage_taken;
				*(short *)((byte *)view + 0x28) = 0;
				view->is_recent_attacker = true;
			}
			*(real *)((byte *)prop + 0x2c) += amount > 1.0f ? 1.0f : amount;
			if (reference->state < 1)
				prop_ref_index = NONE;
			if (prop->is_player_controlled && !prop->is_hostile)
			{
				s_actor_view *actor = actor_get(actor_index);
				if (actor->vehicle_index != NONE)
				{
					long player_index = object_get(object_index)->player_index;
					if (player_index != NONE)
					{
						short player = ai_player_index_get(player_index);
						if (player == actor->attention_player_index || player == NONE)
						{
							actor->attention_player_index = player;
							actor->player_attention_ticks += (short)real_to_long((real)g_game_time_globals->ticks_per_second * 0.6f);
						}
					}
				}
			}
		}
		actor_react_to_attacker(actor_index, prop_ref_index, (vector3f const *)direction);
	}
	s_actor_view *actor = actor_get(actor_index);
	if (amount > 0.0f)
	{
		long time = g_game_time_globals->game_time;
		/* the actor is looked up again to match the original's code */
		if (*(long *)((byte *)actor_get(actor_index) + 0x308) == NONE
			|| time - *(long *)((byte *)actor_get(actor_index) + 0x308) > g_game_time_globals->ticks_per_second)
		{
			if (actor->unit_index != NONE)
				vocalization_request(3, actor->unit_index, object_index, NONE, type, NULL);
			*(long *)((byte *)actor + 0x308) = time;
		}
		*(real *)((byte *)actor + 0x318) += amount;
		if (actor->unit_index != NONE)
		{
			actor = actor_get(actor_index);
			short ticks = g_game_time_globals->ticks_per_second * 2;
			unit_animation_channel_blend_set(actor->unit_index, 12, 1.0f, 0.5f);
			*(short *)((byte *)actor + 0x6ce) = ticks;
		}
	}
	if (type == 11)
	{
		actor = actor_get(actor_index);
		if (actor->unit_index != NONE)
		{
			long child_index = object_get(actor->unit_index)->first_child_index;
			s_actor_child_limit_view *first_definition = NULL;
			short count = 0;
			short limit = 50;
			while (child_index != NONE)
			{
				s_slot_object_view *child = object_get(child_index);
				if (child->type == 5)
				{
					s_actor_child_limit_view *definition = (s_actor_child_limit_view *)g_tag_instances[child->tag_index & 0xffff].bytes;
					if (TEST_FIELD_BIT(definition->limited))
					{
						if (!first_definition)
						{
							limit = definition->limit;
							first_definition = definition;
						}
						count++;
					}
				}
				child_index = child->next_object_index;
			}
			if (count >= limit)
				actor_behavior_queue_request(actor_index, 12, 1, 3, 1, NONE, 0);
		}
	}
}

#include "ai_dialogue_requests.h"
// Has the actor comment on a weapon trade with a player: line 0xbc when the new weapon has the higher value
// in its definition, 0xbd when the old one has, 0xbe when they are equal. No weapon counts as 0.
// @retail 0x1e18f0
void __fastcall actor_on_weapon_trade(long actor_index, long old_weapon, long player_index, long new_weapon)
{
 long const *player_reference = &player_index;
 long const *weapon_reference = &new_weapon;
 byte *player = g_player_records->data + (*player_reference & 0xffff) * 0x21c;
 real old_value = 0.0f;
 real new_value = 0.0f;
 if (old_weapon != NONE)
 {
  byte *object = *(byte **)(g_object_headers->data + (old_weapon & 0xffff) * 12 + 8);
  old_value = *(real *)(g_tag_instances[*(long *)object & 0xffff].bytes + 0x238);
 }
 if (*weapon_reference != NONE)
 {
  byte *object = *(byte **)(g_object_headers->data + (*weapon_reference & 0xffff) * 12 + 8);
  new_value = *(real *)(g_tag_instances[*(long *)object & 0xffff].bytes + 0x238);
 }
 if (new_value > old_value)
 {
  if (actor_get(actor_index)->unit_index != NONE)
   vocalization_request(0xbc, actor_get(actor_index)->unit_index, *(long *)(player + 0x2c), NONE, NONE, 0);
 }
 else if (old_value > new_value)
 {
  if (actor_get(actor_index)->unit_index != NONE)
   vocalization_request(0xbd, actor_get(actor_index)->unit_index, *(long *)(player + 0x2c), NONE, NONE, 0);
 }
 else if (actor_get(actor_index)->unit_index != NONE)
  vocalization_request(0xbe, actor_get(actor_index)->unit_index, *(long *)(player + 0x2c), NONE, NONE, 0);
}

long character_vitality_settings_get(long character_index);
long character_general_settings_get(long character_index);
void object_set_vitality_limits(long unit_index, real *body, real *shield);
void __stdcall unit_strip_weapons(long unit_index);
bool __stdcall unit_give_weapon(long unit_index, long weapon_index, short mode);
short unit_give_grenades(long unit_index, short type, short count);
struct s_effect_owner;
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *creation);
void __stdcall object_request_deletion(long object_index);
void *character_grenade_settings_get(long character_index, short key);
struct s_squad_starting_location;
union vector2f;
struct s_swarm_placement;
struct s_path_node_position;
struct s_unit_request;
long __stdcall swarm_create_from_placement(long character_index, s_swarm_placement const *placement);
void squad_get_character_substitution_chance(long character_index, short mode, bool *enabled, bool *forced, real *value);
bool squad_roll_character_substitution(short squad_index, real probability);
long __stdcall actor_create_with_swarm_support(long entry_index, long squad_index, long unit_index, long perception_index, bool flag);
long __stdcall actor_initialize_unit_controller(long entry_index, long squad_index, long unit_index, bool flag);
long actor_choose_character_variant(long tag_index);
point3f *path_point_get_world_position(s_path_node_position const *point, point3f *out);
void yaw_pitch_get_forward_and_up(vector3f *forward, vector3f *up, vector2f const *rotation);
void object_get_facing_in_world(long object_index, vector3f *forward, vector3f *up);
real vector3f_normalize_get_length(vector3f *vector);
point3f *object_get_world_position(long object_index, point3f *position);
long unit_inventory_weapon_index(long unit_index, short weapon_index);
void object_hide_or_show(long object_index, bool flag);
bool unit_request_dispatch(long unit_index, s_unit_request *request);
void simulation_unit_begin_actor(long index);
void __stdcall swarm_delete(long perception_index);
void actor_initialize_unit_loadout(long primary_tag, long character_index, long unit_index, long secondary_tag, short grenade_type);

// Creates a unit or a swarm from a placement, with an actor to control it, and returns the actor or NONE.
// With substitute set the squad may replace the character, again and again, by the one its definition
// names. The weapons and grenades come from the placement, else from the squad. An object that gets no
// actor is deleted.
// @retail 0x1e0850
long __stdcall actor_create_from_placement(long character_index, long squad_index, s_squad_starting_location const *placement, bool substitute)
{
	long actor_index = NONE;
	{
		byte *definition = g_tag_instances[character_index & 0xffff].bytes;
		long unit_index = NONE, perception_index = NONE;
		byte *flags = (byte *)character_general_settings_get(character_index);
		byte *squad = squad_index == NONE ? NULL : *(byte **)((byte *)g_scenario + 0x164) + (squad_index & 0xffff) * 0x74;
		if (substitute && squad && squad_index != NONE)
		{
			bool replace = true;
			while (replace && *(long *)(definition + 0x28) != NONE)
			{
				bool enabled = false;
				real probability = 0.0f;
				bool forced = false;
				squad_get_character_substitution_chance(character_index, *(short *)(squad + 0x30), &enabled, &forced, &probability);
				replace = enabled ? squad_roll_character_substitution((short)squad_index, probability) : forced;
				if (replace)
				{
					character_index = *(long *)(definition + 0x28);
					definition = g_tag_instances[character_index & 0xffff].bytes;
					flags = (byte *)character_general_settings_get(character_index);
				}
			}
		}
		if (flags)
		{
			bool flag = false;
			if (squad) flag = (*(dword *)(squad + 0x20) >> 10) & 1;
			byte const *data = (byte const *)placement;
			if (*flags & 1)
			{
				perception_index = swarm_create_from_placement(character_index, (s_swarm_placement const *)placement);
			}
			else
			{
				byte creation[0xc4];
				object_placement_set_defaults(creation, *(long *)(definition + 0x10), NONE, 0);
				path_point_get_world_position((s_path_node_position const *)(data + 4), (point3f *)(creation + 0x1c));
				long variant = *(long *)(data + 0x30);
				if (!variant) variant = actor_choose_character_variant(character_index);
				*(long *)(creation + 0xc) = variant;
				yaw_pitch_get_forward_and_up((vector3f *)(creation + 0x28), (vector3f *)(creation + 0x34), (vector2f const *)(data + 0x14));
				unit_index = object_new_from_placement(creation);
				if (unit_index != NONE)
				{
					long primary = NONE, secondary = NONE;
					short grenade = NONE;
					byte *scenario = (byte *)g_scenario;
					long primary_index = NONE;
					if (*(short *)(data + 0x22) != NONE) primary_index = *(short *)(data + 0x22);
					else if (squad && *(short *)(squad + 0x3c) != NONE) primary_index = *(short *)(squad + 0x3c);
					if (primary_index >= 0 && primary_index < *(long *)(scenario + 0x98)) primary = *(long *)(*(byte **)(scenario + 0x9c) + primary_index * 0x28 + 4);
					long secondary_index = NONE;
					if (*(short *)(data + 0x24) != NONE) secondary_index = *(short *)(data + 0x24);
					else if (squad && *(short *)(squad + 0x3e) != NONE) secondary_index = *(short *)(squad + 0x3e);
					if (secondary_index >= 0 && secondary_index < *(long *)(scenario + 0x98)) secondary = *(long *)(*(byte **)(scenario + 0x9c) + secondary_index * 0x28 + 4);
					short grenade_index = *(short *)(data + 0x2c);
					if (grenade_index - 1 != NONE) grenade = grenade_index - 1;
					else if (squad && *(short *)(squad + 0x40) - 1 != NONE) grenade = *(short *)(squad + 0x40) - 1;
					actor_initialize_unit_loadout(primary, character_index, unit_index, secondary, grenade);
					actor_index = actor_initialize_unit_controller(character_index, squad_index, unit_index, flag);
				}
			}
			if (perception_index != NONE)
				actor_index = actor_create_with_swarm_support(character_index, squad_index, NONE, perception_index, flag);
			if (actor_index != NONE)
			{
				s_actor_view *actor = actor_get(actor_index);
				if (data[0x1c] & 1) actor->alert_state = 0;
				/* a distance to move straight ahead first */
				if (*(real *)(data + 0x38) > 0.0f)
				{
					point3f position;
					path_point_get_world_position((s_path_node_position const *)(data + 4), &position);
					vector3f direction;
					direction.i = (real)(cos(*(real *)(data + 0x14)) * cos(*(real *)(data + 0x18)));
					direction.j = (real)(sin(*(real *)(data + 0x14)) * cos(*(real *)(data + 0x18)));
					direction.k = (real)sin(*(real *)(data + 0x18));
					actor_start_directional_move(actor_index, &position, &direction, *(real *)(data + 0x38), NONE);
				}
				if (actor->unit_index != NONE)
				{
					/* the unit starts in flight (2) or in vertical movement, facing backward (1) */
					switch (*(short *)(data + 0x3e))
					{
					case 2:
					{
						byte *movement = (byte *)character_movement_settings_get(actor->character_index);
						if (movement && (*movement & 0x20))
						{
							byte request[0x20];
							*(long *)request = 0x2c;
							request[4] = true;
							unit_request_dispatch(actor->unit_index, (s_unit_request *)request);
						}
						break;
					}
					case 1:
					{
						vector3f forward;
						object_get_facing_in_world(actor->unit_index, &forward, NULL);
						forward.k = 0.0f;
						if (vector3f_normalize_get_length(&forward) > 0.0f)
						{
							byte request[0x20];
							*(long *)request = 0x22;
							object_get_world_position(actor->unit_index, (point3f *)(request + 4));
							*(real *)(request + 0x10) = forward.i * -1.0f;
							*(real *)(request + 0x14) = forward.j * -1.0f;
							request[0x18] = true;
							unit_request_dispatch(actor->unit_index, (s_unit_request *)request);
						}
						break;
					}
					}
				}
				if (actor->unit_index != NONE)
				{
					long weapon = unit_inventory_weapon_index(actor->unit_index, ai_object_get(actor->unit_index)->current_weapon);
					if (weapon != NONE &&
						*(long *)(g_tag_instances[ai_object_get(weapon)->definition_index & 0xffff].bytes + 0x2f4) != NONE)
						actor->has_deployable_weapon = true;
				}
				if (actor->unit_index != NONE && (data[0x1c] & 0x10))
					object_hide_or_show(actor->unit_index, true);
				simulation_unit_begin_actor(unit_index);
			}
			else
			{
				if (unit_index != NONE) object_request_deletion(unit_index);
				else if (perception_index != NONE) swarm_delete(perception_index);
			}
		}
	}
	return actor_index;
}

// Sets the body and shield strength of the unit and gives it its weapons and grenades. Difficulty 3 has
// values of its own if either is set, difficulty 2 takes the mean of those and the normal ones, and
// campaign modifier 12 doubles both. The number of grenades is random between the bounds of the character's
// grenade settings.
// @retail 0x1e04a0
void actor_initialize_unit_loadout(long primary_tag, long character_index, long unit_index, long secondary_tag, short grenade_type)
{
	real *limits = (real *)character_vitality_settings_get(character_index);
	if (limits)
	{
		short difficulty = g_current_game_options->state == 1 ? g_current_game_options->difficulty : (short)1;
		real body, shield;
		switch (difficulty)
		{
		case 3:
			body = limits[3];
			shield = limits[4];
			if (body <= 0.0f && shield <= 0.0f)
			{
				body = limits[1];
				shield = limits[2];
			}
			break;
		case 2:
			if (limits[3] <= 0.0f && limits[4] <= 0.0f)
			{
				body = limits[1];
				shield = limits[2];
			}
			else
			{
				body = (limits[1] + limits[3]) * 0.5f;
				shield = (limits[4] + limits[2]) * 0.5f;
			}
			break;
		default:
			body = limits[1];
			shield = limits[2];
			break;
		}
		if (g_current_game_options->state == 1 && g_campaign_modifiers_active[12])
		{
			body *= 2.0f;
			shield *= 2.0f;
		}
		if (body > 0.0f || shield > 0.0f)
			object_set_vitality_limits(unit_index, &body, &shield);
	}
	byte placement[0xc4];
	if (primary_tag != NONE)
	{
		unit_strip_weapons(unit_index);
		object_placement_set_defaults(placement, primary_tag, unit_index, 0);
		long weapon = object_new_from_placement(placement);
		if (weapon != NONE && !unit_give_weapon(unit_index, weapon, 1))
			object_request_deletion(weapon);
	}
	if (secondary_tag != NONE)
	{
		object_placement_set_defaults(placement, secondary_tag, unit_index, 0);
		long weapon = object_new_from_placement(placement);
		if (weapon != NONE)
		{
			byte *settings = (byte *)character_general_settings_get(character_index);
			if (!((settings[0] & 4) && unit_give_weapon(unit_index, weapon, 5)) &&
				!unit_give_weapon(unit_index, weapon, 1))
				object_request_deletion(weapon);
		}
	}
	if (grenade_type != NONE)
	{
		byte *settings = (byte *)character_grenade_settings_get(character_index, grenade_type);
		if (settings)
		{
			short lower = *(short *)(settings + 0x34);
			short upper = (short)(*(short *)(settings + 0x36) + 1);
			long count = ((random_next(&g_random_seeds->deterministic_seed) * (upper - lower)) >> 16) + lower;
			unit_give_grenades(unit_index, grenade_type, count);
		}
	}
}

bool __stdcall actor_update_object_knowledge(long actor_index, long object_index, long type,
	long prop_index, long unknown, long reference_index);

extern long g_ai_current_actor_index;
void actor_behavior_stamp_running(long actor_index);
void actor_schedule_periodic_updates(long actor_index);
void actor_refresh_sight_and_memory(long actor_index);
void actor_update_squad_reassignment(long actor_index);
void __stdcall dynamic_firing_points_update_actor(long actor_index);
void actor_assess_combat_situation(long actor_index);
void actor_assess_friendly_fire_risk(long actor_index);
void actor_update_timers(long actor_index);
void command_script_update_queue(long actor_index);
void __stdcall actor_behavior_run_decision_step(long actor_index);
void actor_behavior_current_update44(long actor_index);
void actor_reset_unit_controls(long actor_index);
void actor_behavior_current_update48(long actor_index);
void __stdcall swarm_update(long actor_index);
void command_script_apply_controls(long actor_index);
void actor_update_movement(long actor_index);
void actor_update_looking(long actor_index);
void __stdcall actor_update_weapon_fire(long actor_index);
void actor_apply_unit_controls(long actor_index);
void ai_assault_update();
void actor_remove_and_adjust_drops(long actor_index);
bool actor_can_update(long actor_index);
void actor_refresh_movement_state(long actor_index);

// Runs one actor for a tick: what it knows, its decisions and its behaviors, then its swarm, or the movement,
// aim and fire of its unit. An actor that actor_can_update has turned down (+0x6) does nothing.
// @retail 0x1e34e0
void actor_run_behavior_tick(long actor_index)
{
	byte *actor = (byte *)actor_get(actor_index);
	g_ai_current_actor_index = actor_index;
	if (actor[6])
	{
		actor_behavior_stamp_running(actor_index);
		actor_schedule_periodic_updates(actor_index);
		actor_refresh_sight_and_memory(actor_index);
		actor_update_squad_reassignment(actor_index);
		dynamic_firing_points_update_actor(actor_index);
		actor_assess_combat_situation(actor_index);
		actor_assess_friendly_fire_risk(actor_index);
		actor_update_timers(actor_index);
		/* the behaviors give their orders afresh each tick */
		byte *current = (byte *)actor_get(actor_index);
		memset(current + 0x41c, 0, 0x90);
		*(long *)(current + 0x450) = NONE;
		*(short *)(current + 0x454) = NONE;
		command_script_update_queue(actor_index);
		actor_behavior_run_decision_step(actor_index);
		actor_behavior_current_update44(actor_index);
		actor_reset_unit_controls(actor_index);
		actor_behavior_current_update48(actor_index);
		if (actor[7])
		{
			if (*(long *)(actor + 0x1c)) swarm_update(actor_index);
		}
		else
		{
			command_script_apply_controls(actor_index);
			actor_update_path_following(actor_index);
			actor_update_movement(actor_index);
			actor_update_looking(actor_index);
			actor_update_weapon_fire(actor_index);
			actor_apply_unit_controls(actor_index);
		}
	}
	g_ai_current_actor_index = NONE;
}

// Updates all active actors for a tick. It starts the turns of actor_schedule_periodic_updates anew and flags
// (+0x48) the next five actors in line. Then it removes the actors marked for deletion and refreshes the
// movement state of the others, and only after that it runs their behaviors.
// @retail 0x1e2f50
void actor_update_all()
{
	byte *globals = (byte *)g_ai_shared_state;
	*(short *)(globals + 6) = *(short *)(globals + 8);
	globals[3] = false;
	globals[4] = false;
	globals[0xa] = false;
	globals[0x10] = false;
	*(short *)(globals + 8) = 0;
	*(short *)(globals + 0xc) = *(short *)(globals + 0xe);
	*(short *)(globals + 0xe) = 0;
	/* the five actors come after the last one flagged, going on from the start of the pool */
	long last = 0;
	short remaining = 5;
	s_actor_iterator iterator;
	if (globals[1])
	{
		iterator.iterator.data = g_actors;
		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.active_only = true;
	}
	byte *actor;
	while ((actor = (byte *)actor_iterator_advance(&iterator)) != NULL) actor[0x48] = false;
	if (globals[1])
	{
		iterator.iterator.data = g_actors;
		iterator.iterator.index = NONE;
		iterator.iterator.datum_index = NONE;
		iterator.active_only = true;
	}
	while ((actor = (byte *)actor_iterator_advance(&iterator)) != NULL)
	{
		if (remaining <= 0) break;
		if ((short)iterator.actor_index > *(short *)(globals + 0x368)) { actor[0x48] = true; --remaining; }
		last = iterator.actor_index;
	}
	if (remaining > 0)
	{
		if (globals[1])
		{
			iterator.iterator.data = g_actors;
			iterator.iterator.index = NONE;
			iterator.iterator.datum_index = NONE;
			iterator.active_only = true;
		}
		while ((actor = (byte *)actor_iterator_advance(&iterator)) != NULL)
		{
			if (remaining <= 0) break;
			if ((short)iterator.actor_index > *(short *)(globals + 0x368)) break;
			last = iterator.actor_index;
			actor[0x48] = true;
			--remaining;
		}
		if (remaining > 0) last = NONE;
	}
	*(short *)(globals + 0x368) = (short)last;
	ai_assault_update();
	actor_iterator_initialize(&iterator, true);
	while ((actor = (byte *)actor_iterator_advance(&iterator)) != NULL)
	{
		if (actor[0xd])
		{
			long index = iterator.actor_index;
			byte *current = (byte *)actor_get(index);
			long unit = *(long *)(current + 0x18), proxy = *(long *)(current + 0x1c);
			actor_remove_and_adjust_drops(index);
			if (unit != NONE) object_request_deletion(unit);
			else if (proxy != NONE) swarm_delete(proxy);
		}
		else if (*(short *)(actor + 0x84) > 0)
		{
			long index = iterator.actor_index;
			g_ai_current_actor_index = index;
			if (actor_can_update(index)) actor_refresh_movement_state(index);
		}
	}
	actor_iterator_initialize(&iterator, true);
	while ((actor = (byte *)actor_iterator_advance(&iterator)) != NULL)
		if (*(short *)(actor + 0x84) > 0) actor_run_behavior_tick(iterator.actor_index);
}

/* a placement as actor_create_from_placement reads it, with the fields of a squad's starting location */
struct s_actor_position_state
{
	s_actor_position_state();
	long flags;
	point3f position;
	short output_index;
	byte unknown12[2];
	real yaw, pitch;
	long spawn_flags;
	short field20, field22, field24;
	byte unknown26[2];
	short field28, field2a, field2c, creature_count;
	long field30, field34;
	real field38;
	short field3c, field3e;
	byte field40;
	byte unknown41[0x60 - 0x41];
	short field60;
};
bool actor_change_activation(long actor_index, bool active);
bool biped_has_stable_support(long unit_index);
bool object_get_platform_velocity(long object_index, vector3f *velocity, bool required);
void swarm_apply_impulse(long perception_index, vector3f const *velocity);

// Creates an actor where a unit dies, in the squad of the unit's own actor, and returns it. For a swarm,
// mode is the number of creatures (3 if it is not positive), and they take over the speed of the platform
// on which the unit stood. An actor without a squad is activated at once.
// @retail 0x1e0fe0
long actor_spawn_on_unit_death(point3f const *point, long unit_index, long character_index, short mode)
{
	byte *object = *(byte **)(g_object_headers->data + (unit_index & 0xffff) * 12 + 8);
	short const *mode_reference = &mode;
	long squad_index = NONE;
	byte cleanup = false;
	s_actor_position_state placement;
	placement.position = *point;
	placement.output_index = NONE;
	placement.yaw = 0.0f;
	placement.pitch = 0.0f;
	placement.spawn_flags = 2;
	short requested_spawn_count = *mode_reference;
	placement.creature_count = requested_spawn_count > 0 ? requested_spawn_count : 3;
	long previous = *(long *)(object + 0x12c);
	if (previous != NONE)
	{
		byte *actor = (byte *)actor_get(previous);
		squad_index = *(long *)(actor + 0x30);
		cleanup = actor[0xc];
	}
	long result = actor_create_from_placement(character_index, squad_index, (s_squad_starting_location const *)&placement, false);
	if (result != NONE)
	{
		byte *actor = (byte *)actor_get(result);
		if (*(long *)(actor + 0x30) == NONE)
		{
			*(short *)(actor + 0x2c) = g_game_time_globals->ticks_per_second;
			actor[0x3c] = true;
			actor_change_activation(result, true);
		}
		actor[0xc] = cleanup;
		if (actor[7] && *(long *)(actor + 0x1c) != NONE)
		{
			dword mask = 1;
			byte *type_object = object;
			mask <<= type_object[0xaa];
			if ((mask & 1) && biped_has_stable_support(unit_index))
			{
				vector3f velocity;
				if (object_get_platform_velocity(unit_index, &velocity, true))
					swarm_apply_impulse(*(long *)(actor + 0x1c), &velocity);
			}
		}
	}
	return result;
}

// Adds an attached projectile to the props known to the actor if its configured radius is positive.
// @retail 0x1e2930
void __stdcall actor_on_projectile_attached(long object_index, long actor_index)
{
	long const *actor_reference = &actor_index;
	s_ai_object *object = ai_object_get(object_index);
	if (*(real *)(g_tag_instances[object->definition_index & 0xffff].bytes + 0xd0) > 0.0f)
		actor_update_object_knowledge(*actor_reference, object_index, 4, NONE, NONE, NONE);
}

void __stdcall object_prepare_for_freeing(long object_index, bool flag);
void __stdcall object_free_with_children(long object_index, bool flag);
void __stdcall object_request_deletion(long object_index);
void __stdcall swarm_delete(long index);
void actor_remove_and_adjust_drops(long actor_index);
bool actor_update_bsp_locations(long actor_index);
void squad_remove_actor(long actor_index, bool keep_count);
void actor_add_to_unassigned_list(long actor_index);

// Decides whether the actor is updated this tick and keeps the answer at +0x6. A swarm actor whose swarm is
// gone is removed. An actor that has no place in the structure BSP now loaded leaves its squad for the list
// of unassigned actors and is deactivated.
// @retail 0x1e35f0
bool actor_can_update(long actor_index)
{
	bool actor_active = actor_get(actor_index)->is_swarm;
	s_actor_view *actor = actor_get(actor_index);
	bool result = true;
	if (actor_active && *(long *)((byte *)actor + 0x1c) == NONE)
	{
		long object_index = actor->unit_index;
		/* written this way to match the original's code */
		long const *other_field = (long *)((byte *)actor + 0x1c);
		volatile long other_index = *other_field;
		actor_remove_and_adjust_drops(actor_index);
		if (object_index != NONE)
			object_request_deletion(object_index);
		else
		{
			long captured_index = other_index;
			if (captured_index != NONE)
				swarm_delete(captured_index);
		}
		result = false;
	}
	else
		*((byte *)actor + 0x506) = 0;
	if (*(short *)((byte *)actor + 0x3e) != g_scenario_loaded_structure && !actor_update_bsp_locations(actor_index))
	{
		*(long *)((byte *)actor + 0x34) = actor->squad_index;
		squad_remove_actor(actor_index, false);
		actor_add_to_unassigned_list(actor_index);
		s_actor_view *current = actor_get(actor_index);
		if (current->receives_updates)
		{
			current->receives_updates = false;
			*(long *)((byte *)current + 0x10) = g_game_time_globals->game_time;
			--*(short *)((byte *)g_ai_shared_state + 0x36a);
		}
		result = false;
	}
	*((byte *)actor + 6) = result;
	return result;
}

class c_actor_removal
{
public:
	__declspec(noinline) void actor_remove_with_objects(bool preserve);
};

// Removes the actor and deletes its swarm or its unit. With preserve set the unit is freed at once,
// otherwise it is only marked for deletion. The this pointer is the index of the actor: it is a member
// function to match the original's calling convention.
// @retail 0x1e2990
void c_actor_removal::actor_remove_with_objects(bool preserve)
{
	s_actor_view *actor = actor_get((long)this);
	long object_index = actor->unit_index;
	long other_index = *(long *)((byte *)actor + 0x1c);
	actor_remove_and_adjust_drops((long)this);
	if (object_index != NONE)
	{
		if (preserve)
		{
			object_prepare_for_freeing(object_index, true);
			object_free_with_children(object_index, true);
		}
		else
			object_request_deletion(object_index);
	}
	else if (other_index != NONE)
		swarm_delete(other_index);
}

#include "actor_shared_records.h"
real random_draw_fraction(dword *seed);
long game_time_seconds_to_ticks(real seconds);
void *character_grenade_settings_get(long character_index, short key);
long unit_inventory_weapon_index(long unit_index, short weapon_index);
void __stdcall unit_force_buttons_for_ticks(long unit_index, long ticks, long flags);
void weapon_set_ammunition_fraction(long weapon_index, real fraction);
void weapon_assign_ammunition_per_magazine(long weapon_index, short const *rounds);
void __stdcall actor_release_and_unlink(long actor_index, bool value);
long actor_find_active_weapon(long actor_index);
void *actor_get_current_weapon_settings(long actor_index);

/* Removes the actor from its unit and settles what the unit leaves behind. A unit that dies in combat,
   with its weapon drop timer running, may keep its buttons down (0x210000) and its weapon for 0.8 to 1.3
   seconds more. The chance comes from the settings for its weapon, kept between 0.1 and 0.6; when the
   actor pursues or aims at a target within 3 it is four times higher, but still at most 0.6. The unit may
   lose its grenades, always when grenades are off and never with campaign modifier 9. Its weapons get a
   random share of their ammunition, which campaign modifier 4 halves. The clump counts one more
   casualty. */
// @retail 0x1e2a90
void actor_remove_and_adjust_drops(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	byte *weapon_options = (byte *)actor_get_current_weapon_settings(actor_index);
	if (actor->activity_mode == 4 && actor->alert_state >= 3 && actor->unit_index != NONE)
	{
		s_ai_object *unit = ai_object_get(actor->unit_index);
		s_record_pool *objects = g_object_headers;
		if ((unit->unit_flags & 1) && *(signed char *)((byte *)unit + 0x1f5) > 0 &&
			(unit_inventory_weapon_index(actor->unit_index, ((s_ai_object_header *)objects->data)[actor->unit_index & 0xffff].object->current_weapon) != NONE ||
			unit_inventory_weapon_index(actor->unit_index, *((signed char *)((s_ai_object_header *)objects->data)[actor->unit_index & 0xffff].object + 0x213)) != NONE))
		{
			real probability;
			if (weapon_options)
			{
				probability = *(real *)(weapon_options + 0x58) < 0.1f ? 0.1f :
					(*(real *)(weapon_options + 0x58) > 0.6f ? 0.6f : *(real *)(weapon_options + 0x58));
			}
			else
				probability = 0.1f;
			if (actor->is_pursuing_aggressively || (*(short *)((byte *)actor + 0x722) > 0 &&
				*(real *)((byte *)actor + 0x764) < 3.0f))
			{
				real increased = probability * 4.0f;
				if (increased > 0.6f)
					increased = 0.6f;
				probability = probability > increased ? probability : increased;
			}
			if (probability > random_draw_fraction(&g_random_seeds->deterministic_seed))
			{
				real delay;
				if (weapon_options && *(real *)(weapon_options + 0x5c) != 0.0f)
				{
					delay = *(real *)(weapon_options + 0x5c) < 0.8f ? 0.8f :
						(*(real *)(weapon_options + 0x5c) > 1.3f ? 1.3f : *(real *)(weapon_options + 0x5c));
				}
				else
					delay = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0, 0.8f, 1.3f);
				long ticks = game_time_seconds_to_ticks(delay);
				unit_force_buttons_for_ticks(actor->unit_index, (short)ticks, 0x210000);
				((byte *)unit)[0x1f5] = (byte)ticks;
			}
		}
	}
	if (actor->unit_index != NONE)
	{
		s_ai_object *unit = ai_object_get(actor->unit_index);
		byte *grenade_options = (byte *)character_grenade_settings_get(actor->character_index,
			unit->selected_grenade_type);
		long weapons[2];
		for (long s = 0; s < 2; s++)
		{
			long const *unit_index = &actor->unit_index;
			s_record_pool *objects = g_object_headers;
			short slot = (&((s_ai_object_header *)objects->data)[*unit_index & 0xffff].object->current_weapon)[s];
			long weapon = NONE;
			if (slot != NONE)
				weapon = ((s_ai_object_header *)objects->data)[*unit_index & 0xffff].object->weapons[slot];
			weapons[s] = weapon;
		}
		if (!function_2ac270_get(9) &&
			(!g_ai_shared_state->grenades_enabled || (grenade_options &&
			*(real *)(grenade_options + 0x38) > random_next_real(&g_random_seeds->deterministic_seed, NULL, 0))))
			*(short *)((byte *)unit + 0x23e) = 0;
		if (weapon_options)
		{
			for (long i = 0; i < 2; i++)
			{
				if (weapons[i] != NONE)
				{
					if (*(real *)(weapon_options + 0x8c) > 0.0f || *(real *)(weapon_options + 0x90) > 0.0f)
					{
						real fraction = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
							*(real *)(weapon_options + 0x8c), *(real *)(weapon_options + 0x90));
						if (g_current_game_options->state == 1 && g_campaign_modifiers_active[4])
							fraction *= 0.5f;
						weapon_set_ammunition_fraction(weapons[i], fraction);
					}
					short minimum = *(short *)(weapon_options + 0x94);
					if (minimum > 0 || *(short *)(weapon_options + 0x96) > 0)
					{
						short upper = (short)(*(short *)(weapon_options + 0x96) + 1);
						short rounds[2];
						memset(rounds, 0, sizeof(rounds));
						rounds[0] = (short)((((upper - minimum) * random_next(&g_random_seeds->deterministic_seed)) >> 16) + minimum);
						if (g_current_game_options->state == 1 && g_campaign_modifiers_active[4])
							rounds[0] = (short)(rounds[0] * 0.5f);
						weapon_assign_ammunition_per_magazine(weapons[i], rounds);
					}
				}
			}
		}
	}
	if (actor->clump_object_index != NONE)
	{
		s_clump *clump = (s_clump *)element_502420_get(actor->clump_object_index);
		clump->casualty_count++;
	}
	actor_release_and_unlink(actor_index, 1);
}
