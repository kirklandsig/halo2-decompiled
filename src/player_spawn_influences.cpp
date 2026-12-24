// @flags /O2 /Ob1 /arch:SSE /Gr
/* PLAYER_SPAWN_INFLUENCES.CPP: the influences that weigh the game engine's spawn
   points (0x23b500..0x23bc40) */

#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>
#include "globals.h"
#include "game_engine_shared_rules.h"
#include "object_iterator.h"
#include "object_surface_lighting.h"

/* the influences' weights (g_spawn_influence_definitions + 2, cleared by game_engine_shared_rules.cpp): two
   shared values, three per influence type, then the influence table */
struct s_spawn_influence_type
{
	union
	{
		vector3f vector;
		struct { real inner_radius, outer_radius, weight; };
	};
};

struct s_spawn_influence_globals
{
	real upper_height;
	real lower_height;
	s_spawn_influence_type types[12];
	byte const *table;
};

/* retail's code holds no absolute address of the two words at g_spawn_influence_definitions and does not clear
   them; the weights follow them. Retail addresses the type records 8 bytes below this symbol, which the
   compiler keeps as an integer offset only within 8 bytes of it */
extern dword g_spawn_influence_definitions[0x29];

byte g_spawn_influence_types_table[48] =
{
	140, 7, 0, 5, 141, 7, 0, 6, 142, 7, 0, 13, 143, 7, 0, 16,
	144, 7, 0, 13, 145, 7, 0, 17, 146, 7, 0, 17, 147, 7, 0, 14,
	148, 7, 0, 14, 149, 7, 0, 14, 150, 7, 0, 9, 151, 7, 0, 20
};

struct s_spawn_influence_override
{
	short type;
	short unknown02;
	s_spawn_influence_type values;
};

struct s_spawn_influence_settings
{
	real lower_height;
	real upper_height;
	byte unknown08[0x48 - 8];
	long count;
	s_spawn_influence_override *types;
};

struct s_scenario_spawn_settings_view
{
	byte unknown00[0x318];
	long count;
	s_spawn_influence_settings *settings;
};

/* sets the influence weights from the game's defaults and the scenario's overrides; the two-by-six copy runs on a
   byte offset as retail does (0x18..0xa8 from the record 8 bytes below the symbol, which VC unrolls by six) */
// @retail 0x23aea0
void spawn_influences_initialize()
{
	byte *tag = g_tag_instances[g_globals_tag->index & 0xffff].bytes;
	byte *definition = *(byte **)(tag + 0xc);
	s_scenario_spawn_settings_view *scenario = (s_scenario_spawn_settings_view *)g_scenario;
	s_spawn_influence_globals *globals = (s_spawn_influence_globals *)(g_spawn_influence_definitions + 2);
	globals->table = g_spawn_influence_types_table;
	globals->lower_height = *(real *)(definition + 0x154);
	globals->upper_height = *(real *)(definition + 0x150);
	byte *source = definition + 0x184;
	for (long offset = 0x18; offset < 0xa8; offset += 0x48)
	{
		s_spawn_influence_type *records = (s_spawn_influence_type *)((byte *)g_spawn_influence_definitions + offset - 8);
		for (long j = 0; j < 6; j++)
		{
			records[j].inner_radius = *(real const *)(source + j * 0x1c - 4);
			records[j].outer_radius = *(real const *)(source + j * 0x1c);
			records[j].weight = *(real const *)(source + j * 0x1c + 4);
		}
		source += 0xa8;
	}
	if (scenario->count > 0)
	{
		s_spawn_influence_settings *settings = scenario->settings;
		if (settings->lower_height != 0.f)
			globals->lower_height = settings->lower_height;
		if (settings->upper_height != 0.f)
			globals->upper_height = settings->upper_height;
		for (long j = 0; j < settings->count; j++)
		{
			s_spawn_influence_override *entry = &settings->types[j];
			globals->types[entry->type].inner_radius = entry->values.inner_radius;
			globals->types[entry->type].outer_radius = entry->values.outer_radius;
			globals->types[entry->type].weight = entry->values.weight;
		}
	}
}

/* an influence on the spawn points (0x20 bytes) */
struct s_spawn_influence
{
	point3f point;
	real inner_radius;
	real outer_radius;
	real upper_height;
	real lower_height;
	real weight;
};

/* the influences gathered for one spawn (at most 0x80) */
struct s_spawn_influence_list
{
	long count;
	s_spawn_influence influences[0x80];
};

__forceinline void spawn_influence_add(s_spawn_influence_list *list, point3f const *point,
	real value0c, real value10, real value14, real value18, real value1c)
{
	if (list->count < 0x80)
	{
		s_spawn_influence *influence = &list->influences[list->count++];

		influence->point = *point;
		influence->inner_radius = value0c;
		influence->outer_radius = value10;
		influence->upper_height = value14;
		influence->lower_height = value18;
		influence->weight = value1c;
	}
}

/* adds an influence of this type at the point */
// @retail 0x23ba10
void spawn_influence_add_by_type(long type, point3f const *point, s_spawn_influence_list *list)
{
	s_spawn_influence_globals *globals = (s_spawn_influence_globals *)(g_spawn_influence_definitions + 2);
	s_spawn_influence_type *definition = &globals->types[type];

	spawn_influence_add(list, point, definition->inner_radius, definition->outer_radius, globals->upper_height,
		globals->lower_height, definition->weight);
}

/* the influences' weight at the point: an influence counts fully within
   its inner radius and less towards its outer radius (on the ground plane,
   between its heights above and below) */
// @retail 0x23b060
real spawn_influences_get_weight(s_spawn_influence_list *list, point3f const *point)
{
	real total = 0.0f;

	if (game_engine_get())
	{
		long remaining = list->count;
		if (remaining > 0)
		{
			real const *values = &list->influences[0].outer_radius;
			do
			{
				real weight = 0.0f;
				real dy = point->y - values[-3];
				real dx = point->x - values[-4];
				real full_weight = values[3];
				real outer_radius = values[0];
				real inner_radius = values[-1];
				real dz = point->z - values[-2];
				real distance_squared = dx * dx + dy * dy;

				if (outer_radius * outer_radius > distance_squared &&
					values[1] >= dz && dz >= -values[2])
				{
					if (inner_radius * inner_radius > distance_squared || inner_radius >= outer_radius)
					{
						weight = full_weight;
					}
					else
					{
						weight = (real)((1.0f - (sqrt(distance_squared) - inner_radius) / (outer_radius - inner_radius)) * full_weight);
					}
				}
				total += weight;
				values += 8;
			} while (--remaining);
		}
	}
	return total;
}

/* the spawn settings of the game variant (the two distances at +0x1c) */
struct s_spawn_settings_view
{
	byte unknown00[0x1c];
	real lower_height;
	real upper_height;
};

/* the scenario's spawn data: its first block gives the distances */
struct s_spawn_scenario_view
{
	byte unknown000[0x318];
	long spawn_data_count;
	real *spawn_data;
};

struct s_spawn_tag_header_view
{
	byte unknown000[0x16c];
	long globals_index;
};

/* the globals' default distances */
struct s_spawn_globals_tag_view
{
	byte unknown00[0xc];
	byte *data;
};

/* the two distances spawning uses: the variant's, else the scenario's, else
   the globals' */
// @retail 0x23b3f0
void spawn_zone_get_height_limits(s_spawn_settings_view *settings, real *distance20, real *distance1c)
{
	s_spawn_scenario_view *scenario = (s_spawn_scenario_view *)g_scenario;

	if (settings->lower_height == 0.0f)
	{
		long globals_index = ((s_spawn_tag_header_view *)g_globals_tag)->globals_index;
		s_spawn_globals_tag_view *tag = (s_spawn_globals_tag_view *)g_tag_instances[globals_index & 0xffff].flags;
		long scenario_count = scenario->spawn_data_count;
		byte *globals = tag->data;

		if (scenario_count > 0)
		{
			if (scenario->spawn_data[0] == 0.0f)
				*distance1c = (real)fabs(*(real *)(globals + 0x154));
			else
				*distance1c = (real)fabs(scenario->spawn_data[0]);
		}
		else
		{
			*distance1c = (real)fabs(*(real *)(globals + 0x154));
		}
	}
	else
	{
		*distance1c = (real)fabs(settings->lower_height);
	}
	if (settings->upper_height == 0.0f)
	{
		long globals_index = ((s_spawn_tag_header_view *)g_globals_tag)->globals_index;
		s_spawn_globals_tag_view *tag = (s_spawn_globals_tag_view *)g_tag_instances[globals_index & 0xffff].flags;
		long scenario_count = scenario->spawn_data_count;
		byte *globals = tag->data;

		if (scenario_count > 0)
		{
			if (scenario->spawn_data[1] == 0.0f)
				*distance20 = (real)fabs(*(real *)(globals + 0x150));
			else
				*distance20 = (real)fabs(scenario->spawn_data[1]);
		}
		else
		{
			*distance20 = (real)fabs(*(real *)(globals + 0x150));
		}
	}
	else
	{
		*distance20 = (real)fabs(settings->upper_height);
	}
}

static __forceinline real spawn_random(bool deterministic, dword *seed)
{
	dword random;

	if (deterministic)
	{
		random = _random(seed, NULL, 0);
	}
	else
	{
		random = _random(&g_random_seeds->seed, NULL, 0);
	}
	return (real)random * (1.f / 65535.f);
}

/* the weight of a spawn point: the influences' at the point, plus a random
   share of the globals' random weight */
// @retail 0x23ba90
real spawn_point_score(point3f const *point, long player_index, bool deterministic, s_spawn_influence_list *list, dword *seed)
{
	/* the player stays on the stack, unused */
	long *player_index_reference = &player_index;
	point3f position = *point;
	real weight = spawn_influences_get_weight(list, &position);

	if (game_engine_get())
	{
		s_spawn_tag_header_view *header = (s_spawn_tag_header_view *)g_globals_tag;
		byte *globals = ((s_spawn_globals_tag_view *)g_tag_instances[header->globals_index & 0xffff].flags)->data;

		real *random_weight_pointer = *(real **)(globals + 0x534);
		real *const *random_weight_reference = &random_weight_pointer;
		bool use_seed = *(volatile bool *)&deterministic;
		double random_weight = **random_weight_reference;
		real random;
		if (use_seed)
			random = (real)_random(seed, NULL, 0);
		else
			random = (real)(dword)_random(&g_random_seeds->seed, NULL, 0);
		weight += random_weight * ((real)random * (1.f / 65535.f));
	}
	return weight;
}

/* a player as spawning sees it */
struct s_spawn_player_view
{
	byte unknown000[0x2c];
	long unit_index;
	byte unknown030[0xc0 - 0x30];
	char team;
	byte unknown0c1[0x21c - 0xc1];
};

struct s_spawn_zone
{
	dword unknown00;
	dword teams;
	dword modes;
	dword unknown0c;
	point3f position;
	real distance1c;
	real distance20;
	real inner_radius;
	real outer_radius;
	real weight;
};

struct s_spawn_zone_list
{
	long count;
	s_spawn_zone *zones;
};

class c_game_engine_spawn_rules
{
public:
#define SPAWN_FILTER_SLOT(n) virtual void slot##n() = 0;
	SPAWN_FILTER_SLOT(0) SPAWN_FILTER_SLOT(1) SPAWN_FILTER_SLOT(2)
	SPAWN_FILTER_SLOT(3) SPAWN_FILTER_SLOT(4) SPAWN_FILTER_SLOT(5)
	SPAWN_FILTER_SLOT(6) SPAWN_FILTER_SLOT(7) SPAWN_FILTER_SLOT(8)
	SPAWN_FILTER_SLOT(9) SPAWN_FILTER_SLOT(10) SPAWN_FILTER_SLOT(11)
	SPAWN_FILTER_SLOT(12) SPAWN_FILTER_SLOT(13) SPAWN_FILTER_SLOT(14)
	SPAWN_FILTER_SLOT(15) SPAWN_FILTER_SLOT(16) SPAWN_FILTER_SLOT(17)
	SPAWN_FILTER_SLOT(18) SPAWN_FILTER_SLOT(19) SPAWN_FILTER_SLOT(20)
	SPAWN_FILTER_SLOT(21) SPAWN_FILTER_SLOT(22) SPAWN_FILTER_SLOT(23)
	SPAWN_FILTER_SLOT(24) SPAWN_FILTER_SLOT(25) SPAWN_FILTER_SLOT(26)
	SPAWN_FILTER_SLOT(27) SPAWN_FILTER_SLOT(28) SPAWN_FILTER_SLOT(29)
	SPAWN_FILTER_SLOT(30) SPAWN_FILTER_SLOT(31)
    virtual void collect(long player_index, s_spawn_influence_list *list) = 0;
#undef SPAWN_FILTER_SLOT
	virtual bool accepts(long player_index, s_spawn_zone const *zone) = 0;
};

// Adds spawn zones that pass the team, game mode and player eligibility checks.
// @retail 0x23b170
void spawn_influences_collect_zones(long player_index, s_spawn_influence_list *list)
{
	s_spawn_player_view *player = &((s_spawn_player_view *)g_player_records->data)[player_index & 0xffff];
	s_scenario_spawn_settings_view *scenario = (s_scenario_spawn_settings_view *)g_scenario;
	if (scenario->count > 0)
	{
		byte *settings = (byte *)scenario->settings;
		s_spawn_zone_list *block;
		if (player->unknown000[2] & 8)
			block = (s_spawn_zone_list *)(settings + 0x58);
		else
			block = (s_spawn_zone_list *)(settings + 0x50);
		for (long i = 0; i < block->count; i++)
		{
			s_spawn_zone *zone = &block->zones[i];
			bool teams = game_engine_get() != NULL;
			if (teams)
				teams = TEST_FIELD_BIT(g_current_game_options->variant_flags.bit0);
			if (teams && player->team != NONE)
			{
				bool accepted = false;
				for (long j = 0; j < 9; j++)
				{
					if ((game_engine_multiplayer_state()->assigned_teams & (1 << j)) && (zone->teams & (1 << j)))
					{
						short designator = game_engine_multiplayer_state()->team_designators[j];
						if (designator == player->team)
							accepted = true;
					}
				}
				if (!accepted)
					continue;
			}
			if (zone->modes)
			{
				bool accepted;
				switch (game_engine_multiplayer_state()->engine_index)
				{
				case 2: accepted = (bool)(zone->modes & 1); break;
				case 1: case 9: accepted = (bool)((zone->modes >> 3) & 1); break;
				case 3: accepted = (bool)((zone->modes >> 1) & 1); break;
				case 4: accepted = (bool)((zone->modes >> 2) & 1); break;
				case 7: accepted = (bool)((zone->modes >> 6) & 1); break;
				case 8: accepted = (bool)((zone->modes >> 7) & 1); break;
				default: __assume(0);
				}
				if (!accepted)
					continue;
			}
			if (((c_game_engine_spawn_rules *)game_engine_get())->accepts(player_index, zone))
			{
				real distance20, distance1c;
				spawn_zone_get_height_limits((s_spawn_settings_view *)zone, &distance20, &distance1c);
				spawn_influence_add(list, &zone->position, zone->inner_radius,
					zone->outer_radius, distance20, distance1c, zone->weight);
			}
		}
	}
}

struct s_spawn_player_iterator
{
	s_spawn_player_view *player;
	s_record_pool *data;
	long index;
	long absolute_index;
};

bool player_iterator_next(long *iterator);

/* a unit as spawning sees it: its position, and whether it is dead */
struct s_spawn_unit_view
{
	byte unknown000[0x30];
	point3f position;
	byte unknown03c[0x10a - 0x3c];
	word flag0 : 1;
	word flag1 : 1;
	word dead : 1;
};

struct s_spawn_object_header_view
{
	byte unknown00[8];
	s_spawn_unit_view *object;
};

/* where each player last died (in the game engine globals at +0x558) */
struct s_spawn_player_state_view
{
	bool valid;
	byte unknown01[3];
	point3f position;
	short respawn_duration_ticks;
	byte unknown12[0x18 - 0x12];
};

struct s_spawn_engine_globals_view
{
	byte unknown000[0x558];
	s_spawn_player_state_view players[16];
};

/* the engine's test of two teams (false without an engine) */
static inline bool spawn_is_opposing_team(short team, short other_team)
{
	bool result = false;
	c_engine_peer *engine = game_engine_get();

	if (engine)
	{
		result = engine->p27(team, other_team);
	}
	return result;
}

/* adds the other players' influences: a living one as a friend or a foe, a
   dead one where it died */
// @retail 0x23b8e0
void spawn_influences_collect_players(long player_index, s_spawn_influence_list *list)
{
	s_spawn_player_view *player = &((s_spawn_player_view *)g_player_records->data)[player_index & 0xffff];
	s_spawn_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		s_spawn_player_view *other = iterator.player;
		long index = iterator.index;
		long unit_index = other->unit_index;

		if (unit_index != NONE && index != player_index)
		{
			s_spawn_unit_view *unit = ((s_spawn_object_header_view *)g_object_headers->data)[unit_index & 0xffff].object;

			if (!TEST_FIELD_BIT(unit->dead))
			{
				if (other->team == player->team)
				{
					spawn_influence_add_by_type(1, &unit->position, list);
				}
				else
				{
					spawn_influence_add_by_type(0, &unit->position, list);
				}
			}
		}
		else
		{
			if (!game_engine_get() || !game_engine_is_team_variant() || !spawn_is_opposing_team(player->team, other->team))
			{
				s_spawn_player_state_view *state = &((s_spawn_engine_globals_view *)g_multiplayer_match_state)->players[index & 0xffff];

				if (state->valid && state->respawn_duration_ticks)
				{
					spawn_influence_add_by_type(10, &state->position, list);
				}
			}
		}
	}
}

struct s_spawn_moving_object_view
{
	long tag_index;
	dword flags;
	byte unknown08[0x30 - 8];
	point3f position;
	byte unknown3c[0x88 - 0x3c];
	vector3f velocity;
	byte unknown94[0xaa - 0x94];
	byte type;
	byte unknownab[0x10a - 0xab];
	word unit_flag0 : 1;
	word unit_flag1 : 1;
	word unit_dead : 1;
	byte unknown10c[0x13c - 0x10c];
	long player_index;
};

struct s_spawn_motion_settings
{
	byte unknown00[8];
	real projectile_weight;
	real projectile_inner;
	real projectile_outer;
	real projectile_time;
	real minimum_speed;
	real vehicle_weight;
	real maximum_radius;
	real vehicle_time;
};

/* the point a scaled vector away from a point */
static inline void spawn_influence_predict_position(point3f const *point, vector3f const *vector, real t, point3f *result)
{
	result->x = vector->i * t + point->x;
	result->y = vector->j * t + point->y;
	result->z = vector->k * t + point->z;
}


// Adds vehicle influences by occupant team and predicts positions of fast vehicles and projectiles.
// @retail 0x23b500
void spawn_influences_collect_moving_objects(long player_index, s_spawn_influence_list *list)
{
	byte *globals_tag = *(byte **)(g_tag_instances[g_globals_tag->index & 0xffff].bytes + 0xc);
	s_spawn_motion_settings *settings = *(s_spawn_motion_settings **)(globals_tag + 0x534);
	s_spawn_player_view *player = &((s_spawn_player_view *)g_player_records->data)[player_index & 0xffff];
	struct
	{
		s_spawn_moving_object_view *object;
		s_object_table_cursor iterator;
	} objects;
	objects.iterator.signature = 0x86868686;
	objects.iterator.type_mask = 0x22;
	objects.iterator.flags = 0;
	objects.iterator.index = 0;
	objects.iterator.object_index = NONE;
	while ((objects.object = (s_spawn_moving_object_view *)object_advance_walk(&objects.iterator)) != 0)
	{
		s_spawn_moving_object_view *object = objects.object;
		long type_mask = 1 << object->type;
		if (type_mask & 2)
		{
			if (TEST_FIELD_BIT(object->unit_dead) || (bool)((object->flags >> 26) & 1))
				continue;
			bool no_unit_child = true;
			bool friendly = true;
			s_object_child_iterator children;
			unit_rider_iterator_begin(&children, objects.iterator.object_index);
			while (unit_rider_iterator_next(&children))
			{
				s_spawn_moving_object_view *child = (s_spawn_moving_object_view *)
					((s_spawn_object_header_view *)g_object_headers->data)[children.child_index & 0xffff].object;
				if ((1 << child->type) & 1)
				{
					no_unit_child = false;
					if (child->player_index != NONE &&
						((s_spawn_player_view *)g_player_records->data)[child->player_index & 0xffff].team != player->team)
						friendly = false;
				}
			}
			if (no_unit_child)
				spawn_influence_add_by_type(4, &object->position, list);
			else if (friendly)
				spawn_influence_add_by_type(3, &object->position, list);
			else
				spawn_influence_add_by_type(2, &object->position, list);
			real speed_squared = length_sq3f(&object->velocity);
			if (speed_squared > settings->minimum_speed * settings->minimum_speed)
			{
				real radius = (real)sqrt(speed_squared);
				radius = radius < 0.f ? 0.f : radius > settings->maximum_radius ? settings->maximum_radius : radius;
				point3f predicted;
				spawn_influence_predict_position(&object->position, &object->velocity, settings->vehicle_time, &predicted);
				spawn_influence_add(list, &predicted, radius, radius * 1.2f,
					((s_spawn_influence_globals *)(g_spawn_influence_definitions + 2))->upper_height,
					((s_spawn_influence_globals *)(g_spawn_influence_definitions + 2))->lower_height, settings->vehicle_weight);
			}
		}
		else if (type_mask & 0x20)
		{
			byte *definition = g_tag_instances[object->tag_index & 0xffff].bytes;
			if (*(real *)(definition + 0xcc) > 0.f && *(real *)(definition + 0xd0) > 0.f)
			{
				point3f predicted;
				spawn_influence_predict_position(&object->position, &object->velocity, settings->projectile_time, &predicted);
				spawn_influence_add(list, &predicted, settings->projectile_inner, settings->projectile_outer,
					((s_spawn_influence_globals *)(g_spawn_influence_definitions + 2))->upper_height,
					((s_spawn_influence_globals *)(g_spawn_influence_definitions + 2))->lower_height, settings->projectile_weight);
			}
		}
	}
}

// Rebuilds the list of zone, object, player and game mode influences for one spawning player.
// @retail 0x23bc40
void spawn_influences_collect(long player_index, s_spawn_influence_list *list)
{
    list->count = 0;
    if (game_engine_get())
    {
        spawn_influences_collect_zones(player_index, list);
        spawn_influences_collect_moving_objects(player_index, list);
        spawn_influences_collect_players(player_index, list);
        ((c_game_engine_spawn_rules *)game_engine_get())->collect(player_index, list);
    }
}

bool havok_shape_has_contact(transform4x3f const *matrix, void *shape, long excluded_component, long filter);

// Checks for space using the unit collision shape just above the point, allowing a missing unit tag.
// @retail 0x23bb70
bool spawn_point_has_room(long tag_index, point3f const *position)
{
    bool result = true;
    if (tag_index != NONE)
    {
        byte *definition = g_tag_instances[tag_index & 0xffff].bytes;
        transform4x3f matrix;
        matrix.scale = 1.f;
        matrix.forward.i = 1.f;
        matrix.forward.j = 0.f;
        matrix.forward.k = 0.f;
        matrix.left.i = 0.f;
        matrix.left.k = 0.f;
        matrix.left.j = 1.f;
        matrix.up.i = 0.f;
        matrix.up.j = 0.f;
        matrix.up.k = 1.f;
        matrix.position = *position;
        matrix.position.z += 0.0701f;
        void *shape;
        if (*(long *)(definition + 0x28c))
            shape = *(byte **)(definition + 0x290) + 0x20;
        else
            shape = *(byte **)(definition + 0x298) + 0x30;
        if (havok_shape_has_contact(&matrix, shape, NONE, 9))
            result = false;
    }
    return result;
}
