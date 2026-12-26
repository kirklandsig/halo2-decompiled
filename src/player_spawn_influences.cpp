// @flags /O2 /Ob1 /arch:SSE /Gr
/* Scores the spawn points of multiplayer games. Players, vehicles, projectiles, zones of the level and the
   game type each add influences: places that give their weight to the spawn points near them.
   player_choose_spawn_location picks the best point with room for the player and a score above -1000. */

#include "saved_game_variant_types.h"
#include "object_kinds.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include <math.h>
#include "globals.h"
#include "game_engine_shared_rules.h"
#include "object_iterator.h"
#include "unit_record.h"
#include "physics_part_tables.h"
#include "projectile_datum.h"
#include "object_surface_lighting.h"
#include "player_spawn_influences.h"
#include "player_queries.h"
#include "game_havok_world.h"

enum e_spawn_influence_type
{
	_spawn_enemy = 0,
	_spawn_teammate = 1,
	_spawn_vehicle_with_enemy = 2,
	_spawn_vehicle_without_enemy = 3,
	_spawn_vehicle_without_bipeds = 4,
	_spawn_death_marker = 10,
	k_spawn_influence_type_count = 12
};

// Capture the flag and assault share a zone bit.
enum e_spawn_zone_mode_bit
{
	_zone_slayer_bit = 0,
	_zone_oddball_bit = 1,
	_zone_hill_bit = 2,
	_zone_flag_or_assault_bit = 3,
	_zone_juggernaut_bit = 6,
	_zone_territories_bit = 7
};

enum
{
	k_spawn_header_words = 2,
	k_spawn_types_per_batch = 6,
	k_team_designator_count = sizeof(((s_game_engine_globals *)0)->team_designators) / sizeof(short),
	k_match_player_count = sizeof(((s_game_engine_globals *)0)->players) / sizeof(s_game_engine_player_state),
	_model_variant_child_bit = 26,
	k_spawn_contact_filter = 9,
	k_capsule_shape_offset = offsetof(s_physics_capsule_element, capsule),
	k_transformed_sphere_offset = offsetof(s_physics_transformed_sphere, placement)
};

#define k_vehicle_outer_radius_scale 1.2f
#define k_spawn_shape_lift 0.0701f
#define k_random_fraction_scale (1.f / 65535.f)

struct s_spawn_influence_type
{
	union
	{
		vector3f vector;
		struct { real inner_radius, outer_radius, weight; };
	};
};
CHECK_SIZE(s_spawn_influence_type, 0xc);

// All influence types share the two heights.
struct s_spawn_influence_globals
{
	real upper_height;
	real lower_height;
	s_spawn_influence_type types[k_spawn_influence_type_count];
	byte const *table;
};
CHECK_SIZE(s_spawn_influence_globals, 0x9c);

// game_engine_state_allocate clears the settings after two unused words.
extern dword g_spawn_influence_definitions[k_spawn_header_words + sizeof(s_spawn_influence_globals) / sizeof(dword)];

#define SPAWN_GLOBALS ((s_spawn_influence_globals *)(g_spawn_influence_definitions + k_spawn_header_words))

/* A string id for each influence type, with the length of the string in its last byte */
byte g_spawn_influence_types_table[k_spawn_influence_type_count * sizeof(dword)] =
{
	140, 7, 0, 5, 141, 7, 0, 6, 142, 7, 0, 13, 143, 7, 0, 16,
	144, 7, 0, 13, 145, 7, 0, 17, 146, 7, 0, 17, 147, 7, 0, 14,
	148, 7, 0, 14, 149, 7, 0, 14, 150, 7, 0, 9, 151, 7, 0, 20
};

// A zone can restrict an initial spawn or a respawn to particular teams and game types.
struct s_spawn_zone
{
	dword unknown00;
	dword teams;
	dword modes;
	dword unknown0c;
	point3f position;
	real lower_height;
	real upper_height;
	real inner_radius;
	real outer_radius;
	real weight;
};

struct s_spawn_zone_list
{
	long count;
	s_spawn_zone *zones;
};
CHECK_SIZE(s_spawn_zone, 0x30);
CHECK_OFFSET(s_spawn_zone, lower_height, 0x1c);
CHECK_SIZE(s_spawn_zone_list, 0x8);

// vehicle_time and projectile_time are seconds of travel to predict from the current velocity.
struct s_spawn_motion_settings
{
	real random_weight;
	real teleporter_recharge_seconds;
	real projectile_weight;
	real projectile_inner;
	real projectile_outer;
	real projectile_time;
	real minimum_speed;
	real vehicle_weight;
	real maximum_radius;
	real vehicle_time;
};
CHECK_SIZE(s_spawn_motion_settings, 0x28);

// Each entry in the multiplayer globals tag contributes three numbers to the runtime table.
struct s_spawn_type_defaults
{
	s_spawn_influence_type values;
	byte unknown0c[0x10];
};
CHECK_SIZE(s_spawn_type_defaults, 0x1c);

struct s_spawn_defaults
{
	byte unknown00[0x150];
	real upper_height;
	real lower_height;
	byte unknown158[0x180 - 0x158];
	s_spawn_type_defaults types[k_spawn_influence_type_count];
	byte unknown2d0[0x534 - 0x2d0];
	s_spawn_motion_settings *constants;
};
CHECK_OFFSET(s_spawn_defaults, upper_height, 0x150);
CHECK_OFFSET(s_spawn_defaults, lower_height, 0x154);
CHECK_OFFSET(s_spawn_defaults, types, 0x180);
CHECK_OFFSET(s_spawn_defaults, constants, 0x534);
CHECK_SIZE(s_spawn_defaults, 0x538);

struct s_spawn_globals_tag_view
{
	byte unknown00[0xc];
	s_spawn_defaults *runtime;
};
CHECK_SIZE(s_spawn_globals_tag_view, 0x10);

/* The scenario can override the radii and weight of an individual influence. */
struct s_spawn_influence_override
{
	short type;
	short unknown02;
	s_spawn_influence_type values;
};
CHECK_SIZE(s_spawn_influence_override, 0x10);

// A zero height inherits the default from the globals tag.
struct s_spawn_influence_settings
{
	real lower_height;
	real upper_height;
	byte unknown08[0x48 - 8];
	long count;
	s_spawn_influence_override *types;
	s_spawn_zone_list respawn_zones;
	s_spawn_zone_list initial_zones;
};
CHECK_OFFSET(s_spawn_influence_settings, respawn_zones, 0x50);
CHECK_OFFSET(s_spawn_influence_settings, initial_zones, 0x58);
CHECK_SIZE(s_spawn_influence_settings, 0x60);

struct s_scenario_spawn_settings_view
{
	byte unknown00[0x318];
	long count;
	s_spawn_influence_settings *settings;
};
CHECK_SIZE(s_scenario_spawn_settings_view, 0x320);

// The destination cursor runs two words ahead of the first radius it writes.
enum
{
	k_batch_bias = k_spawn_header_words * sizeof(dword),
	k_batch_start = k_spawn_header_words * sizeof(dword) + offsetof(s_spawn_influence_globals, types) + k_batch_bias,
	k_batch_bytes = k_spawn_types_per_batch * sizeof(s_spawn_influence_type),
	k_batch_end = k_batch_start + k_spawn_influence_type_count * sizeof(s_spawn_influence_type),
	k_source_batch_bytes = k_spawn_types_per_batch * sizeof(s_spawn_type_defaults)
};

#define SPAWN_DEFAULTS(outer, index) \
	(((s_spawn_type_defaults const *)((byte *)(outer) - offsetof(s_spawn_influence_type, outer_radius)))[index].values)

// Fill the shared table from the globals tag before applying the scenario's overrides.
// @retail 0x23aea0
void spawn_influences_initialize()
{
	s_spawn_globals_tag_view *tag =
		(s_spawn_globals_tag_view *)g_tag_instances[g_globals_tag->index & 0xffff].bytes;
	s_spawn_defaults *definition = tag->runtime;
	s_scenario_spawn_settings_view *scenario = (s_scenario_spawn_settings_view *)g_scenario;
	s_spawn_influence_globals *globals = SPAWN_GLOBALS;
	globals->table = g_spawn_influence_types_table;
	// Byte addressing keeps the two height loads separate and in this order.
	globals->lower_height = *(real *)((byte *)definition + offsetof(s_spawn_defaults, lower_height));
	globals->upper_height = *(real *)((byte *)definition + offsetof(s_spawn_defaults, upper_height));
	// The compiler walks six entries at once, dropping the extra 0x10 bytes of each tag entry,
	// with the source based at the outer radius.
	byte *source = (byte *)&definition->types[0].values.outer_radius;
	for (long offset = k_batch_start; offset < k_batch_end; offset += k_batch_bytes)
	{
		s_spawn_influence_type *records = (s_spawn_influence_type *)
			((byte *)g_spawn_influence_definitions + offset - k_batch_bias);
		for (long j = 0; j < k_spawn_types_per_batch; j++)
		{
			records[j].inner_radius = SPAWN_DEFAULTS(source, j).inner_radius;
			records[j].outer_radius = SPAWN_DEFAULTS(source, j).outer_radius;
			records[j].weight = SPAWN_DEFAULTS(source, j).weight;
		}
		source += k_source_batch_bytes;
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

__forceinline void spawn_influence_add(s_spawn_influence_list *list, point3f const *point,
	real inner_radius, real outer_radius, real upper_height, real lower_height, real weight)
{
	if (list->count < k_maximum_spawn_influences)
	{
		s_spawn_influence *influence = &list->influences[list->count++];

		influence->point = *point;
		influence->inner_radius = inner_radius;
		influence->outer_radius = outer_radius;
		influence->upper_height = upper_height;
		influence->lower_height = lower_height;
		influence->weight = weight;
	}
}

// @retail 0x23ba10
void spawn_influence_add_by_type(long type, point3f const *point, s_spawn_influence_list *list)
{
	s_spawn_influence_globals *globals = SPAWN_GLOBALS;
	s_spawn_influence_type *definition = &globals->types[type];

	spawn_influence_add(list, point, definition->inner_radius, definition->outer_radius, globals->upper_height,
		globals->lower_height, definition->weight);
}

// The compiler keeps the cursor at the outer radius as it advances through the list.
#define SPAWN_INFLUENCE(outer) ((s_spawn_influence const *)((byte *)(outer) - offsetof(s_spawn_influence, outer_radius)))

// Inside the height limits, apply full weight to the inner disk and fade to zero at the outer edge.
// @retail 0x23b060
real spawn_influences_get_weight(s_spawn_influence_list *list, point3f const *point)
{
	real total = 0.0f;

	if (game_engine_get())
	{
		long remaining = list->count;
		if (remaining > 0)
		{
			real const *radius_cursor = &list->influences[0].outer_radius;
			do
			{
				real weight = 0.0f;
				real dy = point->y - SPAWN_INFLUENCE(radius_cursor)->point.y;
				real dx = point->x - SPAWN_INFLUENCE(radius_cursor)->point.x;
				real full_weight = SPAWN_INFLUENCE(radius_cursor)->weight;
				real outer_radius = SPAWN_INFLUENCE(radius_cursor)->outer_radius;
				real inner_radius = SPAWN_INFLUENCE(radius_cursor)->inner_radius;
				real dz = point->z - SPAWN_INFLUENCE(radius_cursor)->point.z;
				real distance_squared = dx * dx + dy * dy;

				if (outer_radius * outer_radius > distance_squared &&
					SPAWN_INFLUENCE(radius_cursor)->upper_height >= dz &&
					dz >= -SPAWN_INFLUENCE(radius_cursor)->lower_height)
				{
					if (inner_radius * inner_radius > distance_squared || inner_radius >= outer_radius)
					{
						weight = full_weight;
					}
					else
					{
						weight = (real)((1.0f - (sqrt(distance_squared) - inner_radius) /
							(outer_radius - inner_radius)) * full_weight);
					}
				}
				total += weight;
				radius_cursor += sizeof(s_spawn_influence) / sizeof(real);
			}
			while (--remaining);
		}
	}
	return total;
}

// Keep the height lookup on its own view to preserve register allocation in the zone loop.
struct s_spawn_settings_view
{
	byte unknown00[offsetof(s_spawn_zone, lower_height)];
	real lower_height;
	real upper_height;
};
CHECK_SIZE(s_spawn_settings_view, 0x24);

// Take each height as a positive distance from the zone's center. A zero falls back
// to the scenario height, then to the globals tag.
// @retail 0x23b3f0
void spawn_zone_get_height_limits(s_spawn_settings_view *zone, real *upper_height, real *lower_height)
{
	s_scenario_spawn_settings_view *scenario = (s_scenario_spawn_settings_view *)g_scenario;

	if (zone->lower_height == 0.0f)
	{
		long globals_index = g_globals_tag->index;
		s_spawn_globals_tag_view *tag = (s_spawn_globals_tag_view *)g_tag_instances[globals_index & 0xffff].flags;
		long scenario_count = scenario->count;
		s_spawn_defaults *globals = tag->runtime;

		if (scenario_count > 0)
		{
			if (scenario->settings->lower_height == 0.0f)
				*lower_height = (real)fabs(globals->lower_height);
			else
				*lower_height = (real)fabs(scenario->settings->lower_height);
		}
		else
		{
			*lower_height = (real)fabs(globals->lower_height);
		}
	}
	else
	{
		*lower_height = (real)fabs(zone->lower_height);
	}
	if (zone->upper_height == 0.0f)
	{
		long globals_index = g_globals_tag->index;
		s_spawn_globals_tag_view *tag = (s_spawn_globals_tag_view *)g_tag_instances[globals_index & 0xffff].flags;
		long scenario_count = scenario->count;
		s_spawn_defaults *globals = tag->runtime;

		if (scenario_count > 0)
		{
			if (scenario->settings->upper_height == 0.0f)
				*upper_height = (real)fabs(globals->upper_height);
			else
				*upper_height = (real)fabs(scenario->settings->upper_height);
		}
		else
		{
			*upper_height = (real)fabs(globals->upper_height);
		}
	}
	else
	{
		*upper_height = (real)fabs(zone->upper_height);
	}
}

/* In multiplayer, adds a random fraction of the weight in the globals tag to the local influences.
   Deterministic scoring uses the caller's seed. Outside multiplayer the score is zero. */
// @retail 0x23ba90
real spawn_point_score(point3f const *point, long player_index, bool deterministic,
	s_spawn_influence_list *list, dword *seed)
{
	// player_choose_spawn_location already used the player index to seed the deterministic draws.
	// Taking the address keeps the unused player index on the stack.
	long *player_index_reference = &player_index;
	point3f position = *point;
	real weight = spawn_influences_get_weight(list, &position);

	if (game_engine_get())
	{
		s_tag_header_globals *header = g_globals_tag;
		s_spawn_defaults *globals =
			((s_spawn_globals_tag_view *)g_tag_instances[header->index & 0xffff].flags)->runtime;

		real *random_weight_pointer = &globals->constants->random_weight;
		// The random weight pointer stays on the stack and the seed choice is read before the weight
		// to match the original's code.
		real *const *random_weight_reference = &random_weight_pointer;
		bool use_seed = *(volatile bool *)&deterministic;
		double random_weight = **random_weight_reference;
		real random;
		if (use_seed)
			random = (real)_random(seed, NULL, 0);
		else
			random = (real)(dword)_random(&g_random_seeds->seed, NULL, 0);
		weight += random_weight * ((real)random * k_random_fraction_scale);
	}
	return weight;
}

// The shared engine interface omits the arguments of these two spawn callbacks.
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

// Adds zones that pass the team and game type filters and the game engine's own test.
// A level can give the opening spawn a different set of zones from later spawns.
// @retail 0x23b170
void spawn_influences_collect_zones(long player_index, s_spawn_influence_list *list)
{
	s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index & 0xffff];
	s_scenario_spawn_settings_view *scenario = (s_scenario_spawn_settings_view *)g_scenario;
	if (scenario->count > 0)
	{
		s_spawn_influence_settings *settings = scenario->settings;
		s_spawn_zone_list *block;
		// Byte offsets let the compiler use the initial spawn bit as the list displacement.
		if (player->flags & k_player_initial_spawn_flag)
			block = (s_spawn_zone_list *)((byte *)settings + offsetof(s_spawn_influence_settings, initial_zones));
		else
			block = (s_spawn_zone_list *)((byte *)settings + offsetof(s_spawn_influence_settings, respawn_zones));
		for (long i = 0; i < block->count; i++)
		{
			s_spawn_zone *zone = &block->zones[i];
			// Translate the map designators to the teams playing this round.
			bool teams = game_engine_get() != NULL;
			if (teams)
				teams = TEST_FIELD_BIT(g_current_game->variant_flags.bit0);
			if (teams && player->team != NONE)
			{
				bool accepted = false;
				for (long j = 0; j < k_team_designator_count; j++)
				{
					if ((game_engine_multiplayer_state()->assigned_teams & (1 << j)) && (zone->teams & (1 << j)))
					{
						short assigned_team = game_engine_multiplayer_state()->team_designators[j];
						if (assigned_team == player->team)
							accepted = true;
					}
				}
				if (!accepted)
					continue;
			}

			// An empty mask admits every game type.
			if (zone->modes)
			{
				bool accepted;
				switch (game_engine_multiplayer_state()->engine_index)
				{
				case _match_engine_slayer:
					accepted = (bool)(zone->modes & (1 << _zone_slayer_bit));
					break;
				case _match_engine_capture_the_flag:
				case _match_engine_assault:
					accepted = (bool)((zone->modes >> _zone_flag_or_assault_bit) & 1);
					break;
				case _match_engine_oddball:
					accepted = (bool)((zone->modes >> _zone_oddball_bit) & 1);
					break;
				case _match_engine_king_of_the_hill:
					accepted = (bool)((zone->modes >> _zone_hill_bit) & 1);
					break;
				case _match_engine_juggernaut:
					accepted = (bool)((zone->modes >> _zone_juggernaut_bit) & 1);
					break;
				case _match_engine_territories:
					accepted = (bool)((zone->modes >> _zone_territories_bit) & 1);
					break;
				default:
					__assume(0);
				}
				if (!accepted)
					continue;
			}

			// Capture the flag and assault can also require the flag or bomb to be home or away.
			if (((c_game_engine_spawn_rules *)game_engine_get())->accepts(player_index, zone))
			{
				real upper_height, lower_height;
				spawn_zone_get_height_limits((s_spawn_settings_view *)zone, &upper_height, &lower_height);
				spawn_influence_add(list, &zone->position, zone->inner_radius,
					zone->outer_radius, upper_height, lower_height, zone->weight);
			}
		}
	}
}

// This view reads the death marker as a bool and its duration as a signed short.
struct s_spawn_player_state_view
{
	bool has_death_marker;
	byte unknown01[3];
	point3f death_position;
	short death_marker_duration_ticks;
	byte unknown12[0x18 - 0x12];
};
CHECK_SIZE(s_spawn_player_state_view, sizeof(s_game_engine_player_state));
CHECK_OFFSET(s_spawn_player_state_view, death_marker_duration_ticks, 0x10);

struct s_spawn_engine_globals_view
{
	byte unknown00[offsetof(s_game_engine_globals, players)];
	s_spawn_player_state_view players[k_match_player_count];
};
CHECK_SIZE(s_spawn_engine_globals_view, 0x6d8);

// Outside multiplayer no team is hostile.
static inline bool spawn_is_opposing_team(short team, short other_team)
{
	bool result = false;
	c_game_engine_interface *engine = game_engine_get();

	if (engine)
	{
		result = engine->teams_are_hostile(team, other_team);
	}
	return result;
}

// Other living players contribute their current position. Use death markers for the
// spawning player and players without units, excluding opponents in team games.
// @retail 0x23b8e0
void spawn_influences_collect_players(long player_index, s_spawn_influence_list *list)
{
	s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index & 0xffff];
	s_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		s_player_datum *other = iterator.player;
		long other_index = iterator.datum_index;
		long unit_index = other->unit_index;

		if (unit_index != NONE && other_index != player_index)
		{
			s_object_common_datum *unit = OBJECT_DATUM_AT(unit_index);

			if (!TEST_FIELD_BIT(unit->body_depleted))
			{
				if (other->team == player->team)
				{
					spawn_influence_add_by_type(_spawn_teammate, &unit->bounds_center, list);
				}
				else
				{
					spawn_influence_add_by_type(_spawn_enemy, &unit->bounds_center, list);
				}
			}
		}
		else
		{
			if (!game_engine_get() || !game_engine_is_team_variant() || !spawn_is_opposing_team(player->team, other->team))
			{
				s_spawn_player_state_view *state =
					&((s_spawn_engine_globals_view *)g_multiplayer_match_state)->players[other_index & 0xffff];

				if (state->has_death_marker && state->death_marker_duration_ticks)
				{
					spawn_influence_add_by_type(_spawn_death_marker, &state->death_position, list);
				}
			}
		}
	}
}

static inline void spawn_influence_predict_position(
	point3f const *point, vector3f const *velocity, real prediction_time, point3f *result)
{
	result->x = velocity->i * prediction_time + point->x;
	result->y = velocity->j * prediction_time + point->y;
	result->z = velocity->k * prediction_time + point->z;
}

// Score a vehicle where it is and, at speed, where it is headed.
// A projectile contributes only at its predicted position.
// @retail 0x23b500
void spawn_influences_collect_moving_objects(long player_index, s_spawn_influence_list *list)
{
	s_spawn_defaults *globals_tag =
		((s_spawn_globals_tag_view *)g_tag_instances[g_globals_tag->index & 0xffff].bytes)->runtime;
	s_spawn_motion_settings *settings = globals_tag->constants;
	s_player_datum *player = &((s_player_datum *)g_player_records->data)[player_index & 0xffff];
	struct
	{
		s_object_common_datum *object;
		s_object_table_cursor iterator;
	} objects;
	objects.iterator.signature = k_object_iterator_signature;
	objects.iterator.type_mask = (k_object_vehicle_flag | k_object_projectile_flag);
	objects.iterator.flags = 0;
	objects.iterator.index = 0;
	objects.iterator.object_index = NONE;
	while ((objects.object = (s_object_common_datum *)object_advance_walk(&objects.iterator)) != 0)
	{
		s_object_common_datum *object = objects.object;
		long type_mask = 1 << object->object_type;
		if (type_mask & k_object_vehicle_flag)
		{
			// Skip destroyed vehicles and those a model variant adds to another object.
			if (TEST_FIELD_BIT(object->body_depleted) || (bool)((object->object_flags >> _model_variant_child_bit) & 1))
				continue;

			// A biped without a controlling player counts as a rider but cannot make the vehicle hostile.
			bool no_biped_rider = true;
			bool no_enemy_rider = true;
			s_object_child_iterator children;
			unit_rider_iterator_begin(&children, objects.iterator.object_index);
			while (unit_rider_iterator_next(&children))
			{
				s_unit_record *child = UNIT_RECORD_AT(children.child_index);
				if ((1 << child->object_type) & k_object_biped_flag)
				{
					no_biped_rider = false;
					if (child->controlling_player != NONE &&
						((s_player_datum *)g_player_records->data)[child->controlling_player & 0xffff].team !=
						player->team)
						no_enemy_rider = false;
				}
			}
			if (no_biped_rider)
				spawn_influence_add_by_type(_spawn_vehicle_without_bipeds, &object->bounds_center, list);
			else if (no_enemy_rider)
				spawn_influence_add_by_type(_spawn_vehicle_without_enemy, &object->bounds_center, list);
			else
				spawn_influence_add_by_type(_spawn_vehicle_with_enemy, &object->bounds_center, list);

			// Speed sets the inner radius of the second influence, up to the tag limit.
			real speed_squared = length_sq3f(&object->linear_velocity);
			if (speed_squared > settings->minimum_speed * settings->minimum_speed)
			{
				real radius = (real)sqrt(speed_squared);
				radius = radius < 0.f ? 0.f : radius > settings->maximum_radius ? settings->maximum_radius : radius;
				point3f predicted;
				spawn_influence_predict_position(&object->bounds_center, &object->linear_velocity,
					settings->vehicle_time, &predicted);
				spawn_influence_add(list, &predicted, radius, radius * k_vehicle_outer_radius_scale,
					SPAWN_GLOBALS->upper_height, SPAWN_GLOBALS->lower_height, settings->vehicle_weight);
			}
		}
		else if (type_mask & k_object_projectile_flag)
		{
			// The projectile's arming delay and hazard radius decide whether it counts.
			// The multiplayer settings supply both radii of its influence.
			s_projectile_definition *definition =
				(s_projectile_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
			if (definition->arming_seconds > 0.f && definition->hazard_radius > 0.f)
			{
				point3f predicted;
				spawn_influence_predict_position(&object->bounds_center, &object->linear_velocity,
					settings->projectile_time, &predicted);
				spawn_influence_add(list, &predicted, settings->projectile_inner, settings->projectile_outer,
					SPAWN_GLOBALS->upper_height, SPAWN_GLOBALS->lower_height, settings->projectile_weight);
			}
		}
	}
}

// Gather influences in order for the spawning player. Once the 128 places fill up,
// later influences are discarded. Outside multiplayer the list stays empty.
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

// Test the first pill shape, or the first transformed sphere if there are no pills,
// 0.0701 units above the spawn point on the living biped's collision layer.
// Without a biped tag there is always room.
// @retail 0x23bb70
bool spawn_point_has_room(long tag_index, point3f const *position)
{
	bool result = true;
	if (tag_index != NONE)
	{
		s_biped_definition *definition = (s_biped_definition *)g_tag_instances[tag_index & 0xffff].bytes;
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
		matrix.position.z += k_spawn_shape_lift;
		void *shape;
		// Byte offsets let the compiler select the block and shape together.
		if (definition->biped.physics.pill_shapes.count)
			shape = (byte *)definition->biped.physics.pill_shapes.address + k_capsule_shape_offset;
		else
			shape = (byte *)definition->biped.physics.sphere_shapes.address + k_transformed_sphere_offset;
		if (havok_shape_has_contact(&matrix, shape, NONE, k_spawn_contact_filter))
			result = false;
	}
	return result;
}
