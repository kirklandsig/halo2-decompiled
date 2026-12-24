// @flags /O1 /Oi /arch:SSE /Gr
/* The motion sensor. For each local player it keeps a list of up to 16 objects, the units of players first
   and then the other units and creatures, and the last ten samples of up to 16 blips, which fade with age. */

#include "base_definitions.h"
#include "camera_storage.h"
#include "globals.h"
#include "real_math_types.h"
#include "object_iterator.h"
#include <math.h>

/* A blip at a point of the sensor's image, which is 64 by 64 with the player in the middle. The types are: 0
   none, 1 the player, 2 an ally, 3 an enemy, 4 an allied or empty vehicle, 5 an enemy vehicle, 6 no object
   (it pulses), 7 an ally who speaks, 8 an enemy who speaks. height is a class of size, not a height: 0
   normal, 1 small, 2 large. */
struct s_motion_sensor_blip
{
	char x;
	char y;
	char type;
	char height;
};

struct s_motion_sensor_sample
{
	s_motion_sensor_blip blips[16];
	long count;
};

/* The sensor of a local player. objects holds nearby_count units of players and then other_count other
   objects. */
struct s_motion_sensor_player
{
	__declspec(noinline) void motion_sensor_add_other_object(long object_index);
	s_motion_sensor_sample samples[10];
	long objects[16];
	long nearby_count;
	long other_count;
};

/* sample_index is the newest sample; the older ones follow it. update_ticks counts down to the next search
   for other objects. */
struct s_motion_sensor_globals
{
	s_motion_sensor_player players[4];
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
	byte is_at_rest;
	byte unknownc2[0x10a - 0xc2];
	word flags10a_0 : 1;
	word flags10a_1 : 1;
	word is_body_depleted : 1;
	word : 13;
	byte unknown10c[0x12c - 0x10c];
	union
	{
		long actor_index;
		struct
		{
			short unknown12c_low;
			short team12e;
		};
	};
	byte unknown130[4];
	dword flags134_0 : 3;
	dword has_active_camouflage : 1;
	dword flags134_4 : 26;
	dword has_reported_motion : 1;
	short team;
	byte unknown13a[2];
	long player_index;
	byte unknown140[0x14a - 0x140];
	byte weapon_control_flags;
	byte unknown14b[0x248 - 0x14b];
	long driver_index;
	long gunner_index;
	byte unknown250[0x346 - 0x250];
	short zoom_index;
};

struct s_sensor_object_header
{
	byte unknown00[8];
	s_sensor_object *object;
};

/* A seat of a unit. type is the label of the seat. */
struct s_sensor_block_element
{
	dword : 11;
	dword is_boarding_seat : 1;
	dword : 20;
	dword type;
	byte unknown08[0xb0 - 0x8];
};

/* The tag of a unit or creature with the fields used here. block holds the seats of a unit. */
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
	long block_count;
	s_sensor_block_element *block;
};

struct s_sensor_player
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0xc0 - 0x30];
	char team;
	byte unknownc1[0x21c - 0xc1];
};

struct s_sensor_tag_globals
{
	byte unknown00[0x134];
	struct s_sensor_vehicle_globals
	{
		byte unknown00[0x3c];
		real speed;
	} *vehicle;
};

s_motion_sensor_globals *g_motion_sensor_globals;
real g_motion_sensor_pulse_scale;
/* A script variable: the sensor also shows objects that do not move. */
bool g_motion_sensor_shows_all_objects;
real g_motion_sensor_pulse_decay_scale = 1.1f;
/* What the size class of a blip adds to its size. */
real g_motion_sensor_blip_height_offset_table[3] = { 0.0f, -0.75f, 1.0f };

extern color3f const g_motion_sensor_blip_color_table[9];

void *game_state_reserve_block(char const *name, char const *type_name, long size);
void object_root_read_velocities(long object_index, vector3f *linear_velocity, vector3f *angular_velocity);
real magnitude3d(vector3f const *v);
s_object *object_try_get(long object_index, dword type_mask);
point3f *object_get_world_position(long object_index, point3f *result);
bool game_is_team_hostile(short team_a, short team_b);
long camera_get_view_type(long index);
real vector3f_normalize_get_length(vector3f *v);
bool local_player_is_active(long local_player_index);
long player_get_index(long local_player_index);
long unit_action_get_grenade_state(long unit_index);
bool voice_player_is_speaking(long index);
void unit_get_eye_position(long unit_index, point3f *position);
long game_time_seconds_to_ticks(real seconds);
void motion_sensor_begin_blips(void);
void __stdcall motion_sensor_draw_blip_quad(point2f const *point, real scale, real alpha, color3f const *color, bool pulse);
void __stdcall motion_sensor_finish_and_composite(point2f const *center, real scale);

#define SENSOR_OBJECT(index) (((s_sensor_object_header *)g_object_headers->data)[(index) & 0xffff].object)
#define SENSOR_PLAYER(index) (&((s_sensor_player *)g_player_records->data)[(index) & 0xffff])
#define SENSOR_DEFINITION(index) ((s_sensor_definition *)g_tag_instances[(index) & 0xffff].bytes)

#define local_player_get_unit_index(local_player_index) \
	(local_player_is_active(local_player_index) ? SENSOR_PLAYER(player_get_index(local_player_index))->unit_index : NONE)

// Adds the unit of a player to a sensor's list. The other object in its place moves to the end of the list,
// or drops out when the list is full.
// @retail 0x1a1c3e
inline void motion_sensor_add_nearby_object(s_motion_sensor_player *sensor, long object_index)
{
	if (sensor->nearby_count < 16)
	{
		if (sensor->other_count)
		{
			if (sensor->other_count + sensor->nearby_count < 16)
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
	if (nearby_count + other_count < 16)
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

// Tells whether an object moves fast enough for the sensor. Vertical speed counts only a third. The unit of a
// player must reach 1.05 times a speed from the globals, any other object the minimum speed of the HUD's tag.
// @retail 0x1a1d55
bool motion_sensor_object_moving(long object_index)
{
	s_sensor_object *object = SENSOR_OBJECT(object_index);
	real speed = 0.0f;
	bool result = false;

	if (!(object->is_at_rest & 1))
	{
		vector3f velocity;
		object_root_read_velocities(object_index, &velocity, NULL);
		velocity.k *= 0.33f;
		speed = magnitude3d(&velocity);
	}
	if (((1 << object->type) & 3) && object->player_index != NONE)
	{
		if (speed >= ((s_sensor_tag_globals *)g_globals_tag)->vehicle->speed * 1.05f)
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
	real x = point->x < 0.0f ? 0.0f : (point->x > 64.0f ? 64.0f : point->x);
	real y = point->y < 0.0f ? 0.0f : (point->y > 64.0f ? 64.0f : point->y);
	blip->x = (char)x;
	blip->y = (char)y;
}

// Gets the type of an object's blip as a local player sees it (see s_motion_sensor_blip). A vehicle without a
// hostile actor takes the side of its gunner, else of its driver. An empty vehicle counts as allied, unless
// it has several seats and the first has the label 0xa000082. Players who speak have their own types in
// multiplayer.
// @retail 0x1a1e49
char motion_sensor_object_type(long local_player_index, long object_index)
{
	char result = 0;
	long player_index = player_get_index(local_player_index);

	if (player_index != NONE)
	{
		s_sensor_player *player = SENSOR_PLAYER(player_index);
		long team = player->team;

		if (object_index == NONE)
		{
			result = 6;
		}
		else if (object_index == player->unit_index)
		{
			result = 1;
		}
		else
		{
			s_sensor_object *object = SENSOR_OBJECT(object_index);
			long mask = 1 << object->type;

			if (mask & 3)
			{
				if (mask & 2)
				{
					if (object->actor_index == NONE || !game_is_team_hostile(object->team, team))
					{
						if (object->gunner_index != NONE)
						{
							if (game_is_team_hostile(SENSOR_OBJECT(object->gunner_index)->team, team))
								result = 5;
							else
								result = 4;
						}
						else if (object->driver_index != NONE)
						{
							if (game_is_team_hostile(SENSOR_OBJECT(object->driver_index)->team, team))
								result = 5;
							else
								result = 4;
						}
						else
						{
							s_sensor_definition *definition = SENSOR_DEFINITION(object->definition_index);
							result = 4;
							if (definition->block_count > 1)
							{
								if (definition->block[0].type == 0xa000082)
									result = 5;
							}
						}
					}
					else
					{
						result = 5;
					}
				}
				else
				{
					result = game_is_team_hostile(object->team, team) ? 3 : 2;
					if (g_current_game_options->state == 2 && object->player_index != NONE && voice_player_is_speaking(object->player_index & 0xffff))
					{
						if (result == 3)
							result += 5;
						else
							result = 7;
					}
				}
			}
			else if (mask & 0x1000)
			{
				if (game_is_team_hostile(object->team12e, team))
					result = 3;
				else
					result = 2;
			}
		}
	}
	if (!result)
		result = 2;
	return result;
}

/* Limits a size class to 0 to 3, although g_motion_sensor_blip_height_offset_table has only three entries. */
static inline short motion_sensor_clamp_height(short height)
{
	if (height < 0)
		height = 0;
	else if (height > 3)
		height = 3;
	return height;
}

/* Sets the type and the size class of a blip from the object it shows. The class comes from the object's tag,
   and players who speak get the large one in multiplayer. The volatile pointer to the parameter is there to
   match the original's code. */
// @retail 0x1a1faf
void motion_sensor_blip_set_type(long local_player_index, long object_index, s_motion_sensor_blip *blip)
{
	s_motion_sensor_blip *volatile *blip_address = &blip;
	char type = motion_sensor_object_type(local_player_index, object_index);
	s_motion_sensor_blip *current = *blip_address;

	current->type = type;
	if (object_index == NONE)
	{
		current->height = 0;
	}
	else
	{
		s_sensor_object *object = SENSOR_OBJECT(object_index);
		if ((1 << object->type) & 3)
		{
			short height = SENSOR_DEFINITION(object->definition_index)->unit_blip_size;
			height = motion_sensor_clamp_height(height);
			blip->height = (char)height;
			if (g_current_game_options->state == 2 && (type == 7 || type == 8))
				blip->height = 2;
		}
		else if ((1 << object->type) & 0x1000)
		{
			short height = SENSOR_DEFINITION(object->definition_index)->creature_blip_size;
			height = motion_sensor_clamp_height(height);
			blip->height = (char)height;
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
	if (mask & 3)
	{
		if (object->player_index != NONE)
			goto done;
	}
	else
	{
		if (!(mask & 0x1000))
			goto done;
		if (TEST_FIELD_BIT(SENSOR_DEFINITION(object->definition_index)->is_hidden_from_sensor))
			goto done;
	}
	if (!TEST_FIELD_BIT(object->is_body_depleted))
		result = true;
done:
	return result;
}

// Tells whether an object shows on the sensor. A unit that fires (bits 0x21 of weapon_control_flags) or that
// prepares or holds a grenade always shows. Other objects show while they move or have reported motion, but
// not under active camouflage, which hides them only outside multiplayer.
// The pointer to the parameter is there to match the original's code.
// @retail 0x1a20e6
long __stdcall motion_sensor_object_visible(long object_index)
{
	long const *shown_object = &object_index;
	s_sensor_object *object = SENSOR_OBJECT(*shown_object);
	bool always = false;
	bool unhidden = true;
	bool flag30 = false;

	if ((1 << object->type) & 3)
	{
		long zoom = unit_action_get_grenade_state(*shown_object);
		if ((object->weapon_control_flags & 0x21) || (zoom != 0 && zoom != 3))
			always = true;
		flag30 = TEST_FIELD_BIT(object->has_reported_motion);
		unhidden = g_current_game_options->state == 2 || !TEST_FIELD_BIT(object->has_active_camouflage);
		if (always)
			goto shown_object;
	}
	bool moving = motion_sensor_object_moving(*(volatile long *)shown_object);
	if (unhidden && (moving || flag30))
		goto shown_object;
	if (!g_motion_sensor_shows_all_objects)
		return false;
shown_object:
	return true;
}

// Draws one blip. scale is its brightness and intensity its size, which height changes by a fixed amount. A
// blip of type 6 grows by up to a fifteenth and shrinks again every two seconds.
// @retail 0x1a2197
void motion_sensor_draw_blip(char type, point2f const *point, real scale, real intensity, char height)
{
	color3f const *color = &g_motion_sensor_blip_color_table[type];
	real alpha = 1.0f;
	real offset = g_motion_sensor_blip_height_offset_table[height];

	if (type == 6)
		alpha = ((real)sin(g_game_time_globals->game_time * g_game_time_globals->rate * 3.14159265f) + 1.0f) * 0.033333335f + 1.0f;
	motion_sensor_draw_blip_quad(point, scale, alpha * intensity + offset, color, type == 6);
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
	for (long i = 0; i < 10; i++)
		sensor->samples[i].count = 0;
}

// Sets the scale of the pulse for the current time. The pulse repeats every 2.1 seconds, and its scale falls
// from about 14.5 to 0.4 in that time.
// @retail 0x1a224e
void motion_sensor_update_pulse(void)
{
	real time = (real)fmod((double)g_game_time_globals->game_time * g_game_time_globals->rate, (double)2.1f);

	if (time < 2.0375f)
		g_motion_sensor_pulse_scale = 1.0f / ((time + 0.0625f) * g_motion_sensor_pulse_decay_scale);
	else
		g_motion_sensor_pulse_scale = 0.4f;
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
	point3f positions[4];
	real range = g_hud_tag_settings->motion_sensor_range * 1.5f;
	real range_squared = range * range;
	bool valid[4];
	long i;

	for (i = 0; i < 4; i++)
	{
		valid[i] = false;
		if (local_player_is_active(i))
		{
			s_motion_sensor_player *sensor = &g_motion_sensor_globals->players[i];
			long unit_index = local_player_get_unit_index(i);
			if (unit_index != NONE)
			{
				valid[i] = true;
				motion_sensor_clear_nearby_objects(sensor);
				unit_get_eye_position(unit_index, &positions[i]);
			}
		}
	}

	s_data_datum_iterator iterator;
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_datum_iterator_next(&iterator))
	{
		s_sensor_player *player = (s_sensor_player *)iterator.datum;
		if (player->unit_index != NONE)
		{
			s_sensor_object *unit = SENSOR_OBJECT(player->unit_index);
			bool room = false;
			s_motion_sensor_player *sensor;
			point3f *position;
			for (i = 0, position = positions, sensor = g_motion_sensor_globals->players; i < 4; i++, sensor++, position++)
			{
				if (valid[i] && sensor->nearby_count < 16)
				{
					room = true;
					if (range_squared >= point3f_planar_distance_squared(position, &unit->position))
						motion_sensor_add_nearby_object(sensor, player->unit_index);
				}
			}
			if (!room)
				break;
		}
	}
}

// Empties the lists of the local players who have a unit.
// @retail 0x1a24a5
void motion_sensor_clear_objects(void)
{
	s_motion_sensor_player *sensor = g_motion_sensor_globals->players;

	for (long i = 0; i < 4; i++, sensor++)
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
	point3f positions[4];
	bool valid[4];
	real range = g_hud_tag_settings->motion_sensor_range * 1.5f;
	real range_squared = range * range;
	long i;

	for (i = 0; i < 4; i++)
	{
		valid[i] = false;
		if (local_player_is_active(i))
		{
			long unit_index = local_player_get_unit_index(i);
			if (unit_index != NONE)
			{
				valid[i] = true;
				unit_get_eye_position(unit_index, &positions[i]);
			}
		}
	}

	struct
	{
		s_sensor_object *object;
		s_object_table_cursor iterator;
	} state;
	object_iterator_new(&state.iterator, 0x1003, 1);
	while ((state.object = (s_sensor_object *)object_advance_walk(&state.iterator)) != NULL)
	{
		if (motion_sensor_object_valid(state.iterator.object_index))
		{
			bool room = false;
			for (i = 0; i < 4; i++)
			{
				s_motion_sensor_player *sensor = &g_motion_sensor_globals->players[i];
				if (valid[i] && sensor->other_count + sensor->nearby_count < 16)
				{
					room = true;
					if (range_squared >= point3f_planar_distance_squared(&positions[i], &state.object->position))
						sensor->motion_sensor_add_other_object(state.iterator.object_index);
				}
			}
			if (!room)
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
		real facing = g_player_control_globals->entries[local_player_index].yaw + 1.5707964f;
		real sine = (real)sin(-facing);
		real scale = 1.0f / g_hud_tag_settings->motion_sensor_range;
		real cosine = (real)cos(-facing);
		point3f origin;
		unit_get_eye_position(unit_index, &origin);

		long count = sensor->nearby_count + sensor->other_count;
		for (long i = 0; i < count && sample->count < 16; i++)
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
					point.x = dy * sine - dx * cosine;
					point.y = dy * cosine + dx * sine;
					point.x = (point.x * scale + 1.0f) * 32.0f;
					point.y = (point.y * scale + 1.0f) * 32.0f;
					motion_sensor_blip_set_position(&point, blip);
					motion_sensor_blip_set_type(local_player_index, object_index, blip);
				}
			}
		}
	}
}

// Draws the sensor of a local player around a point, given in pixels from the corner of the view. The older a
// sample is, the darker and larger are its blips. A scripted view and a view of no known kind have no sensor
// (types 2 and 3 of camera_get_view_type).
// @retail 0x1a2823
void motion_sensor_render(long local_player_index, short const *origin)
{
	short mode = (short)camera_get_view_type(local_player_index);
	point2f center;

	center.x = (real)(origin[0] + g_render_view_storage.camera.left);
	center.y = (real)(origin[1] + g_render_view_storage.camera.top);
	if (mode != 3 && mode != 2)
	{
		s_motion_sensor_player *sensor = &g_motion_sensor_globals->players[local_player_index];
		motion_sensor_begin_blips();
		for (long i = 0, age = 10; age > 0; i++, age--)
		{
			s_motion_sensor_sample *sample = &sensor->samples[(g_motion_sensor_globals->sample_index + i) % 10];
			real fraction = (real)age * 0.1f;
			real scale = fraction * fraction;
			fraction = pow(1.0f - fraction, 3.5f) * 7.0f + 1.0f;
			for (long j = 0; j < sample->count; j++)
			{
				s_motion_sensor_blip *blip = &sample->blips[j];
				if (blip->type)
				{
					point2f point;
					point.x = (real)blip->x;
					point.y = (real)blip->y;
					motion_sensor_draw_blip(blip->type, &point, scale, fraction, blip->height);
				}
			}
		}
		motion_sensor_finish_and_composite(&center, g_motion_sensor_pulse_scale);
	}
}

// Tells whether an enemy vehicle with a boarding seat stands or moves slowly within 4 units of the player's
// unit. In spite of the name, the vehicle must be more than 30 degrees away from the unit's forward
// direction.
// @retail 0x1a2965
bool motion_sensor_enemy_vehicle_ahead(long local_player_index)
{
	long player_index = player_get_index(local_player_index);
	bool result = false;

	if (player_index != NONE)
	{
		s_sensor_player *player = SENSOR_PLAYER(player_index);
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
					s_sensor_object *object = (s_sensor_object *)object_try_get(object_index, 3);
					if (object && ((1 << object->type) & 2) && motion_sensor_object_type(local_player_index, object_index) == 5)
					{
						point3f position;
						object_get_world_position(object_index, &position);
						real dx = position.x - unit_position.x;
						real dy = position.y - unit_position.y;
						real dz = position.z - unit_position.z;
						if (16.0f > dz * dz + dy * dy + dx * dx)
						{
							vector3f velocity;
							object_root_read_velocities(object_index, &velocity, NULL);
							if (1.5f > magnitude3d(&velocity))
							{
								vector3f direction;
								direction.i = object->position.x - unit->position.x;
								direction.j = object->position.y - unit->position.y;
								direction.k = object->position.z - unit->position.z;
								vector3f_normalize_get_length(&direction);
								if (direction.k * unit->forward.k + direction.j * unit->forward.j + direction.i * unit->forward.i < (real)cos(0.5235987715423107))
								{
									s_sensor_definition *definition = SENSOR_DEFINITION(object->definition_index);
									for (long j = 0; j < definition->block_count; j++)
									{
										if (TEST_FIELD_BIT(definition->block[j].is_boarding_seat))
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

// Tells whether an enemy or an enemy vehicle among the other objects is within the sensor's range. The units
// of players are not tested. The volatile read is there to match the original's code.
// @retail 0x1a2b6b
bool motion_sensor_enemy_nearby(long local_player_index)
{
	long player_index = player_get_index(local_player_index);
	bool result = false;

	if (player_index != NONE)
	{
		s_sensor_player *player = SENSOR_PLAYER(player_index);
		if (((s_sensor_player volatile *)player)->unit_index != NONE)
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
					s_sensor_object *object = (s_sensor_object *)object_try_get(object_index, 3);
					if (object)
					{
						long type = motion_sensor_object_type(local_player_index, object_index);
						if (type == 5 || type == 3)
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
		g_motion_sensor_globals->update_ticks = game_time_seconds_to_ticks(0.5f);
	}
	else
	{
		motion_sensor_update_nearby_objects();
		g_motion_sensor_globals->update_ticks--;
	}
	if (g_motion_sensor_globals->sample_index == 0)
		g_motion_sensor_globals->sample_index = 9;
	else
		g_motion_sensor_globals->sample_index--;
	for (long i = 0; i < 4; i++)
	{
		if (local_player_is_active(i))
			motion_sensor_build_sample(i);
	}
}