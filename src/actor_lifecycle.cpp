// @flags /O2 /arch:SSE /Gr
/* The life of an actor: its creation from a placement, the strength and weapons of its unit, its update every
   tick and its removal. Also what it caches about its unit, its reactions to damage, impulses and weapon
   trades, its arrival radius and the search for actors near a point. */

#include "object_kinds.h"
#include "unit_request_dispatch.h"
#include "string_handles.h"
#include "scenario_squads.h"
#include "base_definitions.h"
#include "weapon_definition.h"
#include "scenario_object_placement.h"
#include "vehicle_tag_definition.h"
#include "player_datum.h"
#include "actor_datum.h"
#include "unit_record.h"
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

#include "actor_lifecycle.h"
#include "character_tag_accessors.h"
#include "game_allegiances.h"
#include "actor_props.h"
#include "render_light_setup.h"
#include "actor_behavior_command_script.h"
#include "ai_path_locations.h"
#include "unit_object_type.h"
#include "units.h"
#include "simulation_world_and_updates.h"
#include "actor_unit_management.h"
#include "swarm_creature_motion.h"
#include "object_queries.h"
#include "creature_object_type.h"
#include "view_projection_and_weather.h"
#include "actor_threat_assessment.h"
#include "ai.h"
#include "unit_animation_layers.h"
#include "actor_behavior.h"
#include "damage.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "object_deletion.h"
#include "swarm_placement.h"
#include "squad_management.h"
#include "vocalization_selection.h"
#include "euler_vector_conversion.h"
#include "object_attachment.h"
#include "simulation_entity_create.h"
#include "unit_weapon_queries.h"
#include "unit_requests.h"
#include "simulation_objects.h"
#include "swarm.h"
#include "actor_object_knowledge.h"
#include "aim_assist_and_behavior_choice.h"
#include "prop_tracking_and_hazards.h"
#include "dynamic_firing_points.h"
#include "actor_state_and_controls.h"
#include "command_scripts.h"
#include "swarm_update.h"
#include "actor_movement.h"
#include "actor_aim_and_gaze.h"
#include "actor_firing_update.h"
#include "ai_assault_and_references.h"
#include "biped_platform_contact.h"
#include "moving_platform_velocity.h"
#include "actor_location_and_unit_state.h"
#include "random_fraction.h"
#include "game_time_conversion.h"
#include "weapons.h"

/* The actor faces along a, aims along b and looks along c. */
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
	actor->animation_mode = _animation_mode_default;
}

/* character_movement_settings_get supplies the arrival radius for movement on foot. */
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

/* The search uses each clump's position and team to decide whether to visit its members. */
struct s_actor_point_group
{
	long field_0;
	point3f point;
	short member_count;
	short team;
	byte field_14[4];
	long first_actor_index;
	byte field_1c[0x50 - 0x1c];
};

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
// there is none left. The search skips clumps at least 6 units beyond the radius.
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
						request->actors.next_index = ((s_actor_point_group *)g_clumps->data)[request->index & 0xffff].first_actor_index;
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
		while ((actor = clump_next_member(&request->actors)) != NULL)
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

// The search filters clumps by hostility toward the team in mode, as described in s_actor_point_request.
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

// Records the strength and unit direction of an impulse on the actor if it is above the threshold of its
// character. An impulse without a direction counts as one along the world's forward axis.
// @retail 0x1e28b0
void actor_record_impulse(long actor_index, const vector3f *direction, real magnitude)
{
	s_actor_impulse_view *actor = (s_actor_impulse_view *)actor_moving_get(actor_index);
	s_character_vitality_settings *definition = (s_character_vitality_settings *)character_vitality_settings_get(actor->tag_index);
	if (definition && magnitude > definition->impulse_threshold)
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

// Reports a nonzero aim direction only with a firing target, a tracked prop at threat level 7 or
// higher and an active combat group (type 14). The helpers stay out of line here to match the
// original's code.
#pragma inline_depth(0)
// @retail 0x1e1e50
bool actor_get_firing_direction(long actor_index, vector3f *direction)
{
	const long *index_reference = &actor_index;
	s_actor_moving *actor = (s_actor_moving *)(g_actors->data + (*index_reference & 0xffff) * sizeof(s_actor_moving));
	bool result = false;
	if (actor->prop_ref_index != NONE)
	{
		s_prop_tracking_view *view = prop_view_get_by_index(actor->prop_ref_index);
		if (view && view->threat_level > 6 && actor_behavior_find_level(*index_reference, 14) != NONE && actor->target_type > 0)
		{
			*direction = ((s_actor_view *)actor)->combat_direction;
			result = direction->i * direction->i + direction->j * direction->j + direction->k * direction->k > 0.0f;
		}
	}
	return result;
}
#pragma inline_depth()

/* Each timer counts ticks since the actor last received that update. */
struct s_actor_periodic_view
{
	byte field_0[0x40];
	bool can_update_path;
	byte field_41;
	short path_update_ticks;
	bool is_tracking_update_due;
	byte field_45;
	short tracking_update_ticks;
};

/* Each threshold holds the longest eligible wait left over from the previous tick.
   Each maximum tracks that wait for this tick, and each used flag records a granted update. */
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

// Each update goes to at most one actor per tick. Its wait must exceed half a second and the longest
// eligible wait left over from the previous tick. While actor_can_update_path_location is false,
// the first timer still runs but cannot win a path update or raise the next threshold.
// @retail 0x1e3790
void actor_schedule_periodic_updates(long actor_index)
{
	s_actor_periodic_view *actor = (s_actor_periodic_view *)actor_moving_get(actor_index);
	actor->path_update_ticks++;
	actor->tracking_update_ticks++;
	bool first = false;
	bool eligible = actor_can_update_path_location(actor_index);
	if (eligible)
	{
		s_game_time_globals *time = g_game_time_globals;
		if (!((s_ai_periodic_view *)g_ai_shared_state)->first_used && actor->path_update_ticks > ((s_ai_periodic_view *)g_ai_shared_state)->first_threshold &&
			actor->path_update_ticks * time->seconds_per_tick > 0.5f)
		{
			actor->path_update_ticks = 0;
			((s_ai_periodic_view *)g_ai_shared_state)->first_used = true;
			first = true;
		}
		else if (actor->path_update_ticks > ((s_ai_periodic_view *)g_ai_shared_state)->first_maximum)
			((s_ai_periodic_view *)g_ai_shared_state)->first_maximum = actor->path_update_ticks;
	}
	actor->can_update_path = first;
	bool second = false;
	s_game_time_globals *time = g_game_time_globals;
	if (!((s_ai_periodic_view *)g_ai_shared_state)->second_used && actor->tracking_update_ticks > ((s_ai_periodic_view *)g_ai_shared_state)->second_threshold &&
		actor->tracking_update_ticks * time->seconds_per_tick > 0.5f)
	{
		actor->tracking_update_ticks = 0;
		((s_ai_periodic_view *)g_ai_shared_state)->second_used = true;
		second = true;
	}
	else if (actor->tracking_update_ticks > ((s_ai_periodic_view *)g_ai_shared_state)->second_maximum)
		((s_ai_periodic_view *)g_ai_shared_state)->second_maximum = actor->tracking_update_ticks;
	actor->is_tracking_update_due = second;
}

/* The character's movement settings select a jump height class. */
struct s_actor_height_definition
{
	byte field_0[0x1a];
	short height_index;
};

/* The globals tag supplies heights for classes 1 through 6. */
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

/* The actor stores the controls in the same order as the unit request. */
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

// A player-controlled unit takes actor controls only if the local player assignments allow it.
// The simulation also gets the controls if the unit has an entry, simulation is running and the
// shared game has a world.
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


/* Caches the unit's motion, body marker zone test, vehicle role, flight and airborne states,
   vitality, combat strength and directions for facing, aiming and looking. A swarm takes its
   motion from its creatures. */
// @retail 0x1e3b60
void actor_refresh_movement_state(long actor_index)
{
	s_actor_moving *actor = actor_moving_get(actor_index);
	s_actor_view *motion = (s_actor_view *)actor;
	if (actor->is_swarm)
	{
		swarm_refresh_actor_motion(motion->swarm_index);
	}
	else
	{
		byte *movement = (byte *)character_general_settings_get(actor->tag_index);
		s_unit_record *object = (s_unit_record *)moving_object_get(actor->unit_index);
		long parent_index = object->parent_index;
		s_unit_record *parent = (s_unit_record *)(parent_index == NONE ? NULL : (byte *)moving_object_get(parent_index));
		short type = object->type;
		actor_sample_object_motion(actor->unit_index, (s_actor_object_sample *)((byte *)motion + 0x22c));
		point3f point;
		unit_get_body_marker_position(actor->unit_index, &point);
		motion->submerged_flag = location_point_in_zone_inline((s_location *)((byte *)motion + 0x250), &point, NULL);
		actor->is_flying = (movement[0] & 2) != 0 ||
			(type == _object_kind_biped && *((byte *)moving_object_get(actor->unit_index) + 0x3dc) == 2);
		actor->is_driver = false;
		motion->is_passenger = 0;
		actor->is_gunner = false;
		motion->is_in_boarding_seat = 0;
		actor->vehicle_index = NONE;
		motion->steering_mode = 0;
		actor->weapon_holder_index = NONE;
		/* Start with the parent vehicle or the unit itself, then prefer its controlling vehicle.
		   Steering mode 0 leaves steering to the unit. Modes 2 and 4 fly with and without sideways
		   movement, 3 strafes on the ground, 5 turns along arcs and 1 skips steering. */
		long carrier = parent && parent->object_type == _object_kind_vehicle ? parent_index :
			object->object_type == _object_kind_vehicle ? actor->unit_index : NONE;
		if (carrier != NONE)
		{
			long resolved = carrier;
			long root = object_get_controlling_parent(carrier);
			if (((s_moving_object_header *)g_object_headers->data)[root & 0xffff].type == _object_kind_vehicle)
				resolved = root;
			byte *carrier_object = (byte *)moving_object_get(resolved);
			actor->vehicle_index = resolved;
			if (*(long *)(carrier_object + 0x248) == actor->unit_index)
			{
				s_vehicle_tag_definition *definition = (s_vehicle_tag_definition *)g_tag_instances[*(long *)carrier_object & 0xffff].bytes;
				if (definition->type != 6)
				{
					actor->is_driver = true;
					motion->steering_mode = 1;
					if ((bool)((definition->flags >> 11) & 1))
					{
						if ((bool)((definition->flags >> 12) & 1))
						{
							actor->is_flying = true;
							motion->steering_mode = ((bool)((definition->flags >> 13) & 1)) ? 2 : 4;
						}
						else if ((bool)((definition->flags >> 13) & 1))
							motion->steering_mode = 3;
						else
						{
							short mode = definition->type;
							if (mode == 1 || mode == 0 || mode == 2)
								motion->steering_mode = 5;
						}
					}
				}
			}
		}
		parent_index = object->parent_index;
		if (parent_index != NONE)
		{
			s_moving_object_header *header = &((s_moving_object_header *)g_object_headers->data)[parent_index & 0xffff];
			if ((1 << header->type) & k_object_unit_mask)
			{
				parent = (s_unit_record *)header->object;
				if (parent->gunner_index == actor->unit_index)
				{
					long holder = NONE;
					long held = unit_find_usable_weapon(parent_index, &holder);
					if (held != NONE && actor_get_character_weapon_settings(actor_index, ((s_object_common_datum *)moving_object_get(held))->definition_index))
					{
						actor->is_gunner = true;
						actor->weapon_holder_index = holder;
					}
				}
				if (!actor->is_gunner && !actor->is_driver && object->parent_seat_index != NONE)
				{
					s_unit_definition const *definition = (s_unit_definition const *)g_tag_instances[parent->definition_index & 0xffff].bytes;
					motion->is_in_boarding_seat = (byte)((((s_unit_seat_definition *)definition->unit.seats.address)[object->parent_seat_index].flag_bits >> 11) & 1);
				}
			}
		}
		if (object->parent_index != NONE)
			motion->is_passenger = !actor->is_driver;
		if (actor_can_update_path_location(actor_index))
		{
			actor->sector_index = NONE;
			motion->cached_location_flag = 0;
		}
		/* A biped outside a vehicle counts as airborne after 0.2 seconds in the air with pose mode 0. */
		actor->is_airborne = false;
		if (object->object_type == _object_kind_biped && actor->vehicle_index == NONE)
		{
			s_biped_record *unit = (s_biped_record *)moving_object_get(actor->unit_index);
			if (unit->airborne_ticks * g_game_time_globals->seconds_per_tick >= 0.2f &&
				*(short *)((byte *)unit + unit->actions_offset + 0x36) == _unit_pose_none)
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
			if (header->type == _object_kind_vehicle)
				held_bit = (byte)((*(dword *)(g_tag_instances[*(long *)held & 0xffff].bytes + 0x1ec) >> 8) & 1);
			if (held_bit)
				object_get_facing_vector(held_index, &motion->aim_direction);
			else
				motion->aim_direction = *(vector3f *)(held + 0x168);
		}
		else
			motion->aim_direction = object->aim_direction;
		motion->look_direction = object->look_vector;
		vector3f *left = &motion->look_left;
		vector3f *upward = &motion->look_upward;
		cross3f_staged(g_real_math_up3d, &motion->look_direction, left);
		vector3f_normalize_get_length(left);
		cross3f_staged(&motion->look_direction, left, upward);
		motion->body_vitality_bits = object->body_vitality_bits;
		motion->shield_vitality_bits = object->shield_vitality_bits;
		motion->recent_body_damage_bits = object->lingering_body_damage_bits;
		motion->recent_shield_damage_bits = object->lingering_shield_damage_bits;
	}
	motion->combat_strength = unit_get_combat_strength(actor->unit_index);
	motion->has_cached_player_weight = 0;
}

/* Only projectiles with the limited flag count toward the first such projectile's limit. */
struct s_actor_child_limit_view
{
	byte field_0[0xbc];
	dword : 3;
	dword limited : 1;
	dword : 28;
	byte field_c0[0xe6 - 0xc0];
	short limit;
};

// The actor tracks damage by attacker, counting one fifth of player damage and all other damage.
// Positive damage adds to the actor's total. Requests for line 3 must be more than a second apart.
// Damage type 11 can make the actor flee from attached projectiles.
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
				view->attacker_age_ticks = 0;
				view->is_recent_attacker = true;
			}
			prop->damage_dealt += amount > 1.0f ? 1.0f : amount;
			if (reference->state < 1)
				prop_ref_index = NONE;
			/* In a vehicle, a hit from a friendly player adds 0.6 seconds of attention if the
			   AI player index matches the current one or the lookup returns NONE. */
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
		/* The repeated actor lookup matches the original's code. */
		if (actor_get(actor_index)->last_damage_callout_time == NONE
			|| time - actor_get(actor_index)->last_damage_callout_time > g_game_time_globals->ticks_per_second)
		{
			if (actor->unit_index != NONE)
				vocalization_request(3, actor->unit_index, object_index, NONE, type, NULL);
			actor->last_damage_callout_time = time;
		}
		actor->damage_since_taunt += amount;
		if (actor->unit_index != NONE)
		{
			actor = actor_get(actor_index);
			short ticks = g_game_time_globals->ticks_per_second * 2;
			unit_animation_channel_blend_set(actor->unit_index, 12, 1.0f, 0.5f);
			actor->dialogue_animation_ticks = ticks;
		}
	}
	if (type == 11)
	{
		actor = actor_get(actor_index);
		if (actor->unit_index != NONE)
		{
			long child_index = object_get(actor->unit_index)->first_child_index;
			s_actor_child_limit_view *first_definition = NULL;
			/* Only limited projectiles count. The first sets the threshold for flee behavior 12. */
			short count = 0;
			short limit = 50;
			while (child_index != NONE)
			{
				s_slot_object_view *child = object_get(child_index);
				if (child->type == _object_kind_projectile)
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
 s_player_datum *player = PLAYER_DATUM_AT(*player_reference);
 real old_value = 0.0f;
 real new_value = 0.0f;
 if (old_weapon != NONE)
 {
  byte *object = (byte *)OBJECT_DATUM_AT(old_weapon);
  old_value = ((s_weapon_definition const *)g_tag_instances[((s_object_common_datum *)object)->definition_index & 0xffff].bytes)->combat_strength;
 }
 if (*weapon_reference != NONE)
 {
  byte *object = *(byte **)(g_object_headers->data + (*weapon_reference & 0xffff) * 12 + 8);
  new_value = ((s_weapon_definition const *)g_tag_instances[((s_object_common_datum *)object)->definition_index & 0xffff].bytes)->combat_strength;
 }
 if (new_value > old_value)
 {
  if (actor_get(actor_index)->unit_index != NONE)
   vocalization_request(0xbc, actor_get(actor_index)->unit_index, player->unit_index, NONE, NONE, 0);
 }
 else if (old_value > new_value)
 {
  if (actor_get(actor_index)->unit_index != NONE)
   vocalization_request(0xbd, actor_get(actor_index)->unit_index, player->unit_index, NONE, NONE, 0);
 }
 else if (actor_get(actor_index)->unit_index != NONE)
  vocalization_request(0xbe, actor_get(actor_index)->unit_index, player->unit_index, NONE, NONE, 0);
}

struct s_unit_request;

// Returns the actor index for a new unit or swarm, or NONE. With substitute set, the squad can
// follow a chain of character replacements. Placement weapons and grenades override squad defaults.
// If actor creation fails, the new unit or swarm is discarded.
// @retail 0x1e0850
long __stdcall actor_create_from_placement(long character_index, long squad_index, s_squad_starting_location const *placement, bool substitute)
{
	long actor_index = NONE;
	{
		s_character_definition *definition = (s_character_definition *)g_tag_instances[character_index & 0xffff].bytes;
		long unit_index = NONE, swarm_index = NONE;
		byte *flags = (byte *)character_general_settings_get(character_index);
		s_squad_placement_definition *squad = squad_index == NONE ? NULL : (s_squad_placement_definition *)(g_scenario->squad_data + ((squad_index & 0xffff)) * 0x74);
		if (substitute && squad && squad_index != NONE)
		{
			bool replace = true;
			while (replace && definition->substitute_character_index != NONE)
			{
				bool enabled = false;
				real probability = 0.0f;
				bool forced = false;
				squad_get_character_substitution_chance(character_index, squad->substitution_mode, &enabled, &forced, &probability);
				replace = enabled ? squad_roll_character_substitution((short)squad_index, probability) : forced;
				if (replace)
				{
					character_index = definition->substitute_character_index;
					definition = (s_character_definition *)g_tag_instances[character_index & 0xffff].bytes;
					flags = (byte *)character_general_settings_get(character_index);
				}
			}
		}
		if (flags)
		{
			bool flag = false;
			if (squad) flag = (squad->flags >> 10) & 1;
			byte const *data = (byte const *)placement;
			if (*flags & 1)
			{
				swarm_index = swarm_create_from_placement(character_index, (s_swarm_placement const *)placement);
			}
			else
			{
				byte creation[0xc4];
				object_placement_set_defaults(creation, definition->unit_definition_index, NONE, 0);
				path_point_get_world_position(&placement->position, (point3f *)(creation + 0x1c));
				long variant = placement->variant;
				if (!variant) variant = actor_choose_character_variant(character_index);
				*(long *)(creation + 0xc) = variant;
				yaw_pitch_get_forward_and_up((vector3f *)(creation + 0x28), (vector3f *)(creation + 0x34), &placement->facing);
				unit_index = object_new_from_placement(creation);
				if (unit_index != NONE)
				{
					long primary = NONE, secondary = NONE;
					short grenade = NONE;
					s_loaded_scenario *scenario = g_scenario;
					long primary_index = NONE;
					if (placement->primary_weapon_index != NONE) primary_index = placement->primary_weapon_index;
					else if (squad && squad->primary_weapon_index != NONE) primary_index = squad->primary_weapon_index;
					if (primary_index >= 0 && primary_index < scenario->weapon_palette_count) primary = ((s_scenario_palette_entry *)scenario->weapon_palette)[primary_index].tag_index;
					long secondary_index = NONE;
					if (placement->secondary_weapon_index != NONE) secondary_index = placement->secondary_weapon_index;
					else if (squad && squad->secondary_weapon_index != NONE) secondary_index = squad->secondary_weapon_index;
					if (secondary_index >= 0 && secondary_index < scenario->weapon_palette_count) secondary = ((s_scenario_palette_entry *)scenario->weapon_palette)[secondary_index].tag_index;
					short grenade_index = placement->grenade_type;
					if (grenade_index - 1 != NONE) grenade = grenade_index - 1;
					else if (squad && *(short *)((byte *)squad + 0x40) - 1 != NONE) grenade = *(short *)((byte *)squad + 0x40) - 1;
					actor_initialize_unit_loadout(primary, character_index, unit_index, secondary, grenade);
					actor_index = actor_initialize_unit_controller(character_index, squad_index, unit_index, flag);
				}
			}
			if (swarm_index != NONE)
				actor_index = actor_create_with_swarm_support(character_index, squad_index, NONE, swarm_index, flag);
			if (actor_index != NONE)
			{
				s_actor_view *actor = actor_get(actor_index);
				if (placement->flags & 1) actor->alert_state = 0;
				/* A positive distance sends the actor straight ahead from its starting position. */
				if (placement->movement_distance > 0.0f)
				{
					point3f position;
					path_point_get_world_position(&placement->position, &position);
					vector3f direction;
					direction.i = (real)(cos(placement->facing.i) * cos(placement->facing.j));
					direction.j = (real)(sin(placement->facing.i) * cos(placement->facing.j));
					direction.k = (real)sin(placement->facing.j);
					actor_start_directional_move(actor_index, &position, &direction, placement->movement_distance, NONE);
				}
				if (actor->unit_index != NONE)
				{
					/* Mode 2 requests flight if allowed. Mode 1 requests vertical movement facing backward. */
					switch (placement->movement_mode)
					{
					case 2:
					{
						byte *movement = (byte *)character_movement_settings_get(actor->character_index);
						if (movement && (*movement & 0x20))
						{
							byte request[0x20];
							*(long *)request = _unit_request_takeoff;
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
							*(long *)request = _unit_request_enter_vertical;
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
						((s_weapon_definition const *)g_tag_instances[ai_object_get(weapon)->definition_index & 0xffff].bytes)->deployed_definition_index != NONE)
						actor->has_deployable_weapon = true;
				}
				if (actor->unit_index != NONE && (placement->flags & 0x10))
					object_hide_or_show(actor->unit_index, true);
				simulation_unit_begin_actor(unit_index);
			}
			else
			{
				if (unit_index != NONE) object_request_deletion(unit_index);
				else if (swarm_index != NONE) swarm_delete(swarm_index);
			}
		}
	}
	return actor_index;
}

// Sets vitality and equips the unit. If either special vitality limit is positive, difficulty 3
// uses both special limits and difficulty 2 averages each with its normal value. Campaign modifier
// 12 doubles both results. Grenade counts include both ends of the character's range.
// @retail 0x1e04a0
void actor_initialize_unit_loadout(long primary_tag, long character_index, long unit_index, long secondary_tag, short grenade_type)
{
	real *limits = (real *)character_vitality_settings_get(character_index);
	if (limits)
	{
		short difficulty = g_current_game->game_type == 1 ? g_current_game->difficulty : (short)1;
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
		if (g_current_game->game_type == 1 && g_campaign_modifiers_active[12])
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
		s_character_grenade_settings *settings = (s_character_grenade_settings *)character_grenade_settings_get(character_index, grenade_type);
		if (settings)
		{
			short lower = settings->minimum_count;
			short upper = (short)(settings->maximum_count + 1);
			long count = ((random_next(&g_random_seeds->deterministic_seed) * (upper - lower)) >> 16) + lower;
			unit_give_grenades(unit_index, grenade_type, count);
		}
	}
}

extern long g_ai_current_actor_index;
void actor_schedule_periodic_updates(long actor_index);
void actor_reset_unit_controls(long actor_index);
void actor_apply_unit_controls(long actor_index);
bool actor_can_update(long actor_index);

// Runs one actor for a tick: what it knows, its decisions and its behaviors, then its swarm, or the movement,
// aim and fire of its unit. An actor that actor_can_update has turned down (+0x6) does nothing.
// @retail 0x1e34e0
void actor_run_behavior_tick(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	g_ai_current_actor_index = actor_index;
	if (((byte *)actor)[6])
	{
		actor_behavior_stamp_running(actor_index);
		actor_schedule_periodic_updates(actor_index);
		actor_refresh_sight_and_memory(actor_index);
		actor_update_squad_reassignment(actor_index);
		dynamic_firing_points_update_actor(actor_index);
		actor_assess_combat_situation(actor_index);
		actor_update_threat_and_friendly_fire(actor_index);
		actor_update_timers(actor_index);
		/* Behaviors issue fresh orders each tick. */
		byte *current = (byte *)actor_get(actor_index);
		memset(current + 0x41c, 0, 0x90);
		*(long *)(current + 0x450) = NONE;
		*(short *)(current + 0x454) = NONE;
		command_script_update_queue(actor_index);
		actor_behavior_run_decision_step(actor_index);
		actor_behavior_current_tick(actor_index);
		actor_reset_unit_controls(actor_index);
		actor_behavior_current_update_controls(actor_index);
		if (((byte *)actor)[7])
		{
			if (actor->swarm_index) swarm_update(actor_index);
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

// Restarts periodic scheduling and flags up to five active actors at offset 0x48 in rotation.
// Removes actors marked for deletion. Among the rest, only those with positive activity_mode
// that pass actor_can_update refresh their movement state and run behaviors in the next pass.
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
	/* Selection resumes after the last actor flagged and wraps to the start of the pool. */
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
		else if (((s_actor_view *)actor)->activity_mode > 0)
		{
			long index = iterator.actor_index;
			g_ai_current_actor_index = index;
			if (actor_can_update(index)) actor_refresh_movement_state(index);
		}
	}
	actor_iterator_initialize(&iterator, true);
	while ((actor = (byte *)actor_iterator_advance(&iterator)) != NULL)
		if (((s_actor_view *)actor)->activity_mode > 0) actor_run_behavior_tick(iterator.actor_index);
}

// Spawns an actor at the given point in the dead unit's squad and activates it immediately if unsquadded.
// For swarms, a nonpositive count defaults to three creatures. If the dead biped
// had stable support, the swarm gets the platform velocity as an impulse when available.
// @retail 0x1e0fe0
long actor_spawn_on_unit_death(point3f const *point, long unit_index, long character_index, short creature_count)
{
	s_unit_record *object = UNIT_RECORD_AT(unit_index);
	short const *creature_count_reference = &creature_count;
	long squad_index = NONE;
	byte cleanup = false;
	s_actor_spawn_placement placement;
	placement.position = *point;
	placement.output_index = NONE;
	placement.yaw = 0.0f;
	placement.pitch = 0.0f;
	placement.spawn_flags = 2;
	short requested_spawn_count = *creature_count_reference;
	placement.creature_count = requested_spawn_count > 0 ? requested_spawn_count : 3;
	long previous = object->actor_index;
	if (previous != NONE)
	{
		byte *actor = (byte *)actor_get(previous);
		squad_index = ((s_actor_view *)actor)->squad_index;
		cleanup = actor[0xc];
	}
	long result = actor_create_from_placement(character_index, squad_index, (s_squad_starting_location const *)&placement, false);
	if (result != NONE)
	{
		byte *actor = (byte *)actor_get(result);
		if (((s_actor_view *)actor)->squad_index == NONE)
		{
			((s_actor_view *)actor)->reassignment_ticks = g_game_time_globals->ticks_per_second;
			actor[0x3c] = true;
			actor_change_activation(result, true);
		}
		actor[0xc] = cleanup;
		if (actor[7] && ((s_actor_view *)actor)->swarm_index != NONE)
		{
			dword mask = 1;
			byte *type_object = (byte *)object;
			mask <<= type_object[0xaa];
			if ((mask & 1) && biped_has_stable_support(unit_index))
			{
				vector3f velocity;
				if (object_get_platform_velocity(unit_index, &velocity, true))
					swarm_apply_impulse(((s_actor_view *)actor)->swarm_index, &velocity);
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

// Decides whether the actor is updated this tick and keeps the answer at +0x6. A swarm actor whose swarm is
// gone is removed. An actor that has no place in the structure BSP now loaded leaves its squad for the list
// of unassigned actors and is deactivated.
// @retail 0x1e35f0
bool actor_can_update(long actor_index)
{
	bool is_swarm = actor_get(actor_index)->is_swarm;
	s_actor_view *actor = actor_get(actor_index);
	bool result = true;
	if (is_swarm && actor->swarm_index == NONE)
	{
		long object_index = actor->unit_index;
		/* Written this way to match the original's code. */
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
	if (actor->bsp_index != g_scenario_loaded_structure && !actor_update_bsp_locations(actor_index))
	{
		actor->previous_squad_index = actor->squad_index;
		squad_remove_actor(actor_index, false);
		actor_add_to_unassigned_list(actor_index);
		s_actor_view *current = actor_get(actor_index);
		if (current->is_awake)
		{
			current->is_awake = false;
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
	__declspec(noinline) void actor_remove_with_objects(bool free_immediately);
};

// Removes the actor and deletes its swarm or its unit. With free_immediately set the unit is freed at once,
// otherwise it is only marked for deletion. The this pointer is the index of the actor: it is a member
// function to match the original's calling convention.
// @retail 0x1e2990
void c_actor_removal::actor_remove_with_objects(bool free_immediately)
{
	s_actor_view *actor = actor_get((long)this);
	long object_index = actor->unit_index;
	long swarm_index = actor->swarm_index;
	actor_remove_and_adjust_drops((long)this);
	if (object_index != NONE)
	{
		if (free_immediately)
		{
			object_prepare_for_freeing(object_index, true);
			object_free_with_children(object_index, true);
		}
		else
			object_request_deletion(object_index);
	}
	else if (swarm_index != NONE)
		swarm_delete(swarm_index);
}

#include "actor_shared_records.h"

/* Adjusts weapon and grenade drops before unlinking the actor and counts a casualty in its clump.
   A dying unit with a weapon drop timer running may keep both primary triggers down (0x210000)
   and hold its weapon for another 0.8 to 1.3 seconds. */
// @retail 0x1e2a90
void actor_remove_and_adjust_drops(long actor_index)
{
	s_actor_view *actor = actor_get(actor_index);
	s_character_weapon_settings *weapon_options = (s_character_weapon_settings *)actor_get_current_weapon_settings(actor_index);
	if (actor->activity_mode == 4 && actor->alert_state >= 3 && actor->unit_index != NONE)
	{
		s_ai_object *unit = ai_object_get(actor->unit_index);
		s_record_pool *objects = g_object_headers;
		if ((unit->unit_flags & 1) && ((s_unit_record *)unit)->signed_weapon_drop_ticks > 0 &&
			(unit_inventory_weapon_index(actor->unit_index, ((s_ai_object_header *)objects->data)[actor->unit_index & 0xffff].object->current_weapon) != NONE ||
			unit_inventory_weapon_index(actor->unit_index, *((signed char *)((s_ai_object_header *)objects->data)[actor->unit_index & 0xffff].object + 0x213)) != NONE))
		{
			real probability;
			if (weapon_options)
			{
				probability = weapon_options->death_fire_chance < 0.1f ? 0.1f :
					(weapon_options->death_fire_chance > 0.6f ? 0.6f : weapon_options->death_fire_chance);
			}
			else
				probability = 0.1f;
			/* The base chance ranges from 0.1 to 0.6. Aggressive pursuit or a firing target
			   with an aim distance below 3 units quadruples it, still capped at 0.6. */
			if (actor->is_pursuing_aggressively || (actor->target_type > 0 &&
				actor->aim_distance < 3.0f))
			{
				real increased = probability * 4.0f;
				if (increased > 0.6f)
					increased = 0.6f;
				probability = probability > increased ? probability : increased;
			}
			if (probability > random_draw_fraction(&g_random_seeds->deterministic_seed))
			{
				real delay;
				if (weapon_options && weapon_options->death_fire_duration != 0.0f)
				{
					delay = weapon_options->death_fire_duration < 0.8f ? 0.8f :
						(weapon_options->death_fire_duration > 1.3f ? 1.3f : weapon_options->death_fire_duration);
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
		s_character_grenade_settings *grenade_options = (s_character_grenade_settings *)character_grenade_settings_get(actor->character_index,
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
		/* Campaign modifier 9 preserves grenades even when grenades are disabled. */
		if (!campaign_modifier_is_active(9) &&
			(!g_ai_shared_state->grenades_enabled || (grenade_options &&
			grenade_options->discard_chance > random_next_real(&g_random_seeds->deterministic_seed, NULL, 0))))
			((s_unit_record *)unit)->both_grenade_counts = 0;
		/* Campaign modifier 4 halves both the random ammunition fraction and the random
		   round count when the weapon settings specify those ranges. */
		if (weapon_options)
		{
			for (long i = 0; i < 2; i++)
			{
				if (weapons[i] != NONE)
				{
					if (weapon_options->minimum_ammunition_fraction > 0.0f || weapon_options->maximum_ammunition_fraction > 0.0f)
					{
						real fraction = random_real_between(&g_random_seeds->deterministic_seed, NULL, 0,
							weapon_options->minimum_ammunition_fraction, weapon_options->maximum_ammunition_fraction);
						if (g_current_game->game_type == 1 && g_campaign_modifiers_active[4])
							fraction *= 0.5f;
						weapon_set_ammunition_fraction(weapons[i], fraction);
					}
					short minimum = weapon_options->minimum_rounds;
					if (minimum > 0 || weapon_options->maximum_rounds > 0)
					{
						short upper = (short)(weapon_options->maximum_rounds + 1);
						short rounds[2];
						memset(rounds, 0, sizeof(rounds));
						rounds[0] = (short)((((upper - minimum) * random_next(&g_random_seeds->deterministic_seed)) >> 16) + minimum);
						if (g_current_game->game_type == 1 && g_campaign_modifiers_active[4])
							rounds[0] = (short)(rounds[0] * 0.5f);
						weapon_assign_ammunition_per_magazine(weapons[i], rounds);
					}
				}
			}
		}
	}
	if (actor->clump_index != NONE)
	{
		s_clump *clump = (s_clump *)clump_get_by_index(actor->clump_index);
		clump->casualty_count++;
	}
	actor_release_and_unlink(actor_index, 1);
}
