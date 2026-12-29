// @flags /O2 /arch:SSE /Gr
/* What all object types share: function values, tint colors, attachment scales, links to network entities,
   the lookup of named scenario objects, notices that an object or player goes away, and the garbage list
   from which cleanup deletes objects.
   A function value is a number with a name that drives an object's effects, colors and sounds. For those common to
   all types start at object_query_function_value, and for the colors at object_choose_tint_colors.
   The callback table of the base type, g_object_type_base, stands between them. */

#include "tag_groups.h"
#include "object_kinds.h"
#include "string_handles.h"
#include "object_tag_definitions.h"
#include "unit_record.h"
#include "base_definitions.h"
#include "model_tag.h"
#include "globals.h"
#include "object_iterator.h"
#include "object_dispatch.h"
#include "game_loop.h"

#include "object_base_type.h"
#include "local_time.h"
#include "holidays.h"
#include "object_dispatch_sse.h"
#include "object_queries.h"
#include "angles.h"
#include "dynamic_lights.h"
#include "game_engine_shared_rules.h"
#include "damage.h"
#include "object_attachment.h"
#include "game_engine_defaults.h"
#include "color_interpolation.h"
#include "object_render_cache.h"
#include "object_function_lookup.h"
#include "map_types.h"
#include "game_time_conversion.h"

#include <math.h>

// The string handles by which tags name the functions common to all object types. The two constant functions
// with numeric suffixes both return one. Their names are distinct in tags.
enum
{
	_object_function_alive = 0x0500055b,
	_object_function_heading = 0x0700055c,
	_object_function_variant = 0x0700055d,
	_object_function_holiday = 0x070006ba,
	_object_function_loud_shot = 0x090006b5,
	_object_function_clock_hour = 0x0a0006b6,
	_object_function_constant_one_6b9 = 0x0a0006b9,
	_object_function_clock_minute = 0x0c0006b7,
	_object_function_clock_second = 0x0c0006b8,
	_object_function_body_vitality = 0x0d000558,
	_object_function_shield_vitality = 0x0f000559,
	_object_function_random = 0x0f0005aa,
	_object_function_shield_empty = 0x0f0005ac,
	_object_function_constant_one_6b4 = 0x100006b4,
	_object_function_recent_body_damage = 0x13000556,
	_object_function_light_switch = 0x130006bb,
	_object_function_recent_shield_damage = 0x15000557,
	_object_function_excess_shield = 0x1800055a,
	_object_function_script_0 = 0x1a00071a,
	_object_function_script_1 = 0x1a00071b,
	_object_function_script_2 = 0x1a00071c,
	_object_function_script_3 = 0x1a00071d
};

enum
{
	/* In export_flags of the object, a copy of emblem_flags in s_player_appearance. */
	k_emblem_appearance_bit_0 = 1,
	k_emblem_appearance_bit_1 = 2,
	k_emblem_appearance_bit_2 = 4,
	k_emblem_export_in_campaign = 8,

	_definition_scale_attachments_bit = 9, /* in s_object_definition::flags */
	k_definition_update_tints = 1, /* in s_object_definition::runtime_flags */
	k_color_interpolation_hsv = 1, /* color_interpolate blends hue, saturation and brightness */
	k_hours_per_day = 24,
	k_clock_face_hours = 12,
	k_last_minute = 59,
	k_last_second = 59
};

#define k_object_on_garbage_list 0x4000UL
#define k_clock_face_divisor 12.0f
#define k_minutes_per_hour 60.0f
#define k_loud_shot_cutoff_seconds 1.0f
#define k_loud_shot_ramp_start_seconds 15.0f
#define k_loud_shot_ramp_end_seconds 20.0f
#define k_loud_shot_ramp_per_second 0.2f
#define k_heading_vertical_limit 0.995f
#define k_turns_per_radian 0.15915494f
#define k_tint_seed_x 315.89313f
#define k_tint_seed_y 587.12946f
#define k_tint_seed_z 744.12415f
#define k_tint_seed_index 431.12894f
#define k_tint_blend_index 0.71211f

// This view of s_object_common_datum names the cleanup flags and emblem fields used below.
// The macro declares it as s_object, the type that object_advance_walk returns a pointer to.
#define s_base_object_view s_object
struct s_base_object_view
{
	byte unknown00[4];
	union
	{
		dword flags;
		struct
		{
			dword : 14;
			dword is_on_garbage_list : 1;
			dword is_exempt_from_cleanup : 1;
			dword : 16;
		};
	};
	byte unknown08[0x14];
	long next_garbage_index;
	long garbage_time;
	byte emblem_foreground;
	byte emblem_background;
	byte export_flags;
	byte unknown27[0xad];
	long replication_entity_index;
};
#undef s_base_object_view

CHECK_OFFSET(s_object, next_garbage_index, 0x1c);
CHECK_OFFSET(s_object, garbage_time, 0x20);
CHECK_OFFSET(s_object, emblem_foreground, 0x24);
CHECK_OFFSET(s_object, replication_entity_index, 0xd4);

// This view of an object table entry points to an s_object and names the active bit.
// Only active objects on the garbage list count toward the cleanup threshold.
struct s_base_object_header
{
	short identifier;
	byte active : 1;
	byte : 7;
	byte type;
	byte unknown04[4];
	s_object *object;
};

CHECK_SIZE(s_base_object_header, 0xc);

long *g_object_indices_by_name;
s_object_globals *g_object_globals;

// Writes a value that describes the player emblem stored in the object and returns true if the object
// exports such values. Campaign maps require k_emblem_export_in_campaign in the object's export_flags.
// Elsewhere every object exports them.
// The foreground index is divided by 64 and the background index by 32. _hud_function_appearance_one gives 1.
// Flag bit 0 gives 0 when set and 1 when clear. Bits 1 and 2 give 1 when set and -1 when clear.
// An unknown name still succeeds with zero when exported. A missing object or a disabled export
// gives zero and returns false.
// @retail 0xbc970
bool object_query_emblem_function_value(long object_index, long name, real *value_out)
{
	real value = 0.0f;
	bool result = false;
	if (object_index != NONE)
	{
		s_object *object = ((s_base_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
		s_loaded_scenario *scenario = g_scenario;
		if ((object->export_flags & k_emblem_export_in_campaign) || !scenario || scenario->type != _map_type_campaign)
		{
			switch (name)
			{
			case _hud_function_appearance_one:
				value = 1.0f;
				break;
			case _hud_function_emblem_foreground:
				value = object->emblem_foreground * (1.0f / k_player_emblem_foreground_count);
				break;
			case _hud_function_emblem_background:
				value = object->emblem_background * (1.0f / k_player_emblem_background_count);
				break;
			case _hud_function_appearance_bit_0_clear:
				if (!(object->export_flags & k_emblem_appearance_bit_0))
					value = 1.0f;
				break;
			case _hud_function_appearance_bit_1_sign:
				value = (object->export_flags & k_emblem_appearance_bit_1) ? 1.0f : -1.0f;
				break;
			case _hud_function_appearance_bit_2_sign:
				value = (object->export_flags & k_emblem_appearance_bit_2) ? 1.0f : -1.0f;
				break;
			}
			result = true;
		}
	}
	*value_out = value;
	return result;
}

// Gives the function value that tells of a recent loud shot. It is 1 while the shot timestamp is zero and on the
// tick of a shot. For the next second the formula gives a negative value that object_query_function_value clamps
// to zero. After one second the first test returns zero, so the branch for more than 20 seconds is unreachable.
// @retail 0xbca70
real loud_shot_get_function_value()
{
	long stamp = g_object_globals->last_loud_shot_time;
	real result = 1.0f;
	if (stamp && g_game_time_globals->game_time > stamp)
	{
		real elapsed = (g_game_time_globals->game_time - stamp) * g_game_time_globals->seconds_per_tick;
		if (elapsed > k_loud_shot_cutoff_seconds)
			result = 0.0f;
		else if (elapsed > k_loud_shot_ramp_end_seconds)
			result = 1.0f;
		else
			result = (elapsed - k_loud_shot_ramp_start_seconds) * k_loud_shot_ramp_per_second;
	}
	return result;
}

// Gives the local hour as a fraction of twelve hours. Hours 12 and 24 give 0, but hour 0 counts as 1.
// @retail 0xbcad0
real clock_hour_get_function_value()
{
	s_local_time time;
	local_time_get(&time);
	long hour = time.hour;
	if (hour < 1)
		hour = 1;
	else if (hour > k_hours_per_day)
		hour = k_hours_per_day;
	return (hour % k_clock_face_hours) / k_clock_face_divisor;
}

// Gives the minute of the local time as a fraction of an hour.
// @retail 0xbcb10
real clock_minute_get_function_value()
{
	s_local_time time;
	local_time_get(&time);
	long minute = time.minute;
	if (minute < 0)
		minute = 0;
	else if (minute > k_last_minute)
		minute = k_last_minute;
	return minute / k_minutes_per_hour;
}

// Gives the second of the local time as a fraction of a minute.
// @retail 0xbcb60
real clock_second_get_function_value()
{
	s_local_time time;
	local_time_get(&time);
	long second = time.second;
	if (second < 0)
		second = 0;
	else if (second > k_last_second)
		second = k_last_second;
	return second / (real)k_seconds_per_minute;
}

// Gives a value for today's holiday: 0.25 on Christmas, 0.5 on New Year's Day, 0.75 on Halloween and 1 on
// 7 July. All other days give 0, even 4 July and 12 December, which holiday_get_today also tells apart.
// @retail 0xbcbb0
real holiday_get_function_value()
{
	/* Written this way to match the original's code, which stores the value even where nothing reads it. */
	volatile real result = 0.0f;
	switch (holiday_get_today())
	{
	case _holiday_christmas:
		result = 0.25f;
		return 0.25f;
	case _holiday_new_years_day:
		result = 0.5f;
		return 0.5f;
	case _holiday_halloween:
		result = 0.75f;
		return 0.75f;
	case _holiday_july_7:
		result = 1.0f;
		break;
	}
	return result;
}

// Returns the object that has a scenario object name at present, or NONE. There are at most 640 names.
// @retail 0xbb760
long object_from_scenario_name(short name_index)
{
	if (name_index >= 0 && name_index < k_scenario_object_name_count)
		return g_object_indices_by_name[name_index];
	return NONE;
}

// Links the object to the simulation entity that shares its state over the network,
// then calls the object type's attachment callback.
// @retail 0xbb780
void object_attach_simulation_entity(long object_index, long entity_index)
{
	OBJECT_DATUM_AT(object_index)->replication_entity_index = entity_index;
	object_dispatch_attach_simulation_entity(object_index);
}

// Detaches the object's network entity and clears its smoothing flags.
// The separate declaration keeps this call out of line in the original build.
__declspec(noinline) void object_detach_simulation_entity(long object_index);

// Tells the object's type that it loses its network entity. Clears the link and the flags that let
// the game smooth the object's position and orientation between network updates.
// @retail 0xbb7b0
void object_detach_simulation_entity(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	object_dispatch_detach_simulation_entity(object_index);
	object->replication_entity_index = NONE;
	object->smoothing_flags = 0;
}

// Tells the object's type that it loses its network entity. Clears the link and the flags that let
// the game smooth the object's position and orientation between network updates.
// This repeats object_detach_simulation_entity to match the original's code.
PRIVATE __forceinline void object_detach_simulation_entity_inline(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	object_dispatch_detach_simulation_entity(object_index);
	object->replication_entity_index = NONE;
	object->smoothing_flags = 0;
}

// Detaches the network entity from every object that has one.
// @retail 0xbb7f0
void objects_detach_simulation_entities()
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;
	object_iterator_new(&state.iterator, k_object_iterator_all_types, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != 0)
	{
		if (state.object->replication_entity_index != NONE)
			object_detach_simulation_entity_inline(state.iterator.object_index);
	}
}

// Tells every object that an object is being removed, so that it can drop its references.
// @retail 0xbb880
void __stdcall objects_notify_object_removed(long deleted_object_index)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;

	object_iterator_new(&state.iterator, k_object_iterator_all_types, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != 0)
	{
		object_dispatch_object_removed(state.iterator.object_index, deleted_object_index);
	}
}

// Tells every object that a player is being removed, so that it can drop its references.
// @retail 0xbb8f0
void objects_notify_player_removed(long player_index)
{
	struct
	{
		s_object *object;
		s_object_table_cursor iterator;
	} state;
	object_iterator_new(&state.iterator, k_object_iterator_all_types, 0);
	while ((state.object = object_advance_walk(&state.iterator)) != 0)
	{
		object_dispatch_player_removed(state.iterator.object_index, player_index);
	}
}

// Puts an object on the garbage list, whose members cleanup may delete, or takes it off. Adding it can postpone
// cleanup but never brings it forward. Exempt objects get the deadline without joining the list. Only active
// members count toward the cleanup threshold.
// @retail 0xbb950
void object_garbage_update(long object_index, bool add, long delay_ticks)
{
	s_base_object_header *header = &((s_base_object_header *)g_object_headers->data)[object_index & k_object_pool_index_mask];
	s_object *object = header->object;

	if (add)
	{
		if (!TEST_FIELD_BIT(object->is_on_garbage_list) && !TEST_FIELD_BIT(object->is_exempt_from_cleanup))
		{
			s_object_globals *list = g_object_globals;
			object->next_garbage_index = list->first_garbage_index;
			list->first_garbage_index = object_index;
			object->is_on_garbage_list = 1;
			if (TEST_FIELD_BIT(header->active))
				list->active_garbage_count++;
		}
		object->garbage_time = (object->garbage_time > delay_ticks + g_game_time_globals->game_time) ?
			object->garbage_time : delay_ticks + g_game_time_globals->game_time;
	}
	else if (TEST_FIELD_BIT(object->is_on_garbage_list))
	{
		s_object_globals *list = g_object_globals;
		long *link = &list->first_garbage_index;
		while (*link != object_index)
			link = &((s_base_object_header *)g_object_headers->data)[*link & k_object_pool_index_mask].object->next_garbage_index;
		long &next = object->next_garbage_index;
		*link = next;
		next = NONE;
		object->flags &= ~k_object_on_garbage_list;
		if (TEST_FIELD_BIT(header->active))
			list->active_garbage_count--;
	}
}

// Looks up a function common to all object types and returns true if it recognizes the name.
// Writes the value clamped to [0, 1] and whether the function is active. A positive value is active.
// Exported emblem values stay active even at zero. An unknown name gives zero and is inactive.
// @retail 0xbcc20
bool __stdcall object_query_function_value(long object_index, long name, real *out, bool *active)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	bool forced_active = false;
	bool recognized = true;
	real value = 0.0f;
	switch (name)
	{
	case _object_function_one:
		value = 1.0f;
		break;
	case _object_function_zero:
		value = 0.0f;
		break;
	case _object_function_alive:
		value = TEST_FIELD_BIT(object->body_depleted) ? 0.0f : 1.0f;
		break;

	/* Heading is 0.5 when the forward vector points along the scenario's north_angle
	   and 1 when it is nearly vertical. */
	case _object_function_heading:
		{
			transform4x3f *matrix = object_node_transform(object_index, 0);
			if (fabs(matrix->forward.k) < k_heading_vertical_limit)
			{
				real angle = (real)atan2(matrix->forward.i, matrix->forward.j);
				value = angle_subtract_wrapped(angle, g_scenario->north_angle) * k_turns_per_radian + 0.5f;
			}
			else
				value = 1.0f;
		}
		break;
	/* The one-based variant number is divided by the variant count. No variant gives zero. */
	case _object_function_variant:
		{
			s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
			s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
			if (model->variant_count > 0)
			{
				long variant = object->variant_index + 1;
				variant = variant < 0 ? 0 : variant > model->variant_count ? model->variant_count : variant;
				value = (real)variant / model->variant_count;
			}
		}
		break;

	// Calendar and clock values use local time. The shot timer uses game time.
	case _object_function_holiday:
		value = holiday_get_function_value();
		break;
	case _object_function_loud_shot:
		value = loud_shot_get_function_value();
		break;
	case _object_function_clock_hour:
		value = clock_hour_get_function_value();
		break;
	case _object_function_constant_one_6b9:
		value = 1.0f;
		break;
	case _object_function_clock_minute:
		value = clock_minute_get_function_value();
		break;
	case _object_function_clock_second:
		value = clock_second_get_function_value();
		break;

	case _object_function_body_vitality:
		value = object->body_vitality;
		break;
	case _object_function_shield_vitality:
		value = object->shield_vitality;
		break;
	// The seed depends only on the object index, so this fraction stays fixed.
	case _object_function_random:
		value = (((dword)object_index * k_object_random_multiplier + k_object_random_increment) >>
			k_object_random_shift) * k_object_random_scale;
		break;
	// In multiplayer a player may have no shield to deplete.
	case _object_function_shield_empty:
		if ((g_current_game->game_mode != _game_mode_multiplayer || !((1 << object->object_type) & k_object_unit_mask) ||
			((s_unit_record *)object)->controlling_player == NONE ||
			game_engine_get_maximum_shield(((s_unit_record *)object)->controlling_player, k_player_shield_limit_selector) > 0.0f) &&
			object->shield_vitality == 0.0f)
			value = 1.0f;
		else
			value = 0.0f;
		break;
	case _object_function_constant_one_6b4:
		value = 1.0f;
		break;
	case _object_function_recent_body_damage:
		value = object->recent_body_damage;
		break;
	case _object_function_light_switch:
		value = light_switch_get_fraction();
		break;
	case _object_function_recent_shield_damage:
		value = object->recent_shield_damage;
		break;
	case _object_function_excess_shield:
		value = object->shield_vitality - 1.0f;
		break;
	// All objects read the same four script values.
	case _object_function_script_0:
		value = g_object_globals->function_values[0];
		break;
	case _object_function_script_1:
		value = g_object_globals->function_values[1];
		break;
	case _object_function_script_2:
		value = g_object_globals->function_values[2];
		break;
	case _object_function_script_3:
		value = g_object_globals->function_values[3];
		break;

	case _hud_function_appearance_one:
	case _hud_function_emblem_foreground:
	case _hud_function_emblem_background:
	case _hud_function_appearance_bit_0_clear:
	case _hud_function_appearance_bit_1_sign:
	case _hud_function_appearance_bit_2_sign:
		forced_active = object_query_emblem_function_value(object_index, name, &value);
		break;
	default:
		recognized = false;
		break;
	}

	// The tag function takes a fraction even when the source value exceeds one.
	if (value < 0.0f)
		value = 0.0f;
	else if (value > 1.0f)
		value = 1.0f;
	*out = value;
	if (forced_active)
		*active = true;
	else
		*active = value > 0.0f;
	return recognized;
}

/* The number of callback slots in s_object_type_definition, from initialize up to the type hierarchy. */
enum
{
	k_object_type_callback_count = (offsetof(s_object_type_definition, type_hierarchy) -
		offsetof(s_object_type_definition, initialize)) / sizeof(void *)
};

// This layout of s_object_type_definition takes the callback slots as an array, which the initializer below fills
// in order. Only finish_creation and query_function_value do work on the base type. The last slot, callback_80,
// gets a function that ignores its argument.
struct s_object_base_type_definition
{
	char const *name;
	long group_tag;
	short datum_size;
	short scenario_datums_offset;
	long scenario_palette_and_size;
	void *functions[k_object_type_callback_count];
	void *type_hierarchy[k_object_type_hierarchy_size];
	s_object_type_definition *next;
};

CHECK_OFFSET(s_object_base_type_definition, functions, 0x10);
CHECK_OFFSET(s_object_base_type_definition, type_hierarchy, 0x84);
CHECK_SIZE(s_object_base_type_definition, sizeof(s_object_type_definition));

s_object_base_type_definition g_object_type_base =
{
	"object",
	_tag_code_object,
	(short)sizeof(s_object_common_datum),
	NONE,
	NONE,
	{
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL, NULL, (void *)object_create_variant_objects, NULL,
		NULL, NULL, NULL, (void *)object_query_function_value,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		NULL, NULL, NULL, NULL,
		(void *)callback_ignore_argument
	},
	{ &g_object_type_base, NULL }
};

/* One color range that a tint color may be picked from. required_model_variant 0 allows every variant. */
struct s_tint_choice
{
	real weight;
	color3f lower;
	color3f upper;
	long required_model_variant;
};
CHECK_SIZE(s_tint_choice, 0x20);

/* Each entry in the untyped tint_sets block describes one color of an object definition.
   It holds the initial ranges and the functions that change the color. */
struct s_tint_set
{
	long count;
	s_tint_choice *choices;
	long function_count;
	struct s_tint_function *functions;
};

CHECK_SIZE(s_tint_set, 0x10);

// Chooses the tint colors of an object. Takes those selected by color_mask from colors. For the others, position
// and tint index determine a weighted choice among ranges allowed by the model variant and a blend within that
// range. The default is white. The clamped base colors also become the initial current colors.
// @retail 0xbe240
void __stdcall object_choose_tint_colors(long object_index, dword color_mask, color3f const *colors)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition const *definition = (s_object_definition const *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	// The object stores the base colors and then the current colors in one variable-size block.
	color3f *output = (color3f *)((byte *)object + object->change_colors_offset);
	long count = (long)((dword)(long)object->change_colors_size / (long)sizeof(color3f)) / k_object_tint_array_count;
	for (long i = 0; count > i; ++i)
	{
		s_tint_set const *entry = &((s_tint_set const *)definition->tint_sets.address)[i];
		if (color_mask & (1 << i))
			output[i] = colors[i];
		else
		{
			output[i] = *(color3f *)g_color_rgb_white;
			long choice_count = entry->count;
			if (0 < choice_count)
			{
				long last = NONE;
				dword eligible = 0;
				long variant_name = 0;
				real total_weight = 0.0f;
				real index = (real)i;
				// Position and tint index choose both a range and a point within that range.
				real seed = (real)fabs((object->position.z * k_tint_seed_z + object->position.x * k_tint_seed_x +
					index * k_tint_seed_index) + object->position.y * k_tint_seed_y);
				real selection = (real)fmod(seed, 1.0f);
				seed = (real)fabs(index * k_tint_blend_index + object->position.y);
				real blend = (real)fmod(seed, 1.0f);
				char variant_index = object->variant_index;

				if (variant_index != NONE && definition->model_tag_index != NONE)
				{
					s_model_tag_view *model = (s_model_tag_view *)g_tag_instances[definition->model_tag_index & k_tag_index_mask].bytes;
					variant_name = model->variants[variant_index].name;
				}

				// Only choices for this model variant contribute to the total weight.
				for (long j = 0; choice_count > j; ++j)
				{
					s_tint_choice *choice = &entry->choices[j];
					if (!choice->required_model_variant || choice->required_model_variant == variant_name)
					{
						last = j;
						total_weight += choice->weight;
						eligible |= 1 << j;
					}
				}

				// The last eligible choice also absorbs any rounding error in the sum.
				if (eligible && total_weight > 0.0f)
				{
					real cumulative = 0.0f;
					real target = selection * total_weight;
					long j = 0;
					do
					{
						s_tint_choice *choice = &entry->choices[j];
						if (eligible & (1 << j))
						{
							cumulative += choice->weight;
							if (j == last || cumulative >= target)
							{
								color_interpolate(&output[i], &choice->lower, &choice->upper, k_color_interpolation_hsv, blend);
								break;
							}
						}
						++j;
					} while (j < choice_count);
					/* Written this way to match the original's code. */
					do {} while (false);
				}
			}
		}

		// Start the current color at the clamped base color.
		output[i].red = output[i].red < 0.0f ? 0.0f : output[i].red > 1.0f ? 1.0f : output[i].red;
		output[i].green = output[i].green < 0.0f ? 0.0f : output[i].green > 1.0f ? 1.0f : output[i].green;
		output[i].blue = output[i].blue < 0.0f ? 0.0f : output[i].blue > 1.0f ? 1.0f : output[i].blue;
		output[i + count] = output[i];
	}

	object_render_state_update_colors(object_index, true);
}

// Returns the value of an object's named function, or 0 when the function is off.
// @retail 0xbe8b0
real __stdcall object_get_function_value_or_zero(long object_index, long name)
{
	real value;
	if (!object_find_named_value(object_index, name, &value))
		value = 0.0f;
	return value;
}

// Returns the scale of an entry in the object definition's attachments block, such as a flare or beam.
// The scale is the attachment's function value, or 1 if it names no function.
// Bit 9 of the definition's flags multiplies the result by the object's scale.
// @retail 0xbe6d0
real object_attachment_get_scale(long object_index, long attachment_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition *definition = (s_object_definition *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	// The attachment address uses a signed byte offset to match the original's code.
	byte *attachment = (byte *)definition->attachments.address + attachment_index * (long)sizeof(s_attachment_definition);
	real value = 1.0f;
	long name = ((s_attachment_definition *)attachment)->function_name;
	if (name)
		object_find_named_value(object_index, name, &value);
	if ((bool)(((dword)definition->flags >> _definition_scale_attachments_bit) & 1))
		return object->scale * value;
	return value;
}

/* A change of a tint color: blend_name is the function that blends between the two colors, scale_name the
   function that scales the result. Either may be 0. */
struct s_tint_function
{
	long unknown00;
	dword flags;
	color3f lower;
	color3f upper;
	long scale_name;
	long blend_name;
};

CHECK_SIZE(s_tint_function, 0x28);

// Computes the object's current tint colors and returns true if it evaluates at least one tint.
// A color can stay the same. Each tint starts at its base color. The last blend in the definition
// replaces that color, then all scale factors multiply the result.
// @retail 0xbe8e0
bool __stdcall object_update_tint_colors(long object_index)
{
	s_object_common_datum *object = OBJECT_DATUM_AT(object_index);
	s_object_definition const *definition =
		(s_object_definition const *)g_tag_instances[object->definition_index & k_tag_index_mask].bytes;
	bool result = false;
	if (definition->runtime_flags & k_definition_update_tints)
	{
		color3f *base = (color3f *)((byte *)object + object->change_colors_offset);
		long count = (long)((dword)(long)object->change_colors_size / (long)sizeof(color3f)) / k_object_tint_array_count;
		for (long i = 0; i < count; i++)
		{
			s_tint_set *entry = &((s_tint_set *)definition->tint_sets.address)[i];
			color3f *current = &base[count + i];
			*current = base[i];
			for (long j = 0; j < entry->function_count; ++j)
			{
				s_tint_function *function = &entry->functions[j];
				if (function->blend_name)
				{
					color_interpolate(current, &function->lower, &function->upper, function->flags,
						object_get_function_value_or_zero(object_index, function->blend_name));
				}
			}
			for (long j = 0; j < entry->function_count; ++j)
			{
				s_tint_function *function = &entry->functions[j];
				if (function->scale_name)
				{
					real value = object_get_function_value_or_zero(object_index, function->scale_name);
					current->red *= value;
					current->green *= value;
					current->blue *= value;
				}
			}
			current->red = current->red < 0.0f ? 0.0f : current->red > 1.0f ? 1.0f : current->red;
			current->green = current->green < 0.0f ? 0.0f : current->green > 1.0f ? 1.0f : current->green;
			current->blue = current->blue < 0.0f ? 0.0f : current->blue > 1.0f ? 1.0f : current->blue;
			result = true;
		}
	}
	return result;
}
