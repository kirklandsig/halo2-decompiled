// @flags /O1 /Oi /arch:SSE /Gr
/* The motion sensor. For each local player it keeps a list of up to 16 objects, the units of players first
   and then the other units and creatures, and the last ten samples of up to 16 blips, which fade with age. */

#include "object_kinds.h"
#include "base_definitions.h"
#include "render_view_storage.h"
#include "player_datum.h"
#include "object_datum.h"
#include "object_lifecycle.h"
#include "player_control_gamepad_input.h"
#include "unit_request_ticks.h"
#include "units.h"
#include "network_voice.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_iterator.h"
#include <math.h>

#include "radar_blips.h"
#include "new_hud_frame.h"
#include "game_state_memory.h"
#include "object_queries.h"
#include "fullscreen_passes.h"
#include "simulation_entity_create.h"
#include "game_allegiances.h"
#include "camera_modes.h"
#include "render_light_setup.h"
#include "local_player_lookup.h"
#include "unit_grenade_state.h"
#include "unit_eye_position.h"
#include "game_time_conversion.h"
#include "radar_blip_rendering.h"

// These indices select colors in g_motion_sensor_blip_color_table.
enum e_sensor_blip_type
{
	_sensor_blip_none,
	_sensor_blip_self,
	_sensor_blip_ally,
	_sensor_blip_enemy,
	_sensor_blip_allied_vehicle,
	_sensor_blip_enemy_vehicle,
	_sensor_blip_pulse,
	_sensor_blip_speaking_ally,
	_sensor_blip_speaking_enemy
};

enum
{
	_sensor_blip_normal = 0,
	_sensor_blip_small,
	_sensor_blip_large,
	k_sensor_blip_size_count,
	k_sensor_object_count = 16,
	k_sensor_sample_count = 10,
	k_sensor_speaking_offset = _sensor_blip_speaking_enemy - _sensor_blip_enemy,
	// Only the first seat of a vehicle with several seats is tested for this label.
	k_sensor_hostile_seat_label = 0xa000082,

	// weapon_control_flags holds bits 16 through 23 of the unit's input buttons.
	k_sensor_fire_mask = (1 << (_input_primary_fire_held_bit - 16)) | (1 << (_input_offhand_trigger_21_bit - 16))
};

#define k_sensor_image_size 64.0f
#define k_sensor_image_radius 32.0f
#define k_sensor_search_range_scale 1.5f
#define k_sensor_search_interval_seconds 0.5f
#define k_sensor_vertical_speed_scale 0.33f
#define k_sensor_player_speed_scale 1.05f
#define k_sensor_yaw_offset 1.5707964f
#define k_sensor_sample_weight 0.1f
#define k_sensor_growth_exponent 3.5f
#define k_sensor_growth_scale 7.0f
#define k_sensor_pulse_period_seconds 2.1f
#define k_sensor_pulse_decay_end_seconds 2.0375f
#define k_sensor_pulse_time_offset_seconds 0.0625f
#define k_sensor_pulse_final_scale 0.4f
#define k_blip_pulse_radians_per_second 3.14159265f
#define k_blip_pulse_amplitude 0.033333335f
#define k_boarding_distance_squared 16.0f
#define k_boarding_speed_limit 1.5f
#define k_boarding_cone_half_angle 0.5235987715423107

struct s_motion_sensor_blip
{
	char x;
	char y;
	char type;
	char size_class;
};

struct s_motion_sensor_sample
{
	s_motion_sensor_blip blips[k_sensor_object_count];
	long count;
};

// Player units occupy the front of the list. Other units and creatures share the remaining slots.
struct s_motion_sensor_player
{
	__declspec(noinline) void motion_sensor_add_other_object(long object_index);
	s_motion_sensor_sample samples[k_sensor_sample_count];
	long objects[k_sensor_object_count];
	long nearby_count;
	long other_count;
};

// The ring runs from the newest sample to the oldest. update_ticks times the search for nonplayer objects.
struct s_motion_sensor_globals
{
	s_motion_sensor_player players[k_local_player_limit];
	long sample_index;
	long update_ticks;
};

/* An object with the fields used here. A creature has its team in the upper half of the place where a unit
   has its actor. */
struct s_sensor_object
{
	long definition_index;
	byte unknown04[0x30 - 0x4];
	point3f position;
	byte unknown3c[0x70 - 0x3c];
	vector3f forward;
	byte unknown7c[0xaa - 0x7c];
	byte type;
	byte unknownab[0xc1 - 0xab];
	byte motion_state_flags;
	byte unknownc2[0x10a - 0xc2];
	word : 2;
	word body_depleted : 1;
	word : 13;
	byte unknown10c[0x12c - 0x10c];
	union
	{
		long actor_index;
		struct
		{
			short unknown12c_low;
			short creature_team;
		};
	};
	byte unknown130[4];
	dword : 3;
	dword has_active_camouflage : 1;
	dword : 26;
	dword has_reported_motion : 1;
	short team;
	byte unknown13a[2];
	long player_index;
	byte unknown140[0x14a - 0x140];
	byte weapon_control_flags;
	byte unknown14b[0x248 - 0x14b];
	long driver_index;
	long gunner_index;
};

struct s_sensor_object_header
{
	byte unknown00[8];
	s_sensor_object *object;
};

// Creatures and units store their blip size at different places in the tag.
struct s_sensor_definition
{
	byte unknown00[0xbc];
	dword : 6;
	dword is_hidden_from_sensor : 1;
	dword : 25;
	byte unknownc0[2];
	short creature_blip_size;
	byte unknownc4[0x194 - 0xc4];
	short unit_blip_size;
	byte unknown196[0x1c8 - 0x196];
	long seat_count;
	s_unit_seat_definition *seats;
};

struct s_sensor_tag_globals
{
	byte unknown00[0x134];
	struct s_sensor_player_settings
	{
		byte unknown00[0x3c];
		real reference_speed;
	} *player_settings;
};

CHECK_SIZE(s_motion_sensor_blip, 4);
CHECK_SIZE(s_motion_sensor_globals, 0xbc8);
CHECK_OFFSET(s_sensor_object, motion_state_flags, 0xc1);
CHECK_OFFSET(s_sensor_object, creature_team, 0x12e);
CHECK_OFFSET(s_sensor_object, weapon_control_flags, 0x14a);
CHECK_OFFSET(s_sensor_definition, seat_count, 0x1c8);

s_motion_sensor_globals *g_motion_sensor_globals;
real g_motion_sensor_pulse_scale;
/* This script flag bypasses the motion and camouflage tests. */
bool g_motion_sensor_shows_all_objects;
real g_motion_sensor_pulse_decay_scale = 1.1f;
/* What the size class of a blip adds to its size. */
real g_motion_sensor_blip_size_offset_table[k_sensor_blip_size_count] = { 0.0f, -0.75f, 1.0f };

#define SENSOR_OBJECT(index) (((s_sensor_object_header *)g_object_headers->data)[(index) & 0xffff].object)
#define SENSOR_PLAYER(index) (&((s_player_datum *)g_player_records->data)[(index) & 0xffff])
#define SENSOR_DEFINITION(index) ((s_sensor_definition *)g_tag_instances[(index) & 0xffff].bytes)

#define local_player_get_unit_index(local_player_index) \
	(local_player_is_active(local_player_index) ? SENSOR_PLAYER(player_get_index(local_player_index))->unit_index : NONE)

// Adds the unit of a player to a sensor's list. The other object in its place moves to the end of the list,
// or drops out when the list is full.
// @retail 0x1a1c3e
inline void motion_sensor_add_nearby_object(s_motion_sensor_player *sensor, long object_index)
{
	if (sensor->nearby_count < k_sensor_object_count)
	{
		if (sensor->other_count)
		{
			if (sensor->other_count + sensor->nearby_count < k_sensor_object_count)
				sensor->objects[sensor->other_count + sensor->nearby_count] = sensor->objects[sensor->nearby_count];
			else
				sensor->other_count--;
		}
		sensor->objects[sensor->nearby_count] = object_index;
		sensor->nearby_count++;
	}
}

// Adds an object at the end of the list if there is room.
// @retail 0x1a1c8e
inline void s_motion_sensor_player::motion_sensor_add_other_object(long object_index)
{
	if (nearby_count + other_count < k_sensor_object_count)
	{
		objects[nearby_count + other_count] = object_index;
		other_count++;
	}
}

// Removes an entry of a sensor's list. The last entry of the same group takes its place, so the order
// changes.
// @retail 0x1a1cb5
inline void motion_sensor_remove_object(s_motion_sensor_player *sensor, long index)
{
	if (index >= 0)
	{
		if (index < sensor->nearby_count + sensor->other_count)
		{
			if (index < sensor->nearby_count)
			{
				if (index != sensor->nearby_count - 1)
					sensor->objects[index] = sensor->objects[sensor->nearby_count - 1];
				if (sensor->other_count)
					sensor->objects[sensor->nearby_count - 1] = sensor->objects[sensor->nearby_count + sensor->other_count - 1];
				sensor->nearby_count--;
			}
			else
			{
				if (index != sensor->nearby_count + sensor->other_count - 1)
					sensor->objects[index] = sensor->objects[sensor->nearby_count + sensor->other_count - 1];
				sensor->other_count--;
			}
		}
	}
}

// Removes the units of players from a sensor's list and keeps the other objects.
// @retail 0x1a1d2a
void motion_sensor_clear_nearby_objects(s_motion_sensor_player *sensor)
{
	for (long count = sensor->nearby_count; count; count--)
		motion_sensor_remove_object(sensor, 0);
}

// @retail 0x1a1d45
void motion_sensor_initialize(void)
{
	g_motion_sensor_globals = (s_motion_sensor_globals *)game_state_reserve_block("motion sensor", NULL, sizeof(s_motion_sensor_globals));
}

// Tells whether an object moves fast enough for the sensor. Vertical speed is scaled by 0.33. The unit of a
// player must reach 1.05 times a speed from the globals, any other object the minimum speed of the HUD's tag.
// @retail 0x1a1d55
bool motion_sensor_object_moving(long object_index)
{
	s_sensor_object *object = SENSOR_OBJECT(object_index);
	real speed = 0.0f;
	bool result = false;

	if (!(object->motion_state_flags & k_motion_at_rest))
	{
		vector3f velocity;
		object_root_read_velocities(object_index, &velocity, NULL);
		velocity.k *= k_sensor_vertical_speed_scale;
		speed = magnitude3d(&velocity);
	}
	if (((1 << object->type) & k_object_unit_mask) && object->player_index != NONE)
	{
		if (speed >= ((s_sensor_tag_globals *)g_globals_tag)->player_settings->reference_speed * k_sensor_player_speed_scale)
			result = true;
	}
	else
	{
		if (speed >= g_hud_tag_settings->motion_sensor_minimum_speed)
			result = true;
	}
	return result;
}

// Stores a point in a blip, with both coordinates limited to 0 to 64.
// @retail 0x1a1dfe
void motion_sensor_blip_set_position(point2f const *point, s_motion_sensor_blip *blip)
{
	real x = point->x < 0.0f ? 0.0f : (point->x > k_sensor_image_size ? k_sensor_image_size : point->x);
	real y = point->y < 0.0f ? 0.0f : (point->y > k_sensor_image_size ? k_sensor_image_size : point->y);
	blip->x = (char)x;
	blip->y = (char)y;
}

// A hostile actor takes precedence over the vehicle crew. Otherwise check the gunner, then
// the driver, then the first seat label. Unrecognized objects default to the allied blip.
// @retail 0x1a1e49
char motion_sensor_object_type(long local_player_index, long object_index)
{
	char result = _sensor_blip_none;
	long player_index = player_get_index(local_player_index);

	if (player_index != NONE)
	{
		s_player_datum *player = SENSOR_PLAYER(player_index);
		long team = player->team;

		if (object_index == NONE)
		{
			result = _sensor_blip_pulse;
		}
		else if (object_index == player->unit_index)
		{
			result = _sensor_blip_self;
		}
		else
		{
			s_sensor_object *object = SENSOR_OBJECT(object_index);
			long mask = 1 << object->type;

			if (mask & k_object_unit_mask)
			{
				// The crew can make an otherwise friendly vehicle hostile.
				if (mask & k_object_vehicle_flag)
				{
					if (object->actor_index == NONE || !game_is_team_hostile(object->team, team))
					{
						if (object->gunner_index != NONE)
						{
							if (game_is_team_hostile(SENSOR_OBJECT(object->gunner_index)->team, team))
								result = _sensor_blip_enemy_vehicle;
							else
								result = _sensor_blip_allied_vehicle;
						}
						else if (object->driver_index != NONE)
						{
							if (game_is_team_hostile(SENSOR_OBJECT(object->driver_index)->team, team))
								result = _sensor_blip_enemy_vehicle;
							else
								result = _sensor_blip_allied_vehicle;
						}
						else
						{
							s_sensor_definition *definition = SENSOR_DEFINITION(object->definition_index);
							result = _sensor_blip_allied_vehicle;
							if (definition->seat_count > 1)
							{
								if (definition->seats[0].label == k_sensor_hostile_seat_label)
									result = _sensor_blip_enemy_vehicle;
							}
						}
					}
					else
					{
						result = _sensor_blip_enemy_vehicle;
					}
				}
				else
				{
					// Speaking changes a biped's blip only in multiplayer.
					result = game_is_team_hostile(object->team, team) ? _sensor_blip_enemy : _sensor_blip_ally;
					if (g_current_game->game_type == _game_state_multiplayer && object->player_index != NONE &&
						voice_player_is_speaking(object->player_index & 0xffff))
					{
						if (result == _sensor_blip_enemy)
							result += (long)k_sensor_speaking_offset;
						else
							result = _sensor_blip_speaking_ally;
					}
				}
			}
			else if (mask & k_object_creature_flag)
			{
				// The creature team shares its bytes with part of the unit actor index.
				if (game_is_team_hostile(object->creature_team, team))
					result = _sensor_blip_enemy;
				else
					result = _sensor_blip_ally;
			}
		}
	}
	if (!result)
		result = _sensor_blip_ally;
	return result;
}

/* Limits a size class to 0 to 3, although g_motion_sensor_blip_size_offset_table has only three entries. */
static inline short motion_sensor_clamp_size_class(short size_class)
{
	if (size_class < _sensor_blip_normal)
		size_class = _sensor_blip_normal;
	else if (size_class > k_sensor_blip_size_count)
		size_class = k_sensor_blip_size_count;
	return size_class;
}

/* Sets the type and the size class of a blip from the object it shows. The class comes from the object's tag,
   and speaking blips get the large one in multiplayer. The volatile pointer to the parameter
   matches the original's code. */
// @retail 0x1a1faf
void motion_sensor_blip_set_type(long local_player_index, long object_index, s_motion_sensor_blip *blip)
{
	s_motion_sensor_blip *volatile *blip_address = &blip;
	char type = motion_sensor_object_type(local_player_index, object_index);
	s_motion_sensor_blip *current = *blip_address;

	current->type = type;
	if (object_index == NONE)
	{
		current->size_class = _sensor_blip_normal;
	}
	else
	{
		s_sensor_object *object = SENSOR_OBJECT(object_index);
		if ((1 << object->type) & k_object_unit_mask)
		{
			short size_class = SENSOR_DEFINITION(object->definition_index)->unit_blip_size;
			size_class = motion_sensor_clamp_size_class(size_class);
			blip->size_class = (char)size_class;
			if (g_current_game->game_type == _game_state_multiplayer &&
				(type == _sensor_blip_speaking_ally || type == _sensor_blip_speaking_enemy))
				blip->size_class = _sensor_blip_large;
		}
		else if ((1 << object->type) & k_object_creature_flag)
		{
			short size_class = SENSOR_DEFINITION(object->definition_index)->creature_blip_size;
			size_class = motion_sensor_clamp_size_class(size_class);
			blip->size_class = (char)size_class;
		}
	}
}

// Tells whether an object may be one of the other objects of a sensor: a unit without a player or a creature
// that its tag does not hide, and in both cases alive.
// @retail 0x1a2084
bool motion_sensor_object_valid(long object_index)
{
	s_sensor_object *object = (s_sensor_object *)object_try_get(object_index, NONE);
	bool result = false;
	long mask;
	if (!object)
		goto done;
	mask = 1 << object->type;
	if (mask & k_object_unit_mask)
	{
		if (object->player_index != NONE)
			goto done;
	}
	else
	{
		if (!(mask & k_object_creature_flag))
			goto done;
		if (TEST_FIELD_BIT(SENSOR_DEFINITION(object->definition_index)->is_hidden_from_sensor))
			goto done;
	}
	if (!TEST_FIELD_BIT(object->body_depleted))
		result = true;
done:
	return result;
}

// Units with either fire button held or a grenade throw in progress before release always show. Otherwise units
// need movement or reported motion and active camouflage hides them outside multiplayer. Creatures need
// movement. The script flag g_motion_sensor_shows_all_objects overrides these restrictions.
// @retail 0x1a20e6
long __stdcall motion_sensor_object_visible(long object_index)
{
	// The pointer to the parameter and the volatile read match the original's code.
	long const *object_index_reference = &object_index;
	s_sensor_object *object = SENSOR_OBJECT(*object_index_reference);
	bool using_weapon = false;
	bool camouflage_allows_blip = true;
	bool reported_motion = false;

	if ((1 << object->type) & k_object_unit_mask)
	{
		long grenade_state = unit_action_get_grenade_state(*object_index_reference);
		if ((object->weapon_control_flags & k_sensor_fire_mask) ||
			(grenade_state != _grenade_idle && grenade_state != _grenade_released))
			using_weapon = true;
		reported_motion = TEST_FIELD_BIT(object->has_reported_motion);
		camouflage_allows_blip = g_current_game->game_type == _game_state_multiplayer ||
			!TEST_FIELD_BIT(object->has_active_camouflage);
		if (using_weapon)
			goto visible;
	}
	bool moving = motion_sensor_object_moving(*(volatile long *)object_index_reference);
	if (camouflage_allows_blip && (moving || reported_motion))
		goto visible;
	if (!g_motion_sensor_shows_all_objects)
		return false;
visible:
	return true;
}

// The size class offsets the blip size and the marker without an object pulses every two seconds.
// @retail 0x1a2197
void motion_sensor_draw_blip(char type, point2f const *point, real brightness, real size, char size_class)
{
	color3f const *color = &g_motion_sensor_blip_color_table[type];
	real pulse_scale = 1.0f;
	real offset = g_motion_sensor_blip_size_offset_table[size_class];

	if (type == _sensor_blip_pulse)
		pulse_scale = ((real)sin(g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick *
			k_blip_pulse_radians_per_second) + 1.0f) * k_blip_pulse_amplitude + 1.0f;
	motion_sensor_draw_blip_quad(point, brightness, pulse_scale * size + offset, color, type == _sensor_blip_pulse);
}

// Clears the list and the samples of a local player and lets the next tick look up all objects again.
// @retail 0x1a221d
void motion_sensor_reset(long local_player_index)
{
	s_motion_sensor_globals *globals = g_motion_sensor_globals;
	s_motion_sensor_player *sensor = &globals->players[local_player_index];

	globals->update_ticks = 0;
	sensor->other_count = 0;
	sensor->nearby_count = 0;
	for (long i = 0; i < k_sensor_sample_count; i++)
		sensor->samples[i].count = 0;
}

// Sets the scale of the pulse for the current time. The pulse repeats every 2.1 seconds, and its scale falls
// from about 14.5 to 0.4 in that time.
// @retail 0x1a224e
void motion_sensor_update_pulse(void)
{
	real time = (real)fmod((double)g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick, (double)k_sensor_pulse_period_seconds);

	if (time < k_sensor_pulse_decay_end_seconds)
		g_motion_sensor_pulse_scale = 1.0f / ((time + k_sensor_pulse_time_offset_seconds) * g_motion_sensor_pulse_decay_scale);
	else
		g_motion_sensor_pulse_scale = k_sensor_pulse_final_scale;
}

PRIVATE inline real point3f_planar_distance_squared(point3f const *from, point3f const *to)
{
	point2f offset;
	offset.x = to->x - from->x;
	offset.y = to->y - from->y;
	return offset.x * offset.x + offset.y * offset.y;
}

// Fills the lists again with the units of players within 1.5 times the sensor's range, measured without
// height.
// @retail 0x1a2336
void motion_sensor_update_nearby_objects(void)
{
	point3f positions[k_local_player_limit];
	real range = g_hud_tag_settings->motion_sensor_range * k_sensor_search_range_scale;
	real range_squared = range * range;
	bool has_unit[k_local_player_limit];
	long i;

	for (i = 0; i < k_local_player_limit; i++)
	{
		has_unit[i] = false;
		if (local_player_is_active(i))
		{
			s_motion_sensor_player *sensor = &g_motion_sensor_globals->players[i];
			long unit_index = local_player_get_unit_index(i);
			if (unit_index != NONE)
			{
				has_unit[i] = true;
				motion_sensor_clear_nearby_objects(sensor);
				unit_get_eye_position(unit_index, &positions[i]);
			}
		}
	}

	// Walk the players once and add each unit to every sensor in range.
	s_data_datum_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_datum_iterator_next(&iterator))
	{
		s_player_datum *player = (s_player_datum *)iterator.datum;
		if (player->unit_index != NONE)
		{
			s_sensor_object *unit = SENSOR_OBJECT(player->unit_index);
			bool any_sensor_has_room = false;
			s_motion_sensor_player *sensor;
			point3f *position;
			for (i = 0, position = positions, sensor = g_motion_sensor_globals->players; i < k_local_player_limit; i++, sensor++, position++)
			{
				if (has_unit[i] && sensor->nearby_count < k_sensor_object_count)
				{
					any_sensor_has_room = true;
					if (range_squared >= point3f_planar_distance_squared(position, &unit->position))
						motion_sensor_add_nearby_object(sensor, player->unit_index);
				}
			}
			if (!any_sensor_has_room)
				break;
		}
	}
}

// Empties the lists of the local players who have a unit.
// @retail 0x1a24a5
void motion_sensor_clear_objects(void)
{
	s_motion_sensor_player *sensor = g_motion_sensor_globals->players;

	for (long i = 0; i < k_local_player_limit; i++, sensor++)
	{
		if (local_player_is_active(i) && local_player_get_unit_index(i) != NONE)
		{
			sensor->other_count = 0;
			motion_sensor_clear_nearby_objects(sensor);
		}
	}
}

// Adds the units without a player and the creatures within 1.5 times the sensor's range, measured without
// height, until the lists are full.
// @retail 0x1a2505
void motion_sensor_update_other_objects(void)
{
	point3f positions[k_local_player_limit];
	bool has_unit[k_local_player_limit];
	real range = g_hud_tag_settings->motion_sensor_range * k_sensor_search_range_scale;
	real range_squared = range * range;
	long i;

	for (i = 0; i < k_local_player_limit; i++)
	{
		has_unit[i] = false;
		if (local_player_is_active(i))
		{
			long unit_index = local_player_get_unit_index(i);
			if (unit_index != NONE)
			{
				has_unit[i] = true;
				unit_get_eye_position(unit_index, &positions[i]);
			}
		}
	}

	struct
	{
		s_sensor_object *object;
		s_object_table_cursor iterator;
	} state;
	// Only active units and creatures can fill the remaining slots.
	object_iterator_new(&state.iterator, (k_object_unit_mask | k_object_creature_flag), k_object_header_active);
	while ((state.object = (s_sensor_object *)object_advance_walk(&state.iterator)) != NULL)
	{
		if (motion_sensor_object_valid(state.iterator.object_index))
		{
			bool any_sensor_has_room = false;
			for (i = 0; i < k_local_player_limit; i++)
			{
				s_motion_sensor_player *sensor = &g_motion_sensor_globals->players[i];
				if (has_unit[i] && sensor->other_count + sensor->nearby_count < k_sensor_object_count)
				{
					any_sensor_has_room = true;
					if (range_squared >= point3f_planar_distance_squared(&positions[i], &state.object->position))
						sensor->motion_sensor_add_other_object(state.iterator.object_index);
				}
			}
			if (!any_sensor_has_room)
				break;
		}
	}
}

// Fills the current sample of a local player with the listed objects that show and are within the sensor's
// range. The direction in which the player looks points up in the image.
// @retail 0x1a264e
void motion_sensor_build_sample(long local_player_index)
{
	s_motion_sensor_player *sensor = &g_motion_sensor_globals->players[local_player_index];
	s_motion_sensor_sample *sample = &sensor->samples[g_motion_sensor_globals->sample_index];
	long unit_index = local_player_get_unit_index(local_player_index);

	sample->count = 0;
	if (unit_index != NONE)
	{
		// Rotate world offsets so the player faces the top of the image.
		real facing = g_player_control_globals->entries[local_player_index].yaw + k_sensor_yaw_offset;
		real sine = (real)sin(-facing);
		real scale = 1.0f / g_hud_tag_settings->motion_sensor_range;
		real cosine = (real)cos(-facing);
		point3f origin;
		unit_get_eye_position(unit_index, &origin);

		long count = sensor->nearby_count + sensor->other_count;
		for (long i = 0; i < count && sample->count < k_sensor_object_count; i++)
		{
			long object_index = sensor->objects[i];
			s_sensor_object *object = (s_sensor_object *)object_try_get(object_index, NONE);
			if (object && (byte)motion_sensor_object_visible(object_index))
			{
				real dx = object->position.x - origin.x;
				real dy = object->position.y - origin.y;
				real range = g_hud_tag_settings->motion_sensor_range;
				if (dx * dx + dy * dy < range * range)
				{
					s_motion_sensor_blip *blip = &sample->blips[sample->count++];
					point2f point;
					// Map the range circle to the sensor image.
					point.x = dy * sine - dx * cosine;
					point.y = dy * cosine + dx * sine;
					point.x = (point.x * scale + 1.0f) * k_sensor_image_radius;
					point.y = (point.y * scale + 1.0f) * k_sensor_image_radius;
					motion_sensor_blip_set_position(&point, blip);
					motion_sensor_blip_set_type(local_player_index, object_index, blip);
				}
			}
		}
	}
}

// Draws the sensor of a local player around a point, given in pixels from the corner of the view. The older a
// sample is, the darker and larger are its blips. Only view types 0 and 1 show the sensor.
// camera_get_view_type returns 2 for scripted views and 3 as its fallback.
// @retail 0x1a2823
void motion_sensor_render(long local_player_index, short const *origin)
{
	short mode = (short)camera_get_view_type(local_player_index);
	point2f center;

	center.x = (real)(origin[0] + g_render_view_storage.camera.left);
	center.y = (real)(origin[1] + g_render_view_storage.camera.top);
	if (mode != _camera_view_other && mode != _camera_view_scripted)
	{
		s_motion_sensor_player *sensor = &g_motion_sensor_globals->players[local_player_index];
		motion_sensor_begin_blips();
		// The newest sample is brightest. Older samples spread out as they fade.
		for (long i = 0, remaining = k_sensor_sample_count; remaining > 0; i++, remaining--)
		{
			s_motion_sensor_sample *sample = &sensor->samples[
				(g_motion_sensor_globals->sample_index + i) % k_sensor_sample_count];
			real fraction = (real)remaining * k_sensor_sample_weight;
			real brightness = fraction * fraction;
			fraction = pow(1.0f - fraction, k_sensor_growth_exponent) * k_sensor_growth_scale + 1.0f;
			for (long j = 0; j < sample->count; j++)
			{
				s_motion_sensor_blip *blip = &sample->blips[j];
				if (blip->type)
				{
					point2f point;
					point.x = (real)blip->x;
					point.y = (real)blip->y;
					motion_sensor_draw_blip(blip->type, &point, brightness, fraction, blip->size_class);
				}
			}
		}
		motion_sensor_finish_and_composite(&center, g_motion_sensor_pulse_scale);
	}
}

// Checks the nonplayer list for an enemy vehicle with a boarding seat, speed below 1.5 and distance
// below 4 units and a direction more than 30 degrees from the player's forward direction.
// @retail 0x1a2965
bool motion_sensor_enemy_vehicle_outside_front_cone(long local_player_index)
{
	long player_index = player_get_index(local_player_index);
	bool result = false;

	if (player_index != NONE)
	{
		s_player_datum *player = SENSOR_PLAYER(player_index);
		if (player->unit_index != NONE)
		{
			s_motion_sensor_player *sensor = &g_motion_sensor_globals->players[local_player_index];
			s_sensor_object *unit = SENSOR_OBJECT(player->unit_index);
			point3f unit_position;
			object_get_world_position(player->unit_index, &unit_position);
			for (long i = 0; i < sensor->other_count; i++)
			{
				long object_index = sensor->objects[sensor->nearby_count + i];
				if (object_index != NONE)
				{
					s_sensor_object *object = (s_sensor_object *)object_try_get(object_index, k_object_unit_mask);
					if (object && ((1 << object->type) & k_object_vehicle_flag) &&
						motion_sensor_object_type(local_player_index, object_index) == _sensor_blip_enemy_vehicle)
					{
						point3f position;
						object_get_world_position(object_index, &position);
						real dx = position.x - unit_position.x;
						real dy = position.y - unit_position.y;
						real dz = position.z - unit_position.z;
						// Check distance and speed before testing the view angle.
						if (k_boarding_distance_squared > dz * dz + dy * dy + dx * dx)
						{
							vector3f velocity;
							object_root_read_velocities(object_index, &velocity, NULL);
							if (k_boarding_speed_limit > magnitude3d(&velocity))
							{
								vector3f direction;
								direction.i = object->position.x - unit->position.x;
								direction.j = object->position.y - unit->position.y;
								direction.k = object->position.z - unit->position.z;
								vector3f_normalize_get_length(&direction);
								if (direction.k * unit->forward.k + direction.j * unit->forward.j +
									direction.i * unit->forward.i < (real)cos(k_boarding_cone_half_angle))
								{
									s_sensor_definition *definition = SENSOR_DEFINITION(object->definition_index);
									// A single boarding seat is enough.
									for (long j = 0; j < definition->seat_count; j++)
									{
										if (TEST_FIELD_BIT(definition->seats[j].flags.is_boarding_seat))
										{
											result = true;
											break;
										}
									}
									if (result)
										break;
								}
							}
						}
					}
				}
			}
		}
	}
	return result;
}

// Checks for enemy bipeds or vehicles within horizontal sensor range, even if they have no visible blip.
// The loop skips the player list and the type mask excludes creatures. The volatile read matches the
// original's code.
// @retail 0x1a2b6b
bool motion_sensor_enemy_nearby(long local_player_index)
{
	long player_index = player_get_index(local_player_index);
	bool result = false;

	if (player_index != NONE)
	{
		s_player_datum *player = SENSOR_PLAYER(player_index);
		if (((s_player_datum volatile *)player)->unit_index != NONE)
		{
			real range = g_hud_tag_settings->motion_sensor_range;
			s_motion_sensor_player *sensor = &g_motion_sensor_globals->players[local_player_index];
			real range_squared = range * range;
			s_sensor_object *unit = SENSOR_OBJECT(player->unit_index);
			for (long i = 0; i < sensor->other_count; i++)
			{
				long object_index = sensor->objects[sensor->nearby_count + i];
				if (object_index != NONE)
				{
					s_sensor_object *object = (s_sensor_object *)object_try_get(object_index, k_object_unit_mask);
					if (object)
					{
						long type = motion_sensor_object_type(local_player_index, object_index);
						if (type == _sensor_blip_enemy_vehicle || type == _sensor_blip_enemy)
						{
							real dx = object->position.x - unit->position.x;
							real dy = object->position.y - unit->position.y;
							if (range_squared >= dy * dy + dx * dx)
							{
								result = true;
								break;
							}
						}
					}
				}
			}
		}
	}
	return result;
}

// Advances the pulse, refreshes the lists and takes a new sample for each active local player. The units of
// players are looked up on every tick, the other objects only about every half second.
// @retail 0x1a22b4
void motion_sensor_sample_players(void)
{
	motion_sensor_update_pulse();
	if (g_motion_sensor_globals->update_ticks == 0)
	{
		motion_sensor_clear_objects();
		motion_sensor_update_nearby_objects();
		motion_sensor_update_other_objects();
		g_motion_sensor_globals->update_ticks = game_time_seconds_to_ticks(k_sensor_search_interval_seconds);
	}
	else
	{
		motion_sensor_update_nearby_objects();
		g_motion_sensor_globals->update_ticks--;
	}
	if (g_motion_sensor_globals->sample_index == 0)
		g_motion_sensor_globals->sample_index = k_sensor_sample_count - 1;
	else
		g_motion_sensor_globals->sample_index--;
	for (long i = 0; i < k_local_player_limit; i++)
	{
		if (local_player_is_active(i))
			motion_sensor_build_sample(i);
	}
}
