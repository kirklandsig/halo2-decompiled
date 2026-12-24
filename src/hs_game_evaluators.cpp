// @flags /O2 /Ob1 /arch:SSE /Gr
/* Game scripts use these evaluators to read and change game state. The signatures that follow them
   give the result and argument types. Numbers in brackets are indices in g_hs_functions_table. */

#include "base_definitions.h"
#include "main_globals.h"
#include "globals.h"
#include "game_state_memory.h"
#include "hs_game_evaluators.h"
#include "render_targets.h"
#include "hud_messages.h"
#include "kill_volumes.h"
#include "unit_recording_playback.h"
#include "timed_effect.h"
#include "physics_globals.h"
#include "ai_script_commands.h"
#include "unit_requests.h"
#include "unit_script_functions.h"
#include "scenario_ramps.h"
#include "object_memory_and_update.h"
#include "object_script_values.h"
#include "unit_animation_access.h"
#include "command_scripts.h"
#include "command_script_targeting.h"
#include "script_object_list.h"
#include "machine_door_automation.h"
#include "model_name_lookup.h"
#include "data_array.h"
#include "object_markers.h"
#include "object_queries.h"
#include "slot_handler.h"
#include "object_iterator.h"
#include "animation_graph_lookups.h"
#include <string.h>
#include <math.h>
#include <xmmintrin.h>

#define FLAG(bit) (1 << (bit))
#define SET_FLAG(flags, bit, value) ((value) ? ((flags) |= FLAG(bit)) : ((flags) &= ~FLAG(bit)))
#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))
#define DEGREES_TO_RADIANS (3.14159265358979323846f / 180.0f)

/* These object fields let scripts test position, attachments and vitality.
   The union exposes individual bits of the vitality flags. */
struct s_object
{
	byte unknown00[4];
	dword flags;
	byte unknown08[0xc];
	long parent_index;
	byte unknown18;
	byte ai_combat_flags;
	byte unknown1a[0x30 - 0x1a];
	point3f center;
	byte unknown3c[0xc0 - 0x3c];
	word physics_and_script_flags;
	byte unknownc2[0xe8 - 0xc2];
	real maximum_vitality;
	real body_vitality;
	real shield_vitality;
	byte unknownf4[0x104 - 0xf4];
	short shield_stun_ticks;
	byte unknown106[4];
	union
	{
		word vitality_status;
		struct
		{
			word : 2;
			word is_body_depleted : 1;
			word : 13;
		};
	};
};

struct s_object_header
{
	byte unknown00[8];
	s_object *object;
};

s_object *object_try_get(long object_index, dword type_mask);

/* Unit and device fields follow the common object data. All offsets start at the beginning of the object. */
struct s_unit
{
	byte unknown000[0x12c];
	long actor_index;
	byte unknown130[4];
	union
	{
		dword unit_flags;
		struct
		{
			dword : 12;
			dword unit_flag12 : 1;
			dword : 14;
			dword unit_flag27 : 1;
			dword : 4;
		};
	};
	short team_index;
	byte unknown13a[0x1fc - 0x13a];
	short parent_seat_index;
	byte unknown1fe[0x23e - 0x1fe];
	char throwable_count[2];
	byte unknown240[0x248 - 0x240];
	long vehicle_driver_index;
	long vehicle_gunner_index;
	byte unknown250[0x33e - 0x250];
	short animation_control_block_offset;
};

struct s_device
{
	byte unknown000[0x134];
	real position;
	byte unknown138[0x140 - 0x138];
	real power;
	byte unknown144[0x1cc - 0x144];
	dword device_flags;
};

/* Each entry in g_device_groups occupies 12 bytes. */
struct s_device_group
{
	byte unknown00[4];
	real value;
	byte unknown08[4];
};

/* Each 12-byte list header points to a chain of references in g_object_list_references. */
struct s_object_list_datum
{
	byte unknown00[6];
	short count;
	long first_reference_index;
};

s_record_pool *g_object_list_headers;

/* Scripts share the lighting, animation and cleanup settings in g_object_globals. */
struct s_object_list;
extern s_object_list *g_object_globals;

struct s_object_globals_view
{
	byte unknown00;
	bool garbage_collection_requested;
	bool force_garbage_collection;
	byte unknown03[0x1c - 3];
	point3f ambient_color;
	byte unknown28[0x70 - 0x28];
	real function_values[4];
	bool holds_final_pose;
	bool filters_sound_curves;
	bool weapon_output_disabled;
};

/* The first of the 0x4201 bytes controls whether surfaces can break. */
extern byte *g_breakable_surface_state;

/* The scripted camera can follow a unit and report how long a move has left. */
struct s_unknown_78;
extern s_unknown_78 *g_camera_scripting_globals;

struct s_hs_camera_state
{
	byte unknown00;
	bool has_new_command;
	short mode;
	byte unknown04[0x14 - 4];
	long remaining_ticks;
	byte unknown18[0x3c - 0x18];
	long unit_index;
};

/* Cutscene scripts control the letterbox, object placement and whether players can revert. */
struct s_cutscene_globals;
extern s_cutscene_globals *g_cutscene_globals;

struct s_hs_cutscene_state
{
	real letterbox_fade;
	bool shows_letterbox;
	byte unknown05;
	bool allows_player_revert;
	bool skips_object_placement;
	byte unknown08[0x22 - 8];
	bool requires_revert_check;
};

/* Scripts can change the parameters in g_timed_effect_globals while a screen effect runs. */
struct s_timed_effect_view
{
	byte current_parameters[0xac];
	bool is_enabled;
	bool is_initialized;
	byte unknownae[0x170 - 0xae];
	bool fade_start_pending;
	byte unknown171[3];
	real fade_exponent;
	real fade_start_time;
	real fade_end_time;
	real channel_scales[4];
	real near_clip_distance;
	real far_clip_distance;
	bool blend_requested;
	byte unknown199[3];
	real initial_blend_value;
	real target_blend_value;
	real blend_start_time;
	real blend_end_time;
	bool bitmap_enabled;
	byte unknown1ad[0x1b4 - 0x1ad];
	bool custom_colors_enabled;
	byte unknown1b5[3];
	color4f color1b8;
	color4f color1c8;
	byte unknown1d8[0x3f8 - 0x1d8];
	real screen_gamma;
};

void timed_effect_start_depth_blur(real a, real b, real c, real d, real e, real f, real g);
void timed_effect_set_bitmap(long tag_index);

byte g_hs_paired_flags_first;
byte g_hs_paired_flags_second;

/* The first three bytes of g_input_globals include separate switches for input and controller feedback. */
struct s_input_globals;
extern s_input_globals g_input_globals;

struct s_input_globals_view
{
	bool initialized;
	bool suppressed;
	bool feedback_suppressed;
};

/* Scripts can override the bloom settings and request a return to the defaults. */
struct s_bloom_overrides
{
	bool is_enabled;
	bool reset_requested;
	byte unknown02[2];
	real blur_pass_count;
	real distortion;
	real strength;
	real falloff;
	real blur_scale;
	bool source_blending_enabled;
	bool discards_destination;
	bool flag1a;
	byte unknown1b;
	real composite_alpha;
	real blur_offset;
};

s_bloom_overrides *g_bloom_overrides;

/* Each 0x28-byte entry in g_ai_flock_pool has its own switch for flock activity. */
struct s_flock_activation_view
{
	byte unknown00[0xe];
	bool is_enabled;
	byte unknown0f[0x28 - 0xf];
};

extern s_record_pool *g_ai_flock_pool;

/* Each script thread occupies 0x418 bytes in g_hs_threads. A negative wake time has a special meaning. */
struct s_hs_thread_view
{
	byte unknown000[8];
	long sleep_until;
	byte unknown00c[0x418 - 0xc];
};

extern s_record_pool *g_hs_threads;

enum
{
	k_hs_sleep_command_script = -3
};

/* A wake time of -3 makes the thread wait until its command script runs it again. */
inline void hs_thread_set_sleep(long thread_index, long sleep_until)
{
	((s_hs_thread_view *)g_hs_threads->data)[thread_index & 0xffff].sleep_until = sleep_until;
}

/* A real result travels through the script frame as its raw bits. */
inline void hs_return_real(long thread_index, real value)
{
	hs_thread_return_value(thread_index, *(long *)&value);
}

inline long game_seconds_to_ticks_round(real seconds)
{
	return real_to_long((real)g_game_time_globals->ticks_per_second * seconds);
}

byte g_vehicle_ground_spray_enabled;
bool g_campaign_modifiers_active[16];

struct s_hud_state;
extern s_hud_state *g_hud_state;

/* The timer begins at offset 0x1398. The numbers in its field names are offsets in the HUD state. */
struct s_hud_timer_view
{
	long time1398;
	short ticks139c;
	short ticks139e;
	short offset_x;
	short offset_y;
	short corner13a4;
	bool is_paused;
	bool countdown_enabled;
};

struct s_hud_state_view
{
	byte unknown0000[0x1380];
	long highlight_start_time;
	bool tutorial_highlight_enabled;
	byte unknown1385[0x1398 - 0x1385];
	s_hud_timer_view timer;
};

extern byte g_resource_loading_full_wait_requested;

/* The movement query reads the path status in each 0x888-byte actor record in g_actors. */
struct s_clump_view
{
	byte unknown000[0x504];
	short state;
	byte unknown506[6];
	bool active;
	byte unknown50d[0x888 - 0x50d];
};

/* Scripts can switch lights over time or disable their rendering separately. */
struct s_light_globals
{
	bool is_switched_on;
	byte unknown01[3];
	long switch_start_time;
	bool is_rendering_enabled;
};

s_light_globals *g_light_globals;

long g_object_camera[12];
byte g_object_camera_replaces_view;
long *g_mission_objective_states;
byte g_cutscene_object_shadows_enabled;
long g_command_script_current_actor_index;

long object_list_from_players(void);

/* These flags affect all four local player slots and precede their entries in g_local_player_assignments. */
struct s_local_player_flags_view
{
	byte unknown00[5];
	bool any_player_dead;
	bool control_disabled;
	bool allows_look_only;
};

point3f g_screen_fade_color;

/* looping_sound_find_by_tag locates a 0x18-byte entry in g_object_looping_sounds. */
struct s_looping_sound_script_view
{
	byte unknown00[4];
	word flags;
	byte unknown06[2];
	real scale;
	byte unknown0c[0x18 - 0xc];
};

long __stdcall looping_sound_find_by_tag(long value);

/* A script can change the strength of the playing effect by matching its label. */
struct s_sound_effect_tracks;
extern s_sound_effect_tracks *g_sound_effect_tracks;

struct s_script_sound_track_view
{
	byte unknown00[0x14];
	bool has_playing_effect;
	byte unknown15[0x20 - 0x15];
	long label;
	real playback_strength;
};

struct s_new_hud_visibility_view
{
	byte unknown000[0x1d2];
	bool is_visible;
};

s_new_hud_visibility_view *g_new_hud_state;

/* Tutorials and messages have separate visibility flags in g_hud_visibility_flags. */
struct s_view_globals;
extern s_view_globals *g_hud_visibility_flags;

struct s_hud_script_flags
{
	byte unknown00;
	bool tutorials_enabled;
	bool messages_enabled;
};

/* Scripts can override the text that appears when the player gets a hint. */
struct s_player_request_globals;
extern s_player_request_globals *g_player_request_globals;

struct s_player_hint_script_view
{
	byte unknown000[0x6c0];
	long override_text_id;
	bool override_enabled;
	bool hints_enabled;
};

/* Vehicle fields use offsets from the start of the object, including the common object and unit data. */
struct s_vehicle
{
	byte unknown000[0x3ac];
	long value_3ac;
};

void __stdcall sound_classes_fade_by_name(char const *name, long value_bits, real time);
void sound_classes_set_ducking(char const *name, bool set);
void object_wake_with_parents(long object_index);
void hud_set_tutorial_message(short index);
void hud_start_timed_message(short index);
void hud_timer_start(short a, short b);
void hud_timer_set_paused(bool flag);

long object_from_scenario_name(short name_index);

/* Each 0x24-byte scenario name identifies an object placement by type and index. */
struct s_scenario_object_name
{
	char name[0x20];
	short type;
	short index;
};

struct s_scenario_object_names_view
{
	byte unknown00[0x48];
	long object_name_count;
	s_scenario_object_name *object_names;
};

typedef void (__stdcall *hs_object_name_callback)(short name_index);

// Creates the object at its scenario placement if the name is free.
// @retail 0x29fd40
void __stdcall object_create_for_name(short name_index)
{
	if (name_index != NONE)
		object_create_by_scenario_name(name_index, false);
}

// Frees the scenario name for a new instance while leaving the old object in play.
// @retail 0x29fd60
void __stdcall object_force_named_creation(short name_index)
{
	if (name_index != NONE)
		object_create_by_scenario_name(name_index, true);
}

// Requests deletion before creating a replacement. An object tied to a player keeps its name and survives.
// @retail 0x29fd80
void __stdcall object_recreate_by_name(short name_index)
{
	if (name_index != NONE)
	{
		long object_index = object_from_scenario_name(name_index);
		if (object_index != NONE && !object_is_tied_to_player(object_index))
			object_request_deletion(object_index);
		object_create_by_scenario_name(name_index, false);
	}
}

// Requests deletion of the named object unless it is tied to a player.
// @retail 0x29fdd0
void __stdcall object_delete_by_name(short name_index)
{
	if (name_index != NONE)
	{
		long object_index = object_from_scenario_name(name_index);
		if (object_index != NONE && !object_is_tied_to_player(object_index))
			object_request_deletion(object_index);
	}
}

point3f *object_get_world_position(long object_index, point3f *result);

/* This is the inline form of distance3d. The order of the terms matches the original's code. */
inline real distance3d_inline(point3f const *a, point3f const *b)
{
	vector3f v;
	v.i = b->x - a->x;
	v.j = b->y - a->y;
	v.k = b->z - a->z;
	return (real)sqrt(v.j * v.j + (v.i * v.i + v.k * v.k));
}

bool trigger_volume_contains_point(long trigger_volume_index, point3f const *point);

/* Tests each object's center. An empty list passes the test for all and fails the test for any.
   The repeated checks for NONE match the original's code. */
// @retail 0x29f6c0
bool trigger_volume_has_listed_objects(long list_index, short trigger_volume_index, bool all)
{
	bool result = all;
	long reference_index;
	long object_index = object_list_get_first_inlined(list_index, &reference_index);
	if (object_index == NONE)
		goto done;
	while (object_index != NONE)
	{
		point3f const *center = object_index == NONE ? NULL : &((s_object *)object_get(object_index))->center;
		if (trigger_volume_contains_point(trigger_volume_index, center))
		{
			if (!all)
				{ result = true; break; }
		}
		else if (all)
		{
			{ result = false; break; }
		}
		object_index = script_list_advance_reference(&reference_index);
	}
done:
	return result;
}

/* Each 0x21c-byte player record names the unit the player currently controls. */
struct s_hs_player_unit_view
{
	byte unknown000[0x2c];
	long unit_index;
	byte unknown030[0x21c - 0x30];
};

long object_list_create(void);

/* The list count still increases if the reference pool is full. */
inline void object_list_prepend_player_unit(long list_index, long object_index)
{
	s_object_list_datum *list = &((s_object_list_datum *)g_object_list_headers->data)[list_index & 0xffff];
	long reference_index = record_pool_allocate(g_object_list_references);
	if (reference_index != NONE)
	{
		s_script_object_reference *reference = (s_script_object_reference *)(g_object_list_references->data +
			(reference_index & 0xffff) * g_object_list_references->size);
		reference->object_index = object_index;
		reference->next_reference_index = list->first_reference_index;
		list->first_reference_index = reference_index;
	}
	list->count++;
}

// Lists the players' units in reverse player order, skipping players without a unit.
// @retail 0x29f480
long object_list_from_players(void)
{
	long list_index = object_list_create();
	s_record_pool *players = g_player_records;
	long player_index = data_datum_index(players, record_pool_get_next_used_index(players, 0));
	while (player_index != NONE)
	{
		s_hs_player_unit_view *player = &((s_hs_player_unit_view *)g_player_records->data)[player_index & 0xffff];
		if (player->unit_index != NONE)
			object_list_prepend_player_unit(list_index, player->unit_index);
		players = g_player_records;
		player_index = data_datum_index(players, data_find_index(players,
			player_index == NONE ? 0 : (player_index & 0xffff) + 1));
	}
	return list_index;
}

/* The point at offset 0x30 is the object's center. The pointer arithmetic matches the original's code. */
PRIVATE __forceinline bool object_is_inside_volume(long object_index, short trigger_volume_index)
{
	s_object *object_data = (s_object *)object_get(object_index);
	object_data = (s_object *)((byte *)object_data + 0x30);
	return trigger_volume_contains_point(trigger_volume_index, (point3f const *)object_data);
}

/* Moves each player whose unit is outside the volume to the flag, facing in the flag's direction. */
// @retail 0x29f5b0
void players_teleport_outside_volume(short trigger_volume_index, short cutscene_flag_index)
{
	s_record_pool *players = g_player_records;
	long player_index = data_datum_index(players, record_pool_get_next_used_index(players, 0));
	while (player_index != NONE)
	{
		s_hs_player_unit_view *player = &((s_hs_player_unit_view *)g_player_records->data)[player_index & 0xffff];
		if (player->unit_index != NONE &&
			!object_is_inside_volume(player->unit_index, trigger_volume_index))
		{
			hs_object_apply_cutscene_flag(player->unit_index, cutscene_flag_index, true, true);
		}
		players = g_player_records;
		player_index = data_datum_index(players, data_find_index(players, player_index == NONE ? 0 : (player_index & 0xffff) + 1));
	}
}

/* Returns the distance to the nearest object in the list, or -1 for a missing target or an empty list. */
// @retail 0x29fad0
real objects_distance_to_object(long list_index, long object_index)
{
	real minimum_distance = 3.4028234663852886e+38f;
	if (object_index != NONE)
	{
		point3f origin;
		object_get_world_position(object_index, &origin);
		long reference_index;
		long list_object_index = script_list_head_object(list_index, &reference_index);
		while (list_object_index != NONE)
		{
			point3f point;
			object_get_world_position(list_object_index, &point);
			real distance = distance3d_inline(&origin, &point);
			if (minimum_distance > distance)
				minimum_distance = distance;
			list_object_index = script_list_advance_reference(&reference_index);
		}
	}
	if (minimum_distance == 3.4028234663852886e+38f)
		return -1.0f;
	return minimum_distance;
}

/* Each 0x38-byte cutscene flag gives a position and a facing direction in the scenario. */
struct s_scenario_cutscene_flag_view
{
	byte unknown00[0x24];
	point3f position;
	real yaw;
	real pitch;
};

struct s_scenario_cutscene_flags_view
{
	byte unknown000[0x1e0];
	long cutscene_flag_count;
	s_scenario_cutscene_flag_view *cutscene_flags;
};

bool unit_is_facing_point(long unit_index, point3f const *point, real angle);

struct s_hs_object_header
{
	short salt;
	byte flags;
	byte type;
	byte unknown04[4];
	s_object *object;
};

/* Checks whether the angle to the target is strictly less than the limit in degrees, ignoring obstacles.
   For bipeds and vehicles the test uses the head marker or, if absent, the first node.
   For other targets it uses the object's center. */
// @retail 0x29f7a0
bool unit_can_see_object(long object_index, long unit_index, real degrees)
{
	bool result = false;
	if (object_index != NONE)
	{
		point3f point;
		if (object_try_get(object_index, 3))
		{
			s_object_marker marker;
			object_find_markers(object_index, 0x4000095, &marker, 1, false);
			point = marker.matrix.position;
		}
		else
		{
			point = ((s_object *)object_get(object_index))->center;
		}
		result = unit_is_facing_point(unit_index, &point, degrees * DEGREES_TO_RADIANS);
	}
	return result;
}

/* Reports whether any listed unit faces the object within the given angle in degrees.
   The two facing tests keep a volatile result to match the original's code. */
// @retail 0x29f850
bool object_list_can_see_object(long list_index, long object_index, real degrees)
{
	volatile bool result = false;
	long reference_index;
	long unit_index = object_list_get_first_inlined(list_index, &reference_index);
	if (unit_index != NONE)
	{
		do
		{
			if (unit_try_and_get(unit_index) && unit_can_see_object(object_index, unit_index, degrees))
				return true;
			unit_index = script_list_advance_reference(&reference_index);
		} while (unit_index != NONE);
		return result;
	}
	return result;
}

/* Tests whether any listed unit faces the flag. An invalid flag or an empty list gives false. */
// @retail 0x29f970
bool object_list_can_see_flag(long list_index, short cutscene_flag_index, real degrees)
{
	volatile bool result = false;
	long reference_index;
	long unit_index = object_list_get_first_inlined(list_index, &reference_index);
	if (unit_index != NONE)
	{
		do
		{
			if (unit_try_and_get(unit_index) &&
				cutscene_flag_index >= 0 && cutscene_flag_index < ((s_scenario_cutscene_flags_view *)g_scenario)->cutscene_flag_count &&
				unit_is_facing_point(unit_index, &((s_scenario_cutscene_flags_view *)g_scenario)->cutscene_flags[cutscene_flag_index].position, degrees * DEGREES_TO_RADIANS))
			{
				return true;
			}
			unit_index = script_list_advance_reference(&reference_index);
		} while (unit_index != NONE);
		return result;
	}
	return result;
}

/* Returns the nearest listed object's distance from the flag, or -1 for an invalid flag or empty list. */
// @retail 0x29fc00
real objects_distance_to_flag(long list_index, short cutscene_flag_index)
{
	real minimum_distance = 3.4028234663852886e+38f;
	if (cutscene_flag_index >= 0 && cutscene_flag_index < ((s_scenario_cutscene_flags_view *)g_scenario)->cutscene_flag_count)
	{
		point3f *position = &((s_scenario_cutscene_flags_view *)g_scenario)->cutscene_flags[cutscene_flag_index].position;
		long reference_index;
		long list_object_index = script_list_head_object(list_index, &reference_index);
		while (list_object_index != NONE)
		{
			point3f point;
			object_get_world_position(list_object_index, &point);
			real distance = distance3d_inline(position, &point);
			if (minimum_distance > distance)
				minimum_distance = distance;
			list_object_index = script_list_advance_reference(&reference_index);
		}
	}
	if (minimum_distance == 3.4028234663852886e+38f)
		return -1.0f;
	return minimum_distance;
}

/* Passes the index of each name containing the text to the callback. Matching is case sensitive. */
// @retail 0x29ff60
void scenario_visit_object_names(char const *string, hs_object_name_callback callback)
{
	s_scenario_object_names_view *scenario = (s_scenario_object_names_view *)g_scenario;
	for (short name_index = 0; name_index < scenario->object_name_count; name_index++)
	{
		s_scenario_object_name *object_name = &scenario->object_names[name_index];
		if (strstr(object_name->name, string))
			callback(name_index);
	}
}

extern s_record_pool *g_object_list_references;

/* Index zero and negative indices select the first object. An index past the end gives NONE. */
// @retail 0x2a0280
long object_list_get_element(long list_index, short index)
{
	long reference_index;
	long object_index = script_list_head_object(list_index, &reference_index);
	while (index > 0 && object_index != NONE)
	{
		object_index = script_list_advance_reference(&reference_index);
		index--;
	}
	return object_index;
}

/* A timed shield delay lasts at most 0x7ffe game ticks.
   The next value, 0x7fff, stops recharge indefinitely. */
// @retail 0x2a0310
void object_delay_shield_recharge(long object_index, real seconds)
{
	if (object_index != NONE)
	{
		long ticks = game_seconds_to_ticks_round(seconds);
		s_object *object = (s_object *)object_get(object_index);
		object->shield_stun_ticks = (short)PIN(ticks, 0, 0x7ffe);
	}
}

/* The object's definition supplies the model used to look up damage regions by name. */
struct s_object_definition_model_view
{
	byte unknown00[0x38];
	long model_index;
};

struct s_object_definition_header_view
{
	long definition_index;
};

/* Changes the damage state only if the object's definition has a model. */
// @retail 0x2a0380
void object_set_named_region_state(long object_index, long region_name, short state)
{
	if (object_index != NONE)
	{
		s_object_definition_header_view *object = (s_object_definition_header_view *)object_get(object_index);
		s_object_definition_model_view *definition = (s_object_definition_model_view *)g_tag_instances[object->definition_index & 0xffff].bytes;
		if (definition->model_index != NONE)
			object_region_change_damage_state(object_index, model_find_region(definition->model_index, (string_handle)region_name), state, true);
	}
}

/* A true flag skips bitmaps for the listed objects and their children.
   The separate calls match the original's code. */
// @retail 0x2a03d0
void object_list_request_resources(long list_index, bool flag)
{
	long reference_index;
	long object_index = script_list_head_object(list_index, &reference_index);
	while (object_index != NONE)
	{
		if (flag)
			object_request_resources(object_index, true);
		else
			object_request_resources(object_index, false);
		object_index = script_list_advance_reference(&reference_index);
	}
}

/* Each 0xb0-byte cluster in g_loaded_level_section has a list of predicted resources at offset 0x84. */
struct s_cluster_resource_view
{
	byte unknown00[0x84];
	byte preload_list[0xb0 - 0x84];
};

struct s_structure_resource_clusters
{
	byte unknown000[0x9c];
	long cluster_count;
	s_cluster_resource_view *clusters;
};

struct s_predicted_resource_block;
bool predicted_resources_request(s_predicted_resource_block const *block, short mode);
void location_find_for_position(s_location *location, point3f const *point);

/* Requests resources other than bitmaps for the cluster containing the point. */
// @retail 0x2a0470
void cluster_request_resources_at_point(real x, real y, real z)
{
	point3f point;
	s_location location;
	s_structure_resource_clusters *bsp = (s_structure_resource_clusters *)g_loaded_level_section;

	point.x = x;
	point.y = y;
	point.z = z;
	location_find_for_position(&location, &point);
	if (location.cluster_index >= 0 && location.cluster_index < bsp->cluster_count)
		predicted_resources_request((s_predicted_resource_block const *)bsp->clusters[location.cluster_index].preload_list, 1);
}

struct s_hs_object_definition_view
{
	long definition_index;
};

struct s_loop_allocator;
struct s_data_header_40;
extern s_data_header_40 *g_object_memory;
void loop_compact(s_loop_allocator *loop);
void objects_collect_garbage();

/* Requests deletion of all objects that use the definition,
   then collects garbage and compacts object memory. */
// @retail 0x2a0580
void objects_purge_tag_instances(long definition_index)
{
	struct
	{
		s_hs_object_definition_view *object;
		s_object_table_cursor iterator;
	} state;

	object_iterator_new(&state.iterator, 0, 0);
	while ((state.object = (s_hs_object_definition_view *)object_advance_walk(&state.iterator)) != NULL)
	{
		if (state.object->definition_index == definition_index)
			object_request_deletion(state.iterator.object_index);
	}
	objects_collect_garbage();
	loop_compact((s_loop_allocator *)g_object_memory);
}

long effect_new_from_impact(point3f const *point, vector3f const *direction, vector3f const *normal, long tag_index, long mode, long deterministic);

/* Places the effect at the flag, facing along its yaw and pitch.
   The extra reference to the position matches the original's code. */
// @retail 0x2a05f0
void effect_create_at_flag(long effect_index, short cutscene_flag_index)
{
	s_scenario_cutscene_flag_view *flag = &((s_scenario_cutscene_flags_view *)g_scenario)->cutscene_flags[cutscene_flag_index];
	point3f *position = &flag->position;
	point3f *const &kept = position;
	vector3f forward;
	forward.i = cosf(flag->yaw) * cosf(flag->pitch);
	forward.j = sinf(flag->yaw) * cosf(flag->pitch);
	forward.k = sinf(flag->pitch);
	effect_new_from_impact(kept, &forward, g_real_math_up3d, effect_index, 1, 1);
}

struct s_effect_owner;
void effect_start_at_named_marker(s_effect_owner const *owner, long object_index, long marker_name, real scale_a, long tag_index, short unknown18, real scale_b, point3f const *origin, vector3f const *direction);

/* A named marker must exist. A zero name also accepts the object's first node as a fallback. */
// @retail 0x2a0650
void effect_create_at_marker(long effect_index, long object_index, long marker_name)
{
	if (effect_index != NONE && object_index != NONE)
	{
		s_object_marker marker;
		if (object_find_markers(object_index, marker_name, &marker, 1, false))
			effect_start_at_named_marker(NULL, object_index, marker_name, 1.0f, effect_index, NONE, 1.0f, NULL, NULL);
	}
}

/* These are the fields scripts fill in a 0x88-byte damage event. */
struct s_damage_data_view
{
	byte unknown00[0x1c];
	s_location location;
	point3f position;
	point3f origin;
	byte unknown3c[0x7c - 0x3c];
	short material_index;
	byte unknown7e[0x88 - 0x7e];
};

struct s_damage_event;
void damage_event_initialize(s_damage_event *data, long definition_index);
long __stdcall damage_apply_in_radius(s_damage_event *data, long ignore_object_index);
void __stdcall damage_apply_to_object(s_damage_event *data, long object_index, short node_index, short hit_region_index, short region_entry_index, vector3f const *impact_normal);

/* Applies damage in a radius around the flag. In mode 4 the client leaves scripted damage to the host. */
// @retail 0x2a06a0
void damage_at_cutscene_flag(short cutscene_flag_index, long definition_index)
{
	if (g_current_game_options->mode != 4)
	{
		s_scenario_cutscene_flag_view *const &flag = &((s_scenario_cutscene_flags_view *)g_scenario)->cutscene_flags[cutscene_flag_index];
		s_damage_data_view data;
		data.material_index = NONE;
		damage_event_initialize((s_damage_event *)&data, definition_index);
		point3f *position = &flag->position;
		data.origin = *position;
  data.position = data.origin;
		location_find_for_position(&data.location, position);
		damage_apply_in_radius((s_damage_event *)&data, NONE);
	}
}

/* Places the hit at the object's world position without singling out a node or damage region. */
// @retail 0x2a07c0
void damage_apply_scripted_hit(long definition_index, long object_index)
{
	if (g_current_game_options->mode != 4 && object_index != NONE)
	{
		s_damage_data_view data;
		data.material_index = NONE;
		damage_event_initialize((s_damage_event *)&data, definition_index);
		object_get_world_position(object_index, &data.position);
		data.origin = data.position;
		location_find_for_position(&data.location, &data.position);
		damage_apply_to_object((s_damage_event *)&data, object_index, NONE, NONE, NONE, NULL);
	}
}

/* Applies a separate hit to each listed object, using its own position as the origin. */
// @retail 0x2a0730
void damage_apply_to_list(long definition_index, long list_index)
{
	long reference_index;
	long object_index = object_list_get_first_inlined(list_index, &reference_index);
	while (object_index != NONE)
	{
		damage_apply_scripted_hit(definition_index, object_index);
		object_index = script_list_advance_reference(&reference_index);
	}
}

static inline long local_player_first_index(void)
{
	long result = NONE;

	for (long i = 0; i < 4; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

static inline long local_player_next(long index)
{
	long result = NONE;
	long start = index == NONE ? 0 : index + 1;

	for (long i = start; i < 4; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

static inline bool local_player_valid(long local_player_index)
{
	bool result = false;
	if (local_player_index != NONE)
		result = g_local_player_assignments->entries[local_player_index] != NONE;
	return result;
}

/* Targets the units of the local players only. A client in mode 4 leaves damage to the host. */
// @retail 0x2a0840
void damage_local_player_units(long definition_index)
{
	if (g_current_game_options->mode != 4)
	{
		for (long local_player_index = local_player_first_index(); local_player_index != NONE; local_player_index = local_player_next(local_player_index))
		{
			if (local_player_valid(local_player_index))
			{
				long player_index = g_local_player_assignments->entries[local_player_index];
				long unit_index = ((s_hs_player_unit_view *)g_player_records->data)[player_index & 0xffff].unit_index;
				if (unit_index != NONE)
				{
					s_damage_data_view data;
					data.material_index = NONE;
					damage_event_initialize((s_damage_event *)&data, definition_index);
					object_get_world_position(unit_index, &data.position);
					data.origin = data.position;
					location_find_for_position(&data.location, &data.position);
					damage_apply_to_object((s_damage_event *)&data, unit_index, NONE, NONE, NONE, NULL);
				}
			}
		}
	}
}

/* Each player slot holds a copy of the profile and the index of the saved profile. */
struct s_player_profile_view
{
	__int64 unknown000;
	byte unknown008[0x5c - 8];
	long campaign_level;
	byte unknown060[0x1e0 - 0x60];
};

struct s_player_slot_view
{
	byte flags;
	byte unknown001[0x18 - 1];
	s_player_profile_view profile;
	long profile_index;
};

static inline s_player_slot_view *player_slot_get(long index)
{
	return index != NONE ? (s_player_slot_view *)&g_player_slots[index] : NULL;
}

// Returns the campaign level from the signed-in player's saved profile, or 1 if none is available.
// @retail 0x2a0960
long player_slot_get_selected_level(short index)
{
	long result = 1;
	s_player_slot_view *slot = player_slot_get(index);
	if (slot && (slot->flags & FLAG(4)))
	{
		s_player_profile_view profile = slot->profile;
		if (slot->profile_index != NONE)
			result = profile.campaign_level;
	}
	return result;
}

/* Each 20-byte script expression node keeps its source offset separately from its value. */
extern s_record_pool *g_hs_expression_nodes;

struct s_hs_syntax_node_view
{
	byte unknown00[4];
	short type;
	byte unknown06[0xc - 6];
	long source_offset;
	long value;
};

/* The scenario supplies a common block of string data for the script expressions. */
struct s_hs_scenario_strings_view
{
	byte unknown000[0x1b4];
	long string_data;
};

/* Resolves each string literal's source offset to a pointer into the scenario's string data. */
// @retail 0x2a09c0
void hs_bind_string_literals(void)
{
	s_record_pool *array = g_hs_expression_nodes;
	long string_data = ((s_hs_scenario_strings_view *)g_scenario)->string_data;
	long datum = data_datum_index(array, record_pool_get_next_used_index(array, 0));
	while (datum != NONE)
	{
		s_hs_syntax_node_view *node = (s_hs_syntax_node_view *)g_hs_expression_nodes->data + (datum & 0xffff);
		if (node->type == _hs_type_string)
			node->value = node->source_offset + string_data;
		long next_index = datum == NONE ? 0 : (datum & 0xffff) + 1;
		datum = data_datum_index(array, data_find_index(array, next_index));
	}
}

/* Each change to the weather fade updates the copy in g_weather_fade_record when one is present. */
struct s_fade_record
{
	long state;
	real current;
	real target;
	long next_state;
	real rate;
	dword marker;
};

long g_weather_stopped;
long g_weather_fade_mode;
real g_weather_fade_rate;
s_fade_record *g_weather_fade_record;
real g_weather_fade_current = 1.0f;
real g_weather_fade_target = 1.0f;

inline void fade_record(void)
{
	s_fade_record *record = g_weather_fade_record;
	if (record)
	{
		record->state = g_weather_stopped;
		record->current = g_weather_fade_current;
		record->target = g_weather_fade_target;
		record->next_state = g_weather_fade_mode;
		record->rate = g_weather_fade_rate;
		record->marker = 0xdeadbeef;
	}
}

// If the weather is off, the fade rate takes it from zero to the stored target over the given seconds.
// @retail 0x2a0aa0
void weather_start_fade_in(real seconds)
{
	if (seconds < 0.0001f)
		seconds = 0.0001f;
	if (g_weather_stopped == 1)
	{
		g_weather_fade_mode = 1;
		g_weather_fade_rate = g_weather_fade_target / seconds;
	}
	fade_record();
}

// Fades active weather from its current strength to zero over the given number of seconds.
// @retail 0x2a0b20
void weather_start_fade_out(real seconds)
{
	if (seconds < 0.0001f)
		seconds = 0.0001f;
	if (g_weather_stopped == 0)
	{
		g_weather_fade_mode = 2;
		g_weather_fade_rate = (0.0f - g_weather_fade_current) / seconds;
	}
	fade_record();
}

// Limits the strength to the range 0 to 1. While weather is off, the new target waits for the next fade.
// @retail 0x2a0ba0
void weather_set_fade_target(real seconds, real target)
{
	if (seconds < 0.0001f)
		seconds = 0.0001f;
	if (target > 1.0f)
		target = 1.0f;
	else if (target < 0.0f)
		target = 0.0f;
	g_weather_fade_target = target;
	if (g_weather_stopped != 1)
	{
		g_weather_fade_rate = (target - g_weather_fade_current) / seconds;
		g_weather_fade_mode = 3;
	}
	fade_record();
}

/* [25, 26] The collector evaluates one argument per call while the types match, returning NULL each time.
   It returns the argument array at the first type mismatch or after the last argument.
   Once the arguments are ready, these calls negate a boolean or clamp a real between two bounds. */
// @retail 0x2a0c40
void __stdcall hs_evaluate_boolean_negation(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = !*(bool *)&arguments[0];
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_boolean_negation_signature = { _hs_type_boolean, 0, hs_evaluate_boolean_negation, NULL, 1, { _hs_type_boolean } };

inline real real_pin(real value, real lower, real upper)
{
	return value < lower ? lower : (value > upper ? upper : value);
}

// @retail 0x2a0c90
void __stdcall hs_evaluate_real_clamp(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = real_pin(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_real_clamp_signature = { _hs_type_real, 0, hs_evaluate_real_clamp, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };

/* [28] Returns an object list of the units controlled by players, including remote players. */
// @retail 0x2a0d10
void __stdcall hs_evaluate_player_units(short function_index, long thread_index, bool initialize)
{
	hs_thread_return_value(thread_index, object_list_from_players());
}

extern s_hs_builtin_signature const g_hs_player_units_signature = { _hs_type_object_list, 0, hs_evaluate_player_units, NULL, 0 };

void kill_volume_clear_disable_flag(long index);

/* [29, 30] A set bit disables a kill volume. The trigger volume supplies the index of that bit. */
// @retail 0x2a0d30
void __stdcall hs_evaluate_kill_volume_enable(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		kill_volume_clear_disable_flag(*(short *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_enable_kill_volume_signature = { _hs_type_void, 0, hs_evaluate_kill_volume_enable, NULL, 1, { _hs_type_trigger_volume } };

/* Each 0x44-byte trigger volume can refer to a kill volume or have NONE in its place. */
struct s_scenario_trigger_volume
{
	byte unknown00[0x40];
	short kill_volume_index;
	byte unknown42[2];
};

struct s_scenario_trigger_volumes_view
{
	byte unknown000[0x108];
	long trigger_volume_count;
	s_scenario_trigger_volume *trigger_volumes;
};

// @retail 0x2a0d70
void __stdcall hs_evaluate_kill_volume_disable(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long  trigger_volume_index = *(short *)&arguments[0];
		if (trigger_volume_index != NONE)
		{
			s_scenario_trigger_volume *trigger_volume = &((s_scenario_trigger_volumes_view *)g_scenario)->trigger_volumes[trigger_volume_index];
			if (trigger_volume->kill_volume_index != NONE)
				g_kill_volume_globals->bits[trigger_volume->kill_volume_index >> 5] |= 1 << (trigger_volume->kill_volume_index & 31);

		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_disable_kill_volume_signature = { _hs_type_void, 0, hs_evaluate_kill_volume_disable, NULL, 1, { _hs_type_trigger_volume } };

/* [31] The trigger volume selects which players stay put.
   The cutscene flag gives the destination for the rest. */
// @retail 0x2a0df0
void __stdcall hs_players_teleport_outside_volume(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		players_teleport_outside_volume(*(short *)&arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_teleport_outside_players_signature = { _hs_type_void, 0, hs_players_teleport_outside_volume, NULL, 2, { _hs_type_trigger_volume, _hs_type_cutscene_flag } };

/* [32-34] The single-object, any and all tests use object centers. A missing object fails the first test. */
// @retail 0x2a0e40
void __stdcall hs_volume_has_object(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[1];
		long trigger_volume_index = *(short *)&arguments[0];
		bool inside = false;
		if (object_index != NONE)
		{
			s_object *object = (s_object *)object_get(object_index);
			point3f *center = &object->center;
			if (trigger_volume_contains_point(trigger_volume_index, center))
				inside = true;
		}
		*(bool *)&result = inside;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_volume_has_object_signature = { _hs_type_boolean, 0, hs_volume_has_object, NULL, 2, { _hs_type_trigger_volume, _hs_type_object } };

// @retail 0x2a0ec0
void __stdcall hs_volume_has_any(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long list_index = arguments[1];
		long trigger_volume_index = *(short *)&arguments[0];
		*(bool *)&result = trigger_volume_has_listed_objects(list_index, trigger_volume_index, false);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_volume_has_any_signature = { _hs_type_boolean, 0, hs_volume_has_any, NULL, 2, { _hs_type_trigger_volume, _hs_type_object_list } };

// @retail 0x2a0f20
void __stdcall hs_volume_has_all(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long list_index = arguments[1];
		long trigger_volume_index = *(short *)&arguments[0];
		*(bool *)&result = trigger_volume_has_listed_objects(list_index, trigger_volume_index, true);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_volume_has_all_signature = { _hs_type_boolean, 0, hs_volume_has_all, NULL, 2, { _hs_type_trigger_volume, _hs_type_object_list } };

/* [35, 36] Both searches check up to 128 nearby objects. Only the second takes a mask of object types. */
// @retail 0x2a0f80
void __stdcall hs_evaluate_volume_objects(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long trigger_volume_index = *(short *)&arguments[0];
		long list_index = trigger_volume_list_objects(trigger_volume_index, NONE);
		hs_thread_return_value(thread_index, list_index);
	}
}

extern s_hs_builtin_signature const g_hs_volume_objects_signature = { _hs_type_object_list, 0, hs_evaluate_volume_objects, NULL, 1, { _hs_type_trigger_volume } };

// @retail 0x2a0fc0
void __stdcall hs_evaluate_typed_volume_objects(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, trigger_volume_list_objects(*(short *)&arguments[0], arguments[1]));
	}
}

extern s_hs_builtin_signature const g_hs_typed_volume_objects_signature = { _hs_type_object_list, 0, hs_evaluate_typed_volume_objects, NULL, 2, { _hs_type_trigger_volume, _hs_type_long_integer } };

/* [37-39] Script lists use zero-based indices. The stored count includes dead objects.
   The living count skips objects whose body vitality is depleted. */
// @retail 0x2a1010
void __stdcall hs_evaluate_list_element(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, object_list_get_element(arguments[0], *(short *)&arguments[1]));
}

extern s_hs_builtin_signature const g_hs_list_element_signature = { _hs_type_object, 0, hs_evaluate_list_element, NULL, 2, { _hs_type_object_list, _hs_type_short_integer } };

// @retail 0x2a1060
void __stdcall hs_evaluate_list_count(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long list_index = arguments[0];
		short count = 0;
		if (list_index != NONE)
			count = ((s_object_list_datum *)g_object_list_headers->data)[list_index & 0xffff].count;
		*(short *)&result = count;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_list_count_signature = { _hs_type_short_integer, 0, hs_evaluate_list_count, NULL, 1, { _hs_type_object_list } };

inline void object_globals_set_value_70(long index, real value)
{
	if (index >= 0 && index < NUMBEROF(((s_object_globals_view *)g_object_globals)->function_values))
		((s_object_globals_view *)g_object_globals)->function_values[index] = PIN(value, 0.0f, 1.0f);
}

inline void object_create_if_named(short name_index, bool flag)
{
	if (name_index != NONE)
		object_create_by_scenario_name(name_index, flag);
}

short object_list_get_survivor_count(long list_index);

// @retail 0x2a10d0
void __stdcall hs_evaluate_living_count(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = object_list_get_survivor_count(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_living_count_signature = { _hs_type_short_integer, 0, hs_evaluate_living_count, NULL, 1, { _hs_type_object_list } };

/* [40, 41] A script can place an effect at a cutscene flag or on a named object marker. */
// @retail 0x2a1120
void __stdcall hs_evaluate_flag_effect(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		effect_create_at_flag(arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_flag_effect_signature = { _hs_type_void, 0, hs_evaluate_flag_effect, NULL, 2, { _hs_type_effect, _hs_type_cutscene_flag } };

// @retail 0x2a1170
void __stdcall hs_evaluate_marker_effect(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		effect_create_at_marker(arguments[0], arguments[1], arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_marker_effect_signature = { _hs_type_void, 0, hs_evaluate_marker_effect, NULL, 3, { _hs_type_effect, _hs_type_object, _hs_type_string_id } };

/* [42-44] A hit at a flag affects an area. The object and list forms apply hits directly to their targets. */
// @retail 0x2a11c0
void __stdcall hs_evaluate_flag_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		damage_at_cutscene_flag(*(short *)&arguments[1], arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_flag_damage_signature = { _hs_type_void, 0, hs_evaluate_flag_damage, NULL, 2, { _hs_type_damage, _hs_type_cutscene_flag } };

// @retail 0x2a1210
void __stdcall hs_evaluate_object_hurt_single_target(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		damage_apply_scripted_hit(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_single_target_hit_builtin = { _hs_type_void, 0, hs_evaluate_object_hurt_single_target, NULL, 2, { _hs_type_damage, _hs_type_object } };

// @retail 0x2a1260
void __stdcall hs_evaluate_list_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		damage_apply_to_list(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_list_damage_signature = { _hs_type_void, 0, hs_evaluate_list_damage, NULL, 2, { _hs_type_damage, _hs_type_object_list } };

/* [46-48] Normal creation needs a free name. Forced creation keeps the
   old object under a new identifier. Recreation first tries to delete it. */
// @retail 0x2a12f0
void __stdcall hs_evaluate_object_creation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_create_if_named(*(short *)&arguments[0], false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_creation_signature = { _hs_type_void, 0, hs_evaluate_object_creation, NULL, 1, { _hs_type_object_name } };

// @retail 0x2a1340
void __stdcall hs_evaluate_forced_creation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_create_if_named(*(short *)&arguments[0], true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_forced_creation_signature = { _hs_type_void, 0, hs_evaluate_forced_creation, NULL, 1, { _hs_type_object_name } };

// @retail 0x2a1390
void __stdcall hs_evaluate_object_recreation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_recreate_by_name(*(short *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_recreation_signature = { _hs_type_void, 0, hs_evaluate_object_recreation, NULL, 1, { _hs_type_object_name } };

/* [49-51] These apply the same three creation rules to every scenario name containing the supplied text. */
// @retail 0x2a13e0
void __stdcall hs_objects_create_by_substring(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenario_visit_object_names((char const *)arguments[0], object_create_for_name);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_create_by_substring_signature = { _hs_type_void, 0, hs_objects_create_by_substring, NULL, 1, { _hs_type_string } };
// @retail 0x2a1430
void __stdcall hs_objects_force_by_substring(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenario_visit_object_names((char const *)arguments[0], object_force_named_creation);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_force_substring_creation_signature = { _hs_type_void, 0, hs_objects_force_by_substring, NULL, 1, { _hs_type_string } };
// @retail 0x2a1480
void __stdcall hs_objects_recreate_by_substring(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenario_visit_object_names((char const *)arguments[0], object_recreate_by_name);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_recreate_by_substring_signature = { _hs_type_void, 0, hs_objects_recreate_by_substring, NULL, 1, { _hs_type_string } };

/* [52, 53] Deleting an object directly or by part of its name spares player units,
   their attachments, their parents and items marked as held by a player. */
// @retail 0x2a14d0
void __stdcall hs_evaluate_object_deletion(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		if (object_index != NONE && !object_is_tied_to_player(object_index))
			object_request_deletion(object_index);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_deletion_signature = { _hs_type_void, 0, hs_evaluate_object_deletion, NULL, 1, { _hs_type_object } };

// @retail 0x2a1520
void __stdcall hs_objects_delete_by_substring(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenario_visit_object_names((char const *)arguments[0], object_delete_by_name);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_delete_by_substring_signature = { _hs_type_void, 0, hs_objects_delete_by_substring, NULL, 1, { _hs_type_string } };

/* [54, 55] Deletion by type affects unprotected root objects. NONE selects all types.
   If vehicles are included, players get an exit request first. */
// @retail 0x2a1570
void __stdcall hs_objects_delete_all(short function_index, long thread_index, bool initialize)
{
	hs_objects_delete_by_type(NONE);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_delete_all_objects_signature = { _hs_type_void, 0, hs_objects_delete_all, NULL, 0 };

inline void object_disable_shadow_if_present(long object_index, bool flag)
{
	if (object_index != NONE)
		object_set_shadow_disabled(object_index, flag);
}

// @retail 0x2a1590
void __stdcall hs_objects_purge_type_mask(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_objects_delete_by_type(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_delete_by_type_signature = { _hs_type_void, 0, hs_objects_purge_type_mask, NULL, 1, { _hs_type_long_integer } };

/* [56] Deletion by definition also runs garbage collection immediately. */
// @retail 0x2a15d0
void __stdcall hs_objects_purge_tag_instances(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		objects_purge_tag_instances(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_delete_by_definition_signature = { _hs_type_void, 0, hs_objects_purge_tag_instances, NULL, 1, { _hs_type_object_definition } };

void object_hide_or_show(long object_index, bool flag);

/* [57] Hiding an object also removes its attached lights from the map until it is shown again. */
// @retail 0x2a1610
void __stdcall hs_evaluate_object_visibility(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		if (object_index != NONE)
			object_hide_or_show(object_index, *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_visibility_signature = { _hs_type_void, 0, hs_evaluate_object_visibility, NULL, 2, { _hs_type_object, _hs_type_boolean } };

/* [58] Passing true disables the shadow. An object whose definition forbids shadows cannot regain one. */
// @retail 0x2a1660
void __stdcall hs_evaluate_object_shadows(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_disable_shadow_if_present(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_shadows_signature = { _hs_type_void, 0, hs_evaluate_object_shadows, NULL, 2, { _hs_type_object, _hs_type_boolean } };

/* [59] The four shared object values use indices 0 through 3. Values are limited to the range 0 to 1. */
// @retail 0x2a16b0
void __stdcall hs_object_set_global_value(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_globals_set_value_70(arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_set_global_value_signature = { _hs_type_void, 0, hs_object_set_global_value, NULL, 2, { _hs_type_long_integer, _hs_type_real } };

void object_interpolated_value_start(long object_index, long name, real value, real frames);

/* [60] Blends a named value over a duration in frames at 30 frames per second.
   A new name takes its value immediately. */
// @retail 0x2a1720
void __stdcall hs_object_blend_named_value(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_interpolated_value_start(arguments[0], arguments[1], *(real *)&arguments[2], *(real *)&arguments[3]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_blend_named_value_signature = { _hs_type_void, 0, hs_object_blend_named_value, NULL, 4, { _hs_type_object, _hs_type_string_id, _hs_type_real, _hs_type_real } };

inline void unit_blend_channel_if_present(long unit_index, long name, real value, real time)
{
	if (unit_index != NONE)
		unit_animation_channel_blend_set_by_name(unit_index, name, value, time);
}

/* [61, 62] A script can clear one named value or all the values it has set on an object. */
// @retail 0x2a1770
void __stdcall hs_object_clear_named_value(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_interpolated_value_clear(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_clear_named_value_signature = { _hs_type_void, 0, hs_object_clear_named_value, NULL, 2, { _hs_type_object, _hs_type_string_id } };

// @retail 0x2a17c0
void __stdcall hs_object_clear_all_values(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_interpolated_values_clear_all(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_clear_object_values_signature = { _hs_type_void, 0, hs_object_clear_all_values, NULL, 1, { _hs_type_object } };

void object_physics_flag_set(long object_index, bool flag);

/* [63] Changing this flag rebuilds the object's physics component. */
// @retail 0x2a1800
void __stdcall hs_evaluate_object_physics(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_physics_flag_set(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_physics_signature = { _hs_type_void, 0, hs_evaluate_object_physics, NULL, 2, { _hs_type_object, _hs_type_boolean } };

/* [64, 65] Bit 10 forces the object open. The wake command lets its physics bodies move again. */
// @retail 0x2a1850
void __stdcall hs_object_force_open(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		if (object_index != NONE)
		{
			s_object *object = (s_object *)object_get(object_index);
			word *flags = &object->physics_and_script_flags;
			SET_FLAG(*flags, 10, *(bool *)&arguments[1]);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_force_open_signature = { _hs_type_void, 0, hs_object_force_open, NULL, 2, { _hs_type_object, _hs_type_boolean } };

void __stdcall object_set_physics_at_rest(long object_index, bool disable);

// @retail 0x2a18d0
void __stdcall hs_evaluate_object_resume_body_motion(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		if (object_index != NONE)
			object_set_physics_at_rest(object_index, false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_wake_signature = { _hs_type_void, 0, hs_evaluate_object_resume_body_motion, NULL, 1, { _hs_type_object } };

/* [66] Bit 1 of the object's AI combat flags blocks firing. */
// @retail 0x2a1920
void __stdcall hs_actor_set_firing_block(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		if (object_index != NONE)
		{
			s_object *object = (s_object *)object_get(object_index);
			byte *flags = &object->ai_combat_flags;
			SET_FLAG(*flags, 1, *(bool *)&arguments[1]);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_actor_firing_block_signature = { _hs_type_void, 0, hs_actor_set_firing_block, NULL, 2, { _hs_type_object, _hs_type_boolean } };

/* [67] Bit 0 restricts melee attacks independently of firing. */
// @retail 0x2a19a0
void __stdcall hs_actor_restrict_melee(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		if (object_index != NONE)
		{
			s_object *object = (s_object *)object_get(object_index);
			byte *flags = &object->ai_combat_flags;
			SET_FLAG(*flags, 0, *(bool *)&arguments[1]);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_actor_melee_restriction_signature = { _hs_type_void, 0, hs_actor_restrict_melee, NULL, 2, { _hs_type_object, _hs_type_boolean } };

inline real object_get_body_vitality(long object_index)
{
	s_object *object = object_try_get(object_index, NONE);
	real result = -1.0f;
	if (object)
	{
		result = 0.0f;
		if (!TEST_FIELD_BIT(object->is_body_depleted))
			result = object->body_vitality;
	}
	return result;
}

/* [69, 239] Body vitality is a fraction of the maximum.
   Both forms return -1 for a missing object and zero for a depleted body. */
// @retail 0x2a1a20
void __stdcall hs_evaluate_body_vitality(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = object_get_body_vitality(arguments[0]);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_object_body_vitality_signature = { _hs_type_real, 0, hs_evaluate_body_vitality, NULL, 1, { _hs_type_object } };
extern s_hs_builtin_signature const g_hs_unit_body_vitality_signature = { _hs_type_real, 0, hs_evaluate_body_vitality, NULL, 1, { _hs_type_unit } };

inline real object_get_shield_vitality(long object_index)
{
	s_object *object = object_try_get(object_index, NONE);
	real result = -1.0f;
	if (object)
	{
		result = 0.0f;
		if (!TEST_FIELD_BIT(object->is_body_depleted))
			result = object->shield_vitality;
	}
	return result;
}

/* [70, 240] An overcharged shield can exceed 1. A depleted body
   reports zero shield vitality. A missing object or unit gives -1. */
// @retail 0x2a1a90
void __stdcall hs_evaluate_shield_vitality(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = object_get_shield_vitality(arguments[0]);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_object_shield_vitality_signature = { _hs_type_real, 0, hs_evaluate_shield_vitality, NULL, 1, { _hs_type_object } };
extern s_hs_builtin_signature const g_hs_unit_shield_vitality_signature = { _hs_type_real, 0, hs_evaluate_shield_vitality, NULL, 1, { _hs_type_unit } };

/* [71] Fades recent shield damage to a target over the given seconds,
   up to 127 ticks. A target and duration of zero clear the fade. */
// @retail 0x2a1b00
void __stdcall hs_evaluate_object_fade(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_fade_start(arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_fade_signature = { _hs_type_void, 0, hs_evaluate_object_fade, NULL, 3, { _hs_type_object, _hs_type_real, _hs_type_real } };

/* [72] The stored flag has the opposite sense. Bit 7 skips physics when the object detaches. */
// @retail 0x2a1b50
void __stdcall hs_enable_physics_on_detach(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		if (object_index != NONE)
		{
			s_object *object = (s_object *)object_get(object_index);
			word *flags = &object->physics_and_script_flags;
			SET_FLAG(*flags, 7, !*(bool *)&arguments[1]);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_physics_on_detach_signature = { _hs_type_void, 0, hs_enable_physics_on_detach, NULL, 2, { _hs_type_object, _hs_type_boolean } };

/* [73, 74] The parent query gives NONE for a root object.
   Attachment joins the second object to the first at the two named markers. */
// @retail 0x2a1bd0
void __stdcall hs_evaluate_object_parent(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		long parent_index = NONE;
		if (object_index != NONE)
			parent_index = object_get(object_index)->parent_index;
		hs_thread_return_value(thread_index, parent_index);
	}
}

extern s_hs_builtin_signature const g_hs_object_parent_signature = { _hs_type_object, 0, hs_evaluate_object_parent, NULL, 1, { _hs_type_object } };

long object_find_child_at_marker(long object_index, long marker_name);
void object_attach_at_markers(long object_index, long marker_name, long other_object_index, long other_marker_name);

// @retail 0x2a1c30
void __stdcall hs_evaluate_object_attachment(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_attach_at_markers(arguments[0], arguments[1], arguments[2], arguments[3]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_attach_objects_signature = { _hs_type_void, 0, hs_evaluate_object_attachment, NULL, 4, { _hs_type_object, _hs_type_string_id, _hs_type_object, _hs_type_string_id } };

/* [75] Returns the first child on the marker's node less than one unit from the marker in node space.
   A missing marker selects the origin of the first node. No matching child gives NONE. */
// @retail 0x2a1c80
void __stdcall hs_evaluate_marker_child(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, object_find_child_at_marker(arguments[0], arguments[1]));
	}
}

extern s_hs_builtin_signature const g_hs_marker_child_signature = { _hs_type_object, 0, hs_evaluate_marker_child, NULL, 2, { _hs_type_object, _hs_type_string_id } };

void object_detach_from_parent(long object_index);
struct s_hs_object_parent_view { byte unknown00[0x14]; long parent_object_index; };
struct s_hs_attachment_header { byte unknown00[8]; s_hs_object_parent_view *object; };

/* [76] The second object detaches only if the first is its current parent. */
// @retail 0x2a1cc0
void __stdcall hs_evaluate_object_detachment(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long parent_index = arguments[0];
		long object_index = arguments[1];
		if (parent_index != NONE && object_index != NONE && ((s_hs_attachment_header *)g_object_headers->data)[object_index & 0xffff].object->parent_object_index == parent_index)
			object_detach_from_parent(object_index);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_detach_object_signature = { _hs_type_void, 0, hs_evaluate_object_detachment, NULL, 2, { _hs_type_object, _hs_type_object } };

/* [77] The scale change also applies to children. The duration uses 30 ticks per second. */
// @retail 0x2a1d30
void __stdcall hs_evaluate_object_scale(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_scale_with_children(arguments[0], *(real *)&arguments[1], *(short *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_scale_signature = { _hs_type_void, 0, hs_evaluate_object_scale, NULL, 3, { _hs_type_object, _hs_type_real, _hs_type_short_integer } };

void object_set_velocity_along_axes(long object_index, real a, real b, real c);

/* [78, 79] The speeds use the object's forward, left and up axes.
   The forward-only form clears the other two components. */
// @retail 0x2a1d80
void __stdcall hs_evaluate_forward_speed(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_velocity_along_axes(arguments[0], *(real *)&arguments[1], 0.0f, 0.0f);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_forward_speed_signature = { _hs_type_void, 0, hs_evaluate_forward_speed, NULL, 2, { _hs_type_object, _hs_type_real } };

// @retail 0x2a1dd0
void __stdcall hs_evaluate_local_velocity(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_velocity_along_axes(arguments[0], *(real *)&arguments[1], *(real *)&arguments[2], *(real *)&arguments[3]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_local_velocity_signature = { _hs_type_void, 0, hs_evaluate_local_velocity, NULL, 4, { _hs_type_object, _hs_type_real, _hs_type_real, _hs_type_real } };

/* [80] Bit 17 marks the object for deletion when it becomes inactive. */
// @retail 0x2a1e20
void __stdcall hs_object_delete_on_deactivation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		if (object_index != NONE)
		{
			s_object *object = (s_object *)object_get(object_index);
			dword *flags = &object->flags;
			SET_FLAG(*flags, 17, true);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_delete_on_deactivation_signature = { _hs_type_void, 0, hs_object_delete_on_deactivation, NULL, 1, { _hs_type_object } };

/* [82, 83] Both check for missing markers of the given name.
   The first reports whether any are missing and the second returns the count. */
// @retail 0x2a1e80
void __stdcall hs_object_has_missing_markers(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long marker_name = arguments[1];
		long object_index = arguments[0];
		short count = damage_count_missing_markers(object_index, marker_name);
		bool found = count > 0;
		*(byte *)&result = found;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_has_missing_markers_signature = { _hs_type_boolean, 0, hs_object_has_missing_markers, NULL, 2, { _hs_type_object, _hs_type_string_id } };

// @retail 0x2a1ee0
void __stdcall hs_evaluate_missing_marker_count(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = damage_count_missing_markers(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_missing_marker_count_signature = { _hs_type_short_integer, 0, hs_evaluate_missing_marker_count, NULL, 2, { _hs_type_object, _hs_type_string_id } };

void damage_apply_to_named_region(long object_index, long region_name, real damage);

/* [84] The damage amount is a fraction of the named region's vitality. */
// @retail 0x2a1f40
void __stdcall hs_evaluate_region_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		damage_apply_to_named_region(arguments[0], arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_region_damage_signature = { _hs_type_void, 0, hs_evaluate_region_damage, NULL, 3, { _hs_type_object, _hs_type_string_id, _hs_type_real } };

/* [85, 86] A script or the model can protect an object from death.
   The floor test accepts protected objects with body vitality at or below 0.0002. */
// @retail 0x2a1f90
void __stdcall hs_object_prevent_death(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		if (object_index != NONE)
		{
			s_object *object = (s_object *)object_get(object_index);
			word *flags = &object->vitality_status;
			SET_FLAG(*flags, 14, *(bool *)&arguments[1]);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_prevent_death_signature = { _hs_type_void, 0, hs_object_prevent_death, NULL, 2, { _hs_type_object, _hs_type_boolean } };

bool object_is_at_vitality_floor(long object_index);

// @retail 0x2a2010
void __stdcall hs_object_is_at_floor(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = object_is_at_vitality_floor(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_vitality_floor_test_signature = { _hs_type_boolean, 0, hs_object_is_at_floor, NULL, 1, { _hs_type_object } };

/* [87, 88] Both defer collection until an update. The last request decides whether to force it. */
// @retail 0x2a2060
void __stdcall hs_evaluate_garbage_collection(short function_index, long thread_index, bool initialize)
{
	s_object_globals_view *globals = (s_object_globals_view *)g_object_globals;
	globals->garbage_collection_requested = true;
	globals->force_garbage_collection = false;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_garbage_collection_signature = { _hs_type_void, 0, hs_evaluate_garbage_collection, NULL, 0 };

// @retail 0x2a2080
void __stdcall hs_evaluate_forced_collection(short function_index, long thread_index, bool initialize)
{
	s_object_globals_view *globals = (s_object_globals_view *)g_object_globals;
	globals->garbage_collection_requested = true;
	globals->force_garbage_collection = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_forced_collection_signature = { _hs_type_void, 0, hs_evaluate_forced_collection, NULL, 0 };

inline void object_globals_set_point_1c(real x, real y, real z)
{
	s_object_globals_view *globals = (s_object_globals_view *)g_object_globals;
	globals->ambient_color.x = x;
	globals->ambient_color.y = y;
	globals->ambient_color.z = z;
}

/* [89] Each tick selects one of 30 groups of abandoned items,
   bodies and debris to check. Mode 4 leaves cleanup to the host. */
// @retail 0x2a20a0
void __stdcall hs_evaluate_abandoned_cleanup(short function_index, long thread_index, bool initialize)
{
	game_engine_remove_abandoned_objects();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_abandoned_object_cleanup_signature = { _hs_type_void, 0, hs_evaluate_abandoned_cleanup, NULL, 0 };

void object_list_set_damage_enabled(long list_index, bool can_take_damage);

/* [90, 91] The damage switch also applies to objects attached by the listed objects' model variants. */
// @retail 0x2a20c0
void __stdcall hs_objects_disable_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_list_set_damage_enabled(arguments[0], false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objects_disable_damage_signature = { _hs_type_void, 0, hs_objects_disable_damage, NULL, 1, { _hs_type_object_list } };

// @retail 0x2a2100
void __stdcall hs_objects_enable_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_list_set_damage_enabled(arguments[0], true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objects_enable_damage_signature = { _hs_type_void, 0, hs_objects_enable_damage, NULL, 1, { _hs_type_object_list } };

/* [92, 93] An object can stay opaque at any distance.
   A separate flag excludes it from collision tests that check the flag. */
// @retail 0x2a2140
void __stdcall hs_object_disable_fading(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_never_fades(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_disable_distance_fading_signature = { _hs_type_void, 0, hs_object_disable_fading, NULL, 2, { _hs_type_object, _hs_type_boolean } };

void object_set_collision_exclusion(long object_index, bool flag);

// @retail 0x2a2190
void __stdcall hs_evaluate_collision_exclusion(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_collision_exclusion(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_collision_exclusion_signature = { _hs_type_void, 0, hs_evaluate_collision_exclusion, NULL, 2, { _hs_type_object, _hs_type_boolean } };

/* [94, 95] An object can belong to every cluster when connected to the map.
   Scripted lighting overrides local lighting independently of cluster membership. */
// @retail 0x2a21e0
void __stdcall hs_object_use_all_clusters(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_in_all_clusters(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_all_clusters_signature = { _hs_type_void, 0, hs_object_use_all_clusters, NULL, 2, { _hs_type_object, _hs_type_boolean } };

// @retail 0x2a2230
void __stdcall hs_evaluate_scripted_lighting(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_uses_scripted_lighting(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_scripted_lighting_signature = { _hs_type_void, 0, hs_evaluate_scripted_lighting, NULL, 2, { _hs_type_object, _hs_type_boolean } };

/* [96-98] The two directional lights take pitch and yaw in degrees,
   then three color components. The ambient light takes just the color. */
// @retail 0x2a2280
void __stdcall hs_evaluate_primary_light(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scripted_lighting_set_primary_light(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2], *(real *)&arguments[3], *(real *)&arguments[4]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_primary_light_signature = { _hs_type_void, 0, hs_evaluate_primary_light, NULL, 5, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };

// @retail 0x2a22d0
void __stdcall hs_evaluate_secondary_light(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scripted_lighting_set_secondary_light(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2], *(real *)&arguments[3], *(real *)&arguments[4]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_secondary_light_signature = { _hs_type_void, 0, hs_evaluate_secondary_light, NULL, 5, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };

// @retail 0x2a2320
void __stdcall hs_lighting_set_ambient(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_globals_set_point_1c(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ambient_light_signature = { _hs_type_void, 0, hs_lighting_set_ambient, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };

inline void object_set_shield_fraction(long object_index, real fraction)
{
	if (object_index != NONE)
	{
		s_object *object = (s_object *)object_get(object_index);
		fraction = PIN(fraction, 0.0f, 1.0f);
		object->shield_vitality = object->maximum_vitality * fraction;
	}
}

/* [99, 100] Both entries request textures along with the other resources for each object and its children. */
// @retail 0x2a2380
void __stdcall hs_objects_preload_with_textures(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_list_request_resources(arguments[0], false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_preload_objects_signature = { _hs_type_void, 0, hs_objects_preload_with_textures, NULL, 1, { _hs_type_object_list } };
extern s_hs_builtin_signature const g_hs_preload_objects_alias_signature = { _hs_type_void, 0, hs_objects_preload_with_textures, NULL, 1, { _hs_type_object_list } };

/* [101] Skips bitmaps throughout each object's hierarchy. */
// @retail 0x2a23c0
void __stdcall hs_objects_preload_without_textures(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_list_request_resources(arguments[0], true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objects_nontexture_preload_signature = { _hs_type_void, 0, hs_objects_preload_without_textures, NULL, 1, { _hs_type_object_list } };

struct s_predicted_resource_block;
bool predicted_resources_request(s_predicted_resource_block const *block, short mode);

/* [102-104] The definition supplies the resource list.
   Entries 102 and 104 include bitmaps and 103 skips them. */
// @retail 0x2a2400
void __stdcall hs_definition_predict_resources(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long definition_index = arguments[0];
		if (definition_index != NONE)
			predicted_resources_request((s_predicted_resource_block const *)(g_tag_instances[definition_index & 0xffff].bytes + 0xb4), 2);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_preload_definition_signature = { _hs_type_void, 0, hs_definition_predict_resources, NULL, 1, { _hs_type_object_definition } };

// @retail 0x2a2470
void __stdcall hs_definition_preload_without_textures(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long definition_index = arguments[0];
		if (definition_index != NONE)
			predicted_resources_request((s_predicted_resource_block const *)(g_tag_instances[definition_index & 0xffff].bytes + 0xb4), 1);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_definition_nontexture_preload_signature = { _hs_type_void, 0, hs_definition_preload_without_textures, NULL, 1, { _hs_type_object_definition } };

/* [105, 106] Both apply the cutscene flag's facing. Only the first moves the object to the flag. */
// @retail 0x2a24e0
void __stdcall hs_evaluate_object_place_at_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_object_apply_cutscene_flag(arguments[0], *(short *)&arguments[1], true, true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_place_at_flag_builtin = { _hs_type_void, 0, hs_evaluate_object_place_at_flag, NULL, 2, { _hs_type_object, _hs_type_cutscene_flag } };

// @retail 0x2a2530
void __stdcall hs_evaluate_object_orientation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_object_apply_cutscene_flag(arguments[0], *(short *)&arguments[1], false, true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_orientation_signature = { _hs_type_void, 0, hs_evaluate_object_orientation, NULL, 2, { _hs_type_object, _hs_type_cutscene_flag } };

/* [107] Clamps the fraction to 0 through 1 and multiplies it by the maximum shield vitality.
   This writes the product directly into the field that normally holds a fraction. */
// @retail 0x2a2580
void __stdcall hs_evaluate_shield_fraction(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_shield_fraction(arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_set_shield_fraction_signature = { _hs_type_void, 0, hs_evaluate_shield_fraction, NULL, 2, { _hs_type_object, _hs_type_real } };

/* [108, 109] The first delay uses seconds. The second sets the shield timer to 0x7fff so it never expires. */
// @retail 0x2a2610
void __stdcall hs_evaluate_shield_stun(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_delay_shield_recharge(arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_shield_stun_signature = { _hs_type_void, 0, hs_evaluate_shield_stun, NULL, 2, { _hs_type_object, _hs_type_real } };

// @retail 0x2a2660
void __stdcall hs_object_suspend_shield_recharge(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		if (object_index != NONE)
			((s_object *)object_get(object_index))->shield_stun_ticks = 0x7fff;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_suspend_shield_recharge_signature = { _hs_type_void, 0, hs_object_suspend_shield_recharge, NULL, 1, { _hs_type_object } };

/* Like sound_random_range, this excludes the upper bound. Sound uses the second seed in g_random_seeds. */
inline short random_short_from_seed(dword *seed, short lower, short upper)
{
	*seed = *seed * 0x19660d + 0x3c6ef35f;
	return lower + (short)(((upper - lower) * (*seed >> 16)) >> 16);
}

/* [110] A region name of zero selects every region. A permutation name of zero hides the selected regions. */
// @retail 0x2a26c0
void __stdcall hs_evaluate_object_select_region_variant(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		if (object_index != NONE)
			object_set_permutation_by_name(object_index, arguments[1], arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_set_region_permutation_signature = { _hs_type_void, 0, hs_evaluate_object_select_region_variant, NULL, 3, { _hs_type_object, _hs_type_string_id, _hs_type_string_id } };

/* [111] Looks up the region in the object's model before changing its damage state. */
// @retail 0x2a2710
void __stdcall hs_evaluate_region_state(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_named_region_state(arguments[0], arguments[1], *(short *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_set_region_state_signature = { _hs_type_void, 0, hs_evaluate_region_state, NULL, 3, { _hs_type_object, _hs_type_string_id, _hs_type_model_state } };

/* [112, 113] These tests use an angle in degrees and succeed if any listed unit faces the object or flag. */
// @retail 0x2a2760
void __stdcall hs_units_can_see_object(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = object_list_can_see_object(arguments[0], arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_can_see_object_signature = { _hs_type_boolean, 0, hs_units_can_see_object, NULL, 3, { _hs_type_object_list, _hs_type_object, _hs_type_real } };

// @retail 0x2a27c0
void __stdcall hs_units_can_see_flag(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = object_list_can_see_flag(arguments[0], *(short *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_can_see_flag_signature = { _hs_type_boolean, 0, hs_units_can_see_flag, NULL, 3, { _hs_type_object_list, _hs_type_cutscene_flag, _hs_type_real } };

/* [114, 115] Both queries return the distance to the nearest list member, or -1 if there is no valid pair. */
// @retail 0x2a2820
void __stdcall hs_evaluate_object_distance(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_return_real(thread_index, objects_distance_to_object(arguments[0], arguments[1]));
}

extern s_hs_builtin_signature const g_hs_object_distance_signature = { _hs_type_real, 0, hs_evaluate_object_distance, NULL, 2, { _hs_type_object_list, _hs_type_object } };

// @retail 0x2a2870
void __stdcall hs_evaluate_flag_distance(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_return_real(thread_index, objects_distance_to_flag(arguments[0], *(short *)&arguments[1]));
}

extern s_hs_builtin_signature const g_hs_flag_distance_signature = { _hs_type_real, 0, hs_evaluate_flag_distance, NULL, 2, { _hs_type_object_list, _hs_type_cutscene_flag } };

/* [117, 118] A point selects a cluster's predicted resources without bitmaps.
   A shader request includes bitmaps. */
// @retail 0x2a28c0
void __stdcall hs_evaluate_cluster_resources(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		cluster_request_resources_at_point(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cluster_resources_signature = { _hs_type_void, 0, hs_evaluate_cluster_resources, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };

// @retail 0x2a2910
void __stdcall hs_evaluate_shader_resources(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long definition_index = arguments[0];
		if (definition_index != NONE)
			predicted_resources_request((s_predicted_resource_block const *)(g_tag_instances[definition_index & 0xffff].bytes + 0x2c), 0);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_shader_resources_signature = { _hs_type_void, 0, hs_evaluate_shader_resources, NULL, 1, { _hs_type_shader } };

struct s_bitmap_data;
struct D3DTexture;

D3DTexture *texture_cache_bitmap_get_texture(s_bitmap_data *bitmap, dword flags, real bias);
struct D3DTexture;
D3DTexture *texture_cache_bitmap_fetch_texture(s_bitmap_data *bitmap, dword flags, real bias);

/* Each 0x74-byte entry in a bitmap tag has the layout of s_bitmap_data. */
struct s_hs_bitmap_cache_view
{
	byte unknown00[0xe];
	word flags;
	byte unknown10[0x28 - 0x10];
	long block_indices[3];
	byte unknown34[0x50 - 0x34];
	void *texture;
	byte unknown54[0x70 - 0x54];
	long frame_index;
};

struct s_hs_bitmap_group_view
{
	byte unknown00[0x44];
	long bitmap_count;
	s_hs_bitmap_cache_view *bitmaps;
};

extern long g_texture_cache_frame_index;

/* Requests missing textures even for images marked for a later frame.
   An image with a texture skips the check only if its frame is still ahead. */
// @retail 0x2a04f0
void texture_cache_request_bitmap_group(long bitmap_index)
{
	if (bitmap_index != NONE)
	{
		s_hs_bitmap_group_view *group = (s_hs_bitmap_group_view *)g_tag_instances[bitmap_index & 0xffff].bytes;
		for (long i = 0; i < group->bitmap_count; i++)
		{
			s_hs_bitmap_cache_view *bitmap = &group->bitmaps[i];
			if (bitmap->frame_index <= g_texture_cache_frame_index || !bitmap->texture)
			{
				_mm_prefetch((char const *)&bitmap->flags, _MM_HINT_T0);
				_mm_prefetch((char const *)&bitmap->block_indices[0], _MM_HINT_T0);
				_mm_prefetch((char const *)&bitmap->block_indices[1], _MM_HINT_T0);
				_mm_prefetch((char const *)&bitmap->block_indices[2], _MM_HINT_T0);
				_mm_prefetch((char const *)bitmap->texture, _MM_HINT_T0);
				if (!texture_cache_bitmap_get_texture((s_bitmap_data *)bitmap, 2, 0.0f))
					texture_cache_bitmap_fetch_texture((s_bitmap_data *)bitmap, 2, 0.0f);
			}
		}
	}
}

/* [119] A single bitmap tag can request textures for several images. */
// @retail 0x2a2970
void __stdcall hs_evaluate_bitmap_resources(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		texture_cache_request_bitmap_group(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bitmap_resources_signature = { _hs_type_void, 0, hs_evaluate_bitmap_resources, NULL, 1, { _hs_type_bitmap } };

/* [123] Returns the current game engine's list of objective objects. */
// @retail 0x2a29b0
void __stdcall hs_evaluate_objective_list(short function_index, long thread_index, bool initialize)
{
	hs_thread_return_value(thread_index, game_engine_get_objective_list());
}

extern s_hs_builtin_signature const g_hs_objective_list_signature = { _hs_type_object_list, 0, hs_evaluate_objective_list, NULL, 0 };

/* [124, 125] Script random numbers use the first, deterministic seed in g_random_seeds.
   For increasing bounds the integer range excludes the upper bound and the real range includes it. */
// @retail 0x2a29d0
void __stdcall hs_evaluate_random_short(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = random_short_from_seed(&g_random_seeds->deterministic_seed, *(short *)&arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_random_short_signature = { _hs_type_short_integer, 0, hs_evaluate_random_short, NULL, 2, { _hs_type_short_integer, _hs_type_short_integer } };

/* The calculation is the same as random_real_between with the deterministic seed. */
inline real real_random_range(real lower, real upper)
{
	dword *seed = &g_random_seeds->deterministic_seed;
	*seed = *seed * 0x19660d + 0x3c6ef35f;
	return lower + (upper - lower) * ((real)(*seed >> 16) * (1.0f / 65535.0f));
}

// @retail 0x2a2a50
void __stdcall hs_evaluate_random_real(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = real_random_range(*(real *)&arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_random_real_signature = { _hs_type_real, 0, hs_evaluate_random_real, NULL, 2, { _hs_type_real, _hs_type_real } };

/* [126, 127] The reset restores gravity and both densities and clears the medium velocity.
   The scale always multiplies the default gravity, so repeated calls do not compound. */
// @retail 0x2a2ad0
void __stdcall hs_evaluate_physics_reset(short function_index, long thread_index, bool initialize)
{
	s_physics_globals *globals = g_physics_globals;
	globals->gravity = 4.1712594f;
	globals->water_density = 1.0f;
	globals->air_density = 0.0011f;
	globals->ground_adhesion_resume_time = 0;
	globals->vector = *g_real_math_zero_vector3d;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_physics_reset_signature = { _hs_type_void, 0, hs_evaluate_physics_reset, NULL, 0 };

// @retail 0x2a2b30
void __stdcall hs_evaluate_gravity_scale(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_physics_globals->gravity = *(real *)&arguments[0] * 4.1712594f;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_gravity_scale_signature = { _hs_type_void, 0, hs_evaluate_gravity_scale, NULL, 1, { _hs_type_real } };

inline void physics_set_medium_velocity(real i, real j, real k)
{
	s_physics_globals *globals = g_physics_globals;
	globals->vector.i = i;
	globals->vector.j = j;
	globals->vector.k = k;
}

/* [128] The three components give the velocity of the surrounding medium. */
// @retail 0x2a2b80
void __stdcall hs_evaluate_physics_velocity(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		physics_set_medium_velocity(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_medium_velocity_signature = { _hs_type_void, 0, hs_evaluate_physics_velocity, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };

/* [129] Suspends ground adhesion for up to five seconds, measured from the current game tick. */
// @retail 0x2a2be0
void __stdcall hs_evaluate_physics_timeout(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real seconds = *(real *)&arguments[0];
		seconds = PIN(seconds, 0.0f, 5.0f);
		s_game_time_globals *game_time = g_game_time_globals;
		long game_time_now = game_time->game_time;
		g_physics_globals->ground_adhesion_resume_time = real_to_long(game_time->ticks_per_second * seconds) + game_time_now;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_physics_timeout_signature = { _hs_type_void, 0, hs_evaluate_physics_timeout, NULL, 1, { _hs_type_real } };

/* [136, 137] Restoring all surfaces also sets the switch that lets them break again. */
// @retail 0x2a2c70
void __stdcall hs_surfaces_enable_breaking(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*g_breakable_surface_state = *(byte *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_surface_breaking_signature = { _hs_type_void, 0, hs_surfaces_enable_breaking, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a2cb0
void __stdcall hs_surfaces_restore_all(short function_index, long thread_index, bool initialize)
{
	memset(g_breakable_surface_state, 0xff, 0x4201);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_restore_surfaces_signature = { _hs_type_void, 0, hs_surfaces_restore_all, NULL, 0 };

bool recorded_animation_start(long unit_index, short recording_index, long flags);

/* [138-140] A unit can play one recording at a time.
   Flag 8 requests deletion at the end unless the unit is tied to a player.
   Flag 0x10 fixes a vehicle in place at the end. The volatile reads match the original's code. */
// @retail 0x2a2ce0
void __stdcall hs_unit_play_recording(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long volatile *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = recorded_animation_start(arguments[0], (word)arguments[1], 0);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_play_recording_signature = { _hs_type_boolean, 0, hs_unit_play_recording, NULL, 2, { _hs_type_unit, _hs_type_cutscene_recording } };

// @retail 0x2a2d40
void __stdcall hs_unit_play_then_delete(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long volatile *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = recorded_animation_start(arguments[0], (word)arguments[1], 8);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_recording_delete_unit_signature = { _hs_type_boolean, 0, hs_unit_play_then_delete, NULL, 2, { _hs_type_unit, _hs_type_cutscene_recording } };

// @retail 0x2a2da0
void __stdcall hs_vehicle_play_then_freeze(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long volatile *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = recorded_animation_start(arguments[0], (word)arguments[1], 0x10);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_recording_freeze_vehicle_signature = { _hs_type_boolean, 0, hs_vehicle_play_then_freeze, NULL, 2, { _hs_type_vehicle, _hs_type_cutscene_recording } };

/* [141] Marks playback as finished so the next update can apply the end flags and release the recording. */
// @retail 0x2a2e00
void __stdcall hs_unit_stop_recording(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		s_recorded_animation *animation = recorded_animation_find(NULL, object_index);
		if (animation)
			animation->flags |= 3;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_stop_recording_signature = { _hs_type_void, 0, hs_unit_stop_recording, NULL, 1, { _hs_type_unit } };

/* [142] Returns the recording's remaining time in frames at 30 per second, or zero without a recording. */
// @retail 0x2a2e50
void __stdcall hs_evaluate_recording_frames(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = (short)recorded_animation_get_frames(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_recording_frames_left_signature = { _hs_type_short_integer, 0, hs_evaluate_recording_frames, NULL, 1, { _hs_type_unit } };

/* [143] Returns the new light rendering setting to the script. */
// @retail 0x2a2ea0
void __stdcall hs_lights_set_enabled(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool value = *(bool *)&arguments[0];
		g_light_globals->is_rendering_enabled = value;
		*(bool *)&result = value;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_set_lights_enabled_signature = { _hs_type_boolean, 0, hs_lights_set_enabled, NULL, 1, { _hs_type_boolean } };

void object_camera_set(long object_index, long string_handle, real seconds);

/* [144, 145] The object camera follows a named marker or falls back to the first node.
   The field of view is in degrees from 10 to 160. Zero leaves it unchanged.
   Outside a cutscene the renderer clears the camera after the pass. */
// @retail 0x2a2f00
void __stdcall hs_evaluate_object_camera(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_camera_set(arguments[0], arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_set_object_camera_signature = { _hs_type_void, 0, hs_evaluate_object_camera, NULL, 3, { _hs_type_object, _hs_type_string_id, _hs_type_real } };

// @retail 0x2a2f50
void __stdcall hs_object_camera_clear(short function_index, long thread_index, bool initialize)
{
	memset(g_object_camera, 0, sizeof(g_object_camera));
	g_object_camera[0] = NONE;
	g_object_camera_replaces_view = false;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_clear_object_camera_signature = { _hs_type_void, 0, hs_object_camera_clear, NULL, 0 };

void object_shadow_marker_set(long key, long value, bool add, real x);

/* [146] Adds or removes a marker for finer shadows within the given radius.
   Up to 16 objects can have one marker each. */
// @retail 0x2a2f80
void __stdcall hs_shadow_marker_set(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_shadow_marker_set(arguments[1], arguments[2], *(bool *)&arguments[0], *(real *)&arguments[3]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_shadow_marker_signature = { _hs_type_void, 0, hs_shadow_marker_set, NULL, 4, { _hs_type_boolean, _hs_type_object, _hs_type_string_id, _hs_type_real } };

long scenery_get_animation_frames_left(long object_index);

bool scenery_animation_begin(long object_index, long animation_name, short frame, long other_object_index, bool a, bool b, long animation_graph_index);

/* [184-188] Scenery animations start at frame zero unless a frame is supplied.
   The relative forms play once or loop using another object as the reference. */
// @retail 0x2a2fd0
void __stdcall hs_scenery_play_animation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenery_animation_begin(arguments[0], arguments[2], 0, NONE, true, false, arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_play_animation_signature = { _hs_type_void, 0, hs_scenery_play_animation, NULL, 3, { _hs_type_scenery, _hs_type_animation_graph, _hs_type_string_id } };

// @retail 0x2a3020
void __stdcall hs_scenery_loop_animation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenery_animation_begin(arguments[0], arguments[2], 0, NONE, true, true, arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_loop_animation_signature = { _hs_type_void, 0, hs_scenery_loop_animation, NULL, 3, { _hs_type_scenery, _hs_type_animation_graph, _hs_type_string_id } };

// @retail 0x2a3070
void __stdcall hs_scenery_play_relative(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenery_animation_begin(arguments[0], arguments[2], 0, arguments[3], true, false, arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_play_relative_signature = { _hs_type_void, 0, hs_scenery_play_relative, NULL, 4, { _hs_type_scenery, _hs_type_animation_graph, _hs_type_string_id, _hs_type_object } };

// @retail 0x2a30c0
void __stdcall hs_scenery_loop_relative(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenery_animation_begin(arguments[0], arguments[2], 0, arguments[3], true, true, arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_loop_relative_signature = { _hs_type_void, 0, hs_scenery_loop_relative, NULL, 4, { _hs_type_scenery, _hs_type_animation_graph, _hs_type_string_id, _hs_type_object } };

// @retail 0x2a3110
void __stdcall hs_scenery_play_from_frame(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenery_animation_begin(arguments[0], arguments[2], *(short *)&arguments[3], NONE, true, false, arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_start_frame_signature = { _hs_type_void, 0, hs_scenery_play_from_frame, NULL, 4, { _hs_type_scenery, _hs_type_animation_graph, _hs_type_string_id, _hs_type_short_integer } };

void scenery_play_default_animation(long object_index);

/* [189, 190] Scripts can restore the default animation or read the frames left.
   The count reaches zero two frames before the end. */
// @retail 0x2a3170
void __stdcall hs_scenery_restore_default(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		scenery_play_default_animation(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_default_animation_signature = { _hs_type_void, 0, hs_scenery_restore_default, NULL, 1, { _hs_type_scenery } };

// @retail 0x2a31b0
void __stdcall hs_evaluate_scenery_frames_left(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = (short)scenery_get_animation_frames_left(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_scenery_frames_left_signature = { _hs_type_short_integer, 0, hs_evaluate_scenery_frames_left, NULL, 1, { _hs_type_scenery } };

void object_wake_with_parents(long object_index);
void hud_set_tutorial_message(short index);
void hud_start_timed_message(short index);
void hud_timer_start(short a, short b);
void hud_timer_set_paused(bool flag);

/* [192] Controls whether a living unit exports a value of 1. */
// @retail 0x2a3200
void __stdcall hs_unit_export_alive(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_set_alive_value_exported(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_export_alive_signature = { _hs_type_void, 0, hs_unit_export_alive, NULL, 2, { _hs_type_unit, _hs_type_boolean } };

/* [193] The boolean selects whether camouflage fades in or out.
   The fade takes the given seconds or one game tick, whichever is longer. */
// @retail 0x2a3250
void __stdcall hs_unit_fade_camouflage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_set_camouflage_over_time(arguments[0], *(bool *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_fade_camouflage_signature = { _hs_type_void, 0, hs_unit_fade_camouflage, NULL, 3, { _hs_type_unit, _hs_type_boolean, _hs_type_real } };

/* [194, 195] Parking and unparking play separate animations on the unit. */
// @retail 0x2a32a0
void __stdcall hs_unit_unpark(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_play_unparking_animation(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_unpark_signature = { _hs_type_void, 0, hs_unit_unpark, NULL, 1, { _hs_type_unit } };

// @retail 0x2a32e0
void __stdcall hs_unit_park(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_play_parking_animation(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_park_signature = { _hs_type_void, 0, hs_unit_park, NULL, 1, { _hs_type_unit } };

/* [196, 197] Bit 5 requests a normal kill and bit 6 suppresses the death reaction.
   Both wake the unit and its parents to process the request. */
// @retail 0x2a3320
void __stdcall hs_unit_request_kill(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0];
		if (unit_index != NONE)
		{
			s_object *unit = (s_object *)object_get(unit_index);
			word *flags = &unit->vitality_status;
			SET_FLAG(*flags, 5, true);
			object_wake_with_parents(unit_index);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_request_kill_signature = { _hs_type_void, 0, hs_unit_request_kill, NULL, 1, { _hs_type_unit } };

// @retail 0x2a3390
void __stdcall hs_unit_kill_without_reaction(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0];
		if (unit_index != NONE)
		{
			s_object *unit = (s_object *)object_get(unit_index);
			word *flags = &unit->vitality_status;
			SET_FLAG(*flags, 6, true);
			object_wake_with_parents(unit_index);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_reactionless_kill_signature = { _hs_type_void, 0, hs_unit_kill_without_reaction, NULL, 1, { _hs_type_unit } };

/* [198] Only a living unit performing the surprise action passes this test. */
// @retail 0x2a3400
void __stdcall hs_unit_is_surprised(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = unit_is_surprised(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_is_surprised_signature = { _hs_type_boolean, 0, hs_unit_is_surprised, NULL, 1, { _hs_type_unit } };

/* [199] Converts the remaining seconds to ticks at 30 per second, then subtracts two ticks.
   It clamps negative counts to zero before narrowing the result to a signed 16-bit value. */
// @retail 0x2a3450
void __stdcall hs_evaluate_unit_animation_time(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long ticks = real_to_long(unit_scripted_animation_get_time_left(arguments[0]) * 30.0f);
		ticks = (ticks - 2 > 0) ? ticks - 2 : 0;
		*(short *)&result = (short)ticks;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_animation_time_signature = { _hs_type_short_integer, 0, hs_evaluate_unit_animation_time, NULL, 1, { _hs_type_unit } };

void unit_end_scripted_animation(long unit_index, long field_7c);

/* [200] Ending a scripted animation restores the unit's model graph and weapon idle states. */
// @retail 0x2a34d0
void __stdcall hs_unit_stop_animation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_end_scripted_animation(arguments[0], 0x7000101);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_stop_animation_signature = { _hs_type_void, 0, hs_unit_stop_animation, NULL, 1, { _hs_type_unit } };

bool unit_start_scripted_animation(long unit_index, long animation_graph_index, long animation_name, bool flag, long object_index, bool b);

/* [201-204] The boolean controls interpolation for both single and looping playback.
   The relative forms also take the object that supplies the reference pose. */
// @retail 0x2a3520
void __stdcall hs_unit_play_animation(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long name = arguments[2];
		long graph = arguments[1];
		bool interpolate = *(bool *)&arguments[3];
		long unit_index = arguments[0];
		*(bool *)&result = unit_start_scripted_animation(unit_index, graph, name, interpolate, NONE, false);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_play_animation_signature = { _hs_type_boolean, 0, hs_unit_play_animation, NULL, 4, { _hs_type_unit, _hs_type_animation_graph, _hs_type_string_id, _hs_type_boolean } };

// @retail 0x2a3590
void __stdcall hs_unit_loop_animation(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long name = arguments[2];
		long graph = arguments[1];
		bool interpolate = *(bool *)&arguments[3];
		long unit_index = arguments[0];
		*(bool *)&result = unit_start_scripted_animation(unit_index, graph, name, interpolate, NONE, true);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_loop_animation_signature = { _hs_type_boolean, 0, hs_unit_loop_animation, NULL, 4, { _hs_type_unit, _hs_type_animation_graph, _hs_type_string_id, _hs_type_boolean } };

// @retail 0x2a3600
void __stdcall hs_unit_play_relative(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[4];
		bool interpolate = *(bool *)&arguments[3];
		long animation_name = arguments[2];
		long graph_index = arguments[1];
		long unit = arguments[0];
		*(bool *)&result = unit_start_scripted_animation(unit, graph_index, animation_name, interpolate, object_index, false);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_play_relative_signature = { _hs_type_boolean, 0, hs_unit_play_relative, NULL, 5, { _hs_type_unit, _hs_type_animation_graph, _hs_type_string_id, _hs_type_boolean, _hs_type_object } };

// @retail 0x2a3670
void __stdcall hs_unit_loop_relative(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[4];
		bool interpolate = *(bool *)&arguments[3];
		long animation_name = arguments[2];
		long graph_index = arguments[1];
		long unit = arguments[0];
		*(bool *)&result = unit_start_scripted_animation(unit, graph_index, animation_name, interpolate, object_index, true);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_loop_relative_signature = { _hs_type_boolean, 0, hs_unit_loop_relative, NULL, 5, { _hs_type_unit, _hs_type_animation_graph, _hs_type_string_id, _hs_type_boolean, _hs_type_object } };

bool unit_list_play_scripted_animation(long list_index, long animation_graph_index, long animation_name, bool flag);

/* [205] Ignores objects that are not units. After the first failure no further units start the animation. */
// @retail 0x2a36e0
void __stdcall hs_units_play_animation(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = unit_list_play_scripted_animation(arguments[0], arguments[1], arguments[2], *(bool *)&arguments[3]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_units_play_animation_signature = { _hs_type_boolean, 0, hs_units_play_animation, NULL, 4, { _hs_type_object_list, _hs_type_animation_graph, _hs_type_string_id, _hs_type_boolean } };

bool unit_start_scripted_animation_at_frame(long unit_index, long animation_graph_index, long animation_name, bool flag, short value);

/* [206, 207] The starting frame counts from zero at 30 frames per second.
   The playback test checks the unit's current animation state. */
// @retail 0x2a3740
void __stdcall hs_unit_play_from_frame(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = unit_start_scripted_animation_at_frame(arguments[0], arguments[1], arguments[2], *(bool *)&arguments[3], *(short *)&arguments[4]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_start_frame_signature = { _hs_type_boolean, 0, hs_unit_play_from_frame, NULL, 5, { _hs_type_unit, _hs_type_animation_graph, _hs_type_string_id, _hs_type_boolean, _hs_type_short_integer } };

// @retail 0x2a37a0
void __stdcall hs_unit_is_playing_animation(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = unit_is_playing_scripted_animation(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_animation_playing_signature = { _hs_type_boolean, 0, hs_unit_is_playing_animation, NULL, 1, { _hs_type_unit } };

/* [208, 209] These switches hold the final animation pose and filter sound curves.
   A cutscene turns both on at the start and off at the end. */
// @retail 0x2a37f0
void __stdcall hs_animation_hold_final_pose(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		((s_object_globals_view *)g_object_globals)->holds_final_pose = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_animation_hold_end_signature = { _hs_type_void, 0, hs_animation_hold_final_pose, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a3840
void __stdcall hs_filter_sound_curves(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		((s_object_globals_view *)g_object_globals)->filters_sound_curves = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_curve_filter_signature = { _hs_type_void, 0, hs_filter_sound_curves, NULL, 1, { _hs_type_boolean } };

/* [210] Setting bit 1 keeps the unit's controls from being reset each tick. */
// @retail 0x2a3890
void __stdcall hs_unit_set_active(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0];
		if (unit_index != NONE)
		{
			s_unit *unit = (s_unit *)object_get(unit_index);
			dword *flags = &unit->unit_flags;
			SET_FLAG(*flags, 1, *(bool *)&arguments[1]);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_set_active_signature = { _hs_type_void, 0, hs_unit_set_active, NULL, 2, { _hs_type_unit, _hs_type_boolean } };

inline short unit_get_value_138(long unit_index)
{
	s_unit *unit = (s_unit *)object_try_get(unit_index, 3);
	short result = NONE;
	if (unit)
		result = unit->team_index;
	return result;
}

/* [211] Returns the team index, or NONE if the object is missing or is not a unit. */
// @retail 0x2a3910
void __stdcall hs_evaluate_unit_team(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = unit_get_value_138(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_team_signature = { _hs_type_short_integer, 0, hs_evaluate_unit_team, NULL, 1, { _hs_type_unit } };

inline bool unit_test_flag12(long unit_index)
{
	bool result = true;
	if (unit_index != NONE)
		result = TEST_FIELD_BIT(((s_unit *)object_get(unit_index))->unit_flag12);
	return result;
}

/* [212] Disables a biped's turning animation while it stands still. */
// @retail 0x2a3970
void __stdcall hs_unit_disable_stationary_turn(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		biped_set_stationary_turn_disabled(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_stationary_turn_signature = { _hs_type_void, 0, hs_unit_disable_stationary_turn, NULL, 2, { _hs_type_unit, _hs_type_boolean } };

/* [213, 214] Bit 12 blocks player entry. The query also reports entry blocked for a missing vehicle. */
// @retail 0x2a39c0
void __stdcall hs_vehicle_allow_player_entry(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		vehicle_set_player_entry_allowed(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_player_entry_signature = { _hs_type_void, 0, hs_vehicle_allow_player_entry, NULL, 2, { _hs_type_unit, _hs_type_boolean } };

// @retail 0x2a3a10
void __stdcall hs_vehicle_is_entry_blocked(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = unit_test_flag12(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_entry_blocked_signature = { _hs_type_boolean, 0, hs_vehicle_is_entry_blocked, NULL, 1, { _hs_type_unit } };

inline bool unit_has_index_1fc(long unit_index)
{
	bool result = false;
	if (unit_index != NONE && ((s_unit *)object_get(unit_index))->parent_seat_index != NONE)
		result = true;
	return result;
}

/* [215] In a campaign the restriction blocks damage from teams other
   than the players' team. Damage without an owner still counts. */
// @retail 0x2a3a80
void __stdcall hs_unit_restrict_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_set_only_hurt_by_player_team(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_restrict_damage_signature = { _hs_type_void, 0, hs_unit_restrict_damage, NULL, 2, { _hs_type_unit, _hs_type_boolean } };

void unit_animation_channel_blend_set(long object_index, short channel, real value, real time);

/* [216] A seated unit first requests an exit. Only a unit without a parent
   can then request the first free, compatible seat with the given label. */
// @retail 0x2a3ad0
void __stdcall hs_unit_enter_seat(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_enter_seat_with_label(arguments[0], arguments[1], arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_enter_seat_signature = { _hs_type_void, 0, hs_unit_enter_seat, NULL, 3, { _hs_type_unit, _hs_type_vehicle, _hs_type_string_id } };

/* [217] Any seat with the label enables boarding. The current seat determines which seat the unit boards. */
// @retail 0x2a3b20
void __stdcall hs_unit_board_next_seat(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_board_seat_of_current_vehicle(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_boarding_request_signature = { _hs_type_void, 0, hs_unit_board_next_seat, NULL, 2, { _hs_type_unit, _hs_type_string_id } };

/* [218-220] Selecting a channel by index or name blends to full weight in one second.
   A custom blend takes a weight and a duration in ticks at 30 per second. */
// @retail 0x2a3b70
void __stdcall hs_unit_select_channel(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		if (arguments[0] != NONE)
			unit_animation_channel_blend_set(arguments[0], *(short *)&arguments[1], 1.0f, 1.0f);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_indexed_channel_signature = { _hs_type_void, 0, hs_unit_select_channel, NULL, 2, { _hs_type_unit, _hs_type_short_integer } };

// @retail 0x2a3bd0
void __stdcall hs_unit_select_named_channel(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_blend_channel_if_present(arguments[0], arguments[1], 1.0f, 1.0f);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_named_channel_signature = { _hs_type_void, 0, hs_unit_select_named_channel, NULL, 2, { _hs_type_unit, _hs_type_string_id } };

// @retail 0x2a3c30
void __stdcall hs_unit_blend_named_channel(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_blend_channel_if_present(arguments[0], arguments[1], *(real *)&arguments[2], (real)*(short *)&arguments[3] * (1.0f / 30.0f));
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_blend_channel_signature = { _hs_type_void, 0, hs_unit_blend_named_channel, NULL, 4, { _hs_type_unit, _hs_type_string_id, _hs_type_real, _hs_type_short_integer } };

/* [221] A unit needs both eye nodes to follow the first local player's camera. */
// @retail 0x2a3ca0
void __stdcall hs_unit_follow_player_gaze(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_eyes_set_follow_player(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_follow_gaze_signature = { _hs_type_void, 0, hs_unit_follow_player_gaze, NULL, 2, { _hs_type_unit, _hs_type_boolean } };

/* [222-224] A parent seat index means the unit is seated.
   The vehicle tests accept a single unit or a list, and a label of NONE matches any seat. */
// @retail 0x2a3ce0
void __stdcall hs_unit_is_seated(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = unit_has_index_1fc(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_is_seated_signature = { _hs_type_boolean, 0, hs_unit_is_seated, NULL, 1, { _hs_type_unit } };

// @retail 0x2a3d50
void __stdcall hs_seat_has_listed_unit(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = vehicle_seat_has_unit_from_list(arguments[0], arguments[1], arguments[2]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_seat_list_test_signature = { _hs_type_boolean, 0, hs_seat_has_listed_unit, NULL, 3, { _hs_type_vehicle, _hs_type_string_id, _hs_type_object_list } };

// @retail 0x2a3db0
void __stdcall hs_unit_is_in_seat(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = unit_is_in_vehicle_seat(arguments[0], arguments[1], arguments[2]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_seat_has_unit_signature = { _hs_type_boolean, 0, hs_unit_is_in_seat, NULL, 3, { _hs_type_vehicle, _hs_type_string_id, _hs_type_unit } };

/* [225] Bit 17 selects the unit's alternate camera. */
// @retail 0x2a3e10
void __stdcall hs_unit_set_alternate_camera(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_unit *unit = (s_unit *)object_try_get(arguments[0], 3);
		if (unit)
			SET_FLAG(unit->unit_flags, 17, *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_alternate_camera_signature = { _hs_type_void, 0, hs_unit_set_alternate_camera, NULL, 2, { _hs_type_unit, _hs_type_boolean } };

/* [226, 227] Mode 0 requests a normal exit and mode 3 a quick dismount. Modes 1 and 2 request
   ejection. Mode 2 also requests death after an animated ejection. */
// @retail 0x2a3e90
void __stdcall hs_unit_request_exit(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0];

		if (unit_index != NONE)
		{
			s_object *unit = (s_object *)object_get(unit_index);

			if (unit->parent_index != NONE && ((s_unit *)unit)->parent_seat_index != NONE)
				unit_request_by_type(unit_index, 0x1d);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_request_exit_signature = { _hs_type_void, 0, hs_unit_request_exit, NULL, 1, { _hs_type_unit } };

// @retail 0x2a3f10
void __stdcall hs_unit_exit_by_mode(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_leave_seat_by_mode(arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_exit_mode_signature = { _hs_type_void, 0, hs_unit_exit_by_mode, NULL, 2, { _hs_type_unit, _hs_type_short_integer } };

void object_set_vitality_limits(long object_index, real *body_vitality, real *shield_vitality);

/* [228, 229] Sets maximum body and shield vitality for a unit or an object list. Dead objects stay dead. */
// @retail 0x2a3f60
void __stdcall hs_unit_set_health_limits(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real shield_vitality = *(real *)&arguments[2];
		real body_vitality = *(real *)&arguments[1];
		long unit_index = arguments[0];
		if (unit_index != NONE && !TEST_FIELD_BIT(((s_object *)object_get(unit_index))->is_body_depleted))
			object_set_vitality_limits(unit_index, &body_vitality, &shield_vitality);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_health_limits_signature = { _hs_type_void, 0, hs_unit_set_health_limits, NULL, 3, { _hs_type_unit, _hs_type_real, _hs_type_real } };

// @retail 0x2a3ff0
void __stdcall hs_objects_set_health_limits(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_list_set_health_limits(arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objects_health_limits_signature = { _hs_type_void, 0, hs_objects_set_health_limits, NULL, 3, { _hs_type_object_list, _hs_type_real, _hs_type_real } };

void object_set_health_and_shield(long object_index, real body_vitality, real shield_vitality);
void object_list_set_health_and_shield(long list_index, real body_vitality, real shield_vitality);

/* [230, 231] The amounts use the same units as the maximums.
   The game stores them as fractions and treats a drop to zero health as death. */
// @retail 0x2a4040
void __stdcall hs_unit_set_vitality(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_set_health_and_shield(arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_set_vitality_signature = { _hs_type_void, 0, hs_unit_set_vitality, NULL, 3, { _hs_type_unit, _hs_type_real, _hs_type_real } };

// @retail 0x2a4090
void __stdcall hs_objects_set_vitality(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_list_set_health_and_shield(arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objects_set_vitality_signature = { _hs_type_void, 0, hs_objects_set_vitality, NULL, 3, { _hs_type_object_list, _hs_type_real, _hs_type_real } };

/* [232, 233] The seat mapping selects which seats to fill or empty.
   The result counts accepted entry or exit requests. */
// @retail 0x2a40e0
void __stdcall hs_vehicle_load_units(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = vehicle_load_units_from_list(arguments[0], arguments[1], arguments[2]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_load_units_signature = { _hs_type_short_integer, 0, hs_vehicle_load_units, NULL, 3, { _hs_type_object, _hs_type_unit_seat_mapping, _hs_type_object_list } };

// @retail 0x2a4140
void __stdcall hs_vehicle_unload_units(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = vehicle_unload_riders(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_unload_units_signature = { _hs_type_short_integer, 0, hs_vehicle_unload_units, NULL, 2, { _hs_type_object, _hs_type_unit_seat_mapping } };

/* [234] Stores the requested animation mode by name in the unit's animation control block. */
// @retail 0x2a41a0
void __stdcall hs_unit_set_animation_mode(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0];
		if (unit_index != NONE)
		{
			s_unit *unit = (s_unit *)object_get(unit_index);
			*(long *)((byte *)unit + unit->animation_control_block_offset + 0x2c) = arguments[1];
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_animation_mode_signature = { _hs_type_void, 0, hs_unit_set_animation_mode, NULL, 2, { _hs_type_unit, _hs_type_string_id } };

inline long unit_get_index_248(long unit_index)
{
	s_unit *unit = (s_unit *)object_try_get(unit_index, 3);
	long result = NONE;
	if (unit)
		result = unit->vehicle_driver_index;
	return result;
}

/* [235] Sends the melee request to the first local player's unit. */
// @retail 0x2a4210
void __stdcall hs_player_force_melee(short function_index, long thread_index, bool initialize)
{
	local_player_force_melee();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_player_force_melee_signature = { _hs_type_void, 0, hs_player_force_melee, NULL, 0 };

long object_list_new_from_riders(long object_index);

/* [236-238] The list includes direct riders only.
   The driver and gunner queries each return a unit or NONE. */
// @retail 0x2a4230
void __stdcall hs_evaluate_vehicle_riders(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, object_list_new_from_riders(arguments[0]));
}

extern s_hs_builtin_signature const g_hs_vehicle_riders_signature = { _hs_type_object_list, 0, hs_evaluate_vehicle_riders, NULL, 1, { _hs_type_unit } };

// @retail 0x2a4270
void __stdcall hs_evaluate_vehicle_driver(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, unit_get_index_248(arguments[0]));
}

extern s_hs_builtin_signature const g_hs_vehicle_driver_signature = { _hs_type_unit, 0, hs_evaluate_vehicle_driver, NULL, 1, { _hs_type_unit } };

inline long unit_get_index_24c(long unit_index)
{
	s_unit *unit = (s_unit *)object_try_get(unit_index, 3);
	long result = NONE;
	if (unit)
		result = unit->vehicle_gunner_index;
	return result;
}

// @retail 0x2a42c0
void __stdcall hs_evaluate_vehicle_gunner(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, unit_get_index_24c(arguments[0]));
}

extern s_hs_builtin_signature const g_hs_vehicle_gunner_signature = { _hs_type_unit, 0, hs_evaluate_vehicle_gunner, NULL, 1, { _hs_type_unit } };

inline short unit_get_count_23e(long unit_index)
{
	s_unit *unit = (s_unit *)object_try_get(unit_index, 3);
	short result = 0;
	if (unit)
		result = unit->throwable_count[0] + unit->throwable_count[1];
	return result;
}

/* [241] Adds the counts of both grenade types and returns zero for a missing unit. */
// @retail 0x2a4310
void __stdcall hs_evaluate_grenade_count(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = unit_get_count_23e(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_grenade_count_signature = { _hs_type_short_integer, 0, hs_evaluate_grenade_count, NULL, 1, { _hs_type_unit } };

/* [243] Tests the weapons in hand. Entry 242 checks all four inventory slots. */
// @retail 0x2a43e0
void __stdcall hs_unit_has_weapon_equipped(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = unit_is_holding_weapon_type(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_weapon_equipped_signature = { _hs_type_boolean, 0, hs_unit_has_weapon_equipped, NULL, 2, { _hs_type_unit, _hs_type_object_definition } };

/* [244, 245] These blend toward the second or first aiming
   animation over the supplied number of ticks at 30 per second. */
// @retail 0x2a4440
void __stdcall hs_unit_use_second_aim(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_aim_blend_to_second_screen(arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_second_aim_signature = { _hs_type_void, 0, hs_unit_use_second_aim, NULL, 2, { _hs_type_unit, _hs_type_short_integer } };

// @retail 0x2a4490
void __stdcall hs_unit_use_first_aim(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_aim_blend_to_first_screen(arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_first_aim_signature = { _hs_type_void, 0, hs_unit_use_first_aim, NULL, 2, { _hs_type_unit, _hs_type_short_integer } };

/* [247] Marks units so weapons and grenades disappear when dropped. The script cannot undo the mark here. */
// @retail 0x2a44e0
void __stdcall hs_units_delete_dropped_items(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_list_set_delete_dropped_items(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_units_delete_drops_signature = { _hs_type_void, 0, hs_units_delete_dropped_items, NULL, 1, { _hs_type_object_list } };

/* [248] Suppressing hit reactions also prevents damage from pushing the listed units. */
// @retail 0x2a4520
void __stdcall hs_units_disable_hit_reactions(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_list_set_hit_reactions_disabled(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_units_hit_reactions_signature = { _hs_type_void, 0, hs_units_disable_hit_reactions, NULL, 2, { _hs_type_object_list, _hs_type_boolean } };

/* [249] Setting or clearing bit 20 zeroes the unit's velocity. A biped also stops counting as airborne. */
// @retail 0x2a4570
void __stdcall hs_unit_set_motion_stopped(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_set_motion_stopped(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_stop_motion_signature = { _hs_type_void, 0, hs_unit_set_motion_stopped, NULL, 2, { _hs_type_unit, _hs_type_boolean } };

void weapon_trigger_set_forced_down(long weapon_index, long trigger_index, bool flag);
void unit_apply_starting_profile(long unit_index, short starting_profile_index, bool a, bool b);

/* [250] The first boolean requests a reset of weapons, vitality and
   grenades before applying the profile. The second goes to weapon creation. */
// @retail 0x2a45c0
void __stdcall hs_unit_apply_starting_profile(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_apply_starting_profile(arguments[0], *(short *)&arguments[1], *(bool *)&arguments[2], *(bool *)&arguments[3]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_unit_starting_profile_signature = { _hs_type_void, 0, hs_unit_apply_starting_profile, NULL, 4, { _hs_type_unit, _hs_type_starting_profile, _hs_type_boolean, _hs_type_boolean } };

/* [251, 252] A script can hold down one weapon trigger by index.
   The weapon output switch applies globally. */
// @retail 0x2a4610
void __stdcall hs_weapon_force_trigger(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		weapon_trigger_set_forced_down(arguments[0], arguments[1], *(bool *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_weapon_force_trigger_signature = { _hs_type_void, 0, hs_weapon_force_trigger, NULL, 3, { _hs_type_weapon, _hs_type_long_integer, _hs_type_boolean } };

// @retail 0x2a4660
void __stdcall hs_weapon_enable_output(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		((s_object_globals_view *)g_object_globals)->weapon_output_disabled = !*(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_weapon_enable_output_signature = { _hs_type_void, 0, hs_weapon_enable_output, NULL, 1, { _hs_type_boolean } };

/* [253] Only machines accept the lock override in bit 4. */
// @retail 0x2a46b0
void __stdcall hs_machine_override_lock_output(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long device_index = arguments[0];
		if (device_index != NONE)
		{
			s_device *device = (s_device *)object_try_get(device_index, 0x80);
			if (device)
				SET_FLAG(device->device_flags, 4, *(bool *)&arguments[1]);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_machine_lock_override_signature = { _hs_type_void, 0, hs_machine_override_lock_output, NULL, 2, { _hs_type_device, _hs_type_boolean } };

/* Device fields use reversed names. The power query reads position and
   the position query reads power. Both return zero for a missing device. */
inline real device_get_power_or_zero(long device_index)
{
	real result = 0.0f;
	if (device_index != NONE)
		result = ((s_device *)object_get(device_index))->position;
	return result;
}

void device_switch_power(long device_index, real value);

/* [254, 255] Switching power changes the device immediately and requests the same value from its group. */
// @retail 0x2a4730
void __stdcall hs_device_change_power(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		device_switch_power(arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_device_change_power_signature = { _hs_type_void, 0, hs_device_change_power, NULL, 2, { _hs_type_device, _hs_type_real } };

// @retail 0x2a4780
void __stdcall hs_evaluate_device_power(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = device_get_power_or_zero(arguments[0]);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_device_get_power_signature = { _hs_type_real, 0, hs_evaluate_device_power, NULL, 1, { _hs_type_device } };

inline real device_get_position_or_zero(long device_index)
{
	real result = 0.0f;
	if (device_index != NONE)
		result = ((s_device *)object_get(device_index))->power;
	return result;
}

bool device_request_position(long device_index, real value);

/* [256-258] The request reports whether the position group changed.
   Setting a position immediately moves every device in the group. */
// @retail 0x2a47f0
void __stdcall hs_device_request_position(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = device_request_position(arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_device_request_position_signature = { _hs_type_boolean, 0, hs_device_request_position, NULL, 2, { _hs_type_device, _hs_type_real } };

// @retail 0x2a4850
void __stdcall hs_evaluate_device_position(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = device_get_position_or_zero(arguments[0]);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_device_get_position_signature = { _hs_type_real, 0, hs_evaluate_device_position, NULL, 1, { _hs_type_device } };

inline real device_group_get(long device_group_index)
{
	return ((s_device_group *)g_device_groups.groups->data)[device_group_index & 0xffff].value;
}

void device_snap_position(long device_index, real value);
// @retail 0x2a48c0
void __stdcall hs_device_snap_position(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		device_snap_position(arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_device_snap_position_signature = { _hs_type_void, 0, hs_device_snap_position, NULL, 2, { _hs_type_device, _hs_type_real } };

/* [259-261] Devices in a group share a target between 0 and 1.
   The request uses only the group and value, ignoring its device argument. */
// @retail 0x2a4910
void __stdcall hs_evaluate_device_group_value(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real result = device_group_get(arguments[0]);
		hs_thread_return_value(thread_index, *(long *)&result);
	}
}

extern s_hs_builtin_signature const g_hs_device_group_value_signature = { _hs_type_real, 0, hs_evaluate_device_group_value, NULL, 1, { _hs_type_device_group } };

// @retail 0x2a4970
void __stdcall hs_device_group_request_value(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = device_group_request_value(arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_device_group_request_signature = { _hs_type_boolean, 0, hs_device_group_request_value, NULL, 3, { _hs_type_device, _hs_type_device_group, _hs_type_real } };

void device_group_snap_value(long group_index, real value);
// @retail 0x2a49d0
void __stdcall hs_device_group_snap(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		device_group_snap_value(arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_device_group_snap_signature = { _hs_type_void, 0, hs_device_group_snap, NULL, 2, { _hs_type_device_group, _hs_type_real } };

/* [262-264] A door can operate from one side only. Automatic opening and closing have separate switches. */
// @retail 0x2a4a20
void __stdcall hs_machine_set_one_sided(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_device *device = (s_device *)object_try_get(arguments[0], 0x80);
		if (device)
			SET_FLAG(device->device_flags, 2, *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_machine_one_sided_signature = { _hs_type_void, 0, hs_machine_set_one_sided, NULL, 2, { _hs_type_device, _hs_type_boolean } };

// @retail 0x2a4aa0
void __stdcall hs_door_enable_auto_open(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		machine_door_set_automatic_opening(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_door_auto_open_signature = { _hs_type_void, 0, hs_door_enable_auto_open, NULL, 2, { _hs_type_device, _hs_type_boolean } };

// @retail 0x2a4af0
void __stdcall hs_door_enable_auto_close(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		machine_door_set_automatic_closing(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_door_auto_close_signature = { _hs_type_void, 0, hs_door_enable_auto_close, NULL, 2, { _hs_type_device, _hs_type_boolean } };

void device_group_set_single_change(long group_index, bool flag);

/* [265] Sets whether the group can change only once.
   This also clears the change history and wakes its devices. */
// @retail 0x2a4b40
void __stdcall hs_device_group_limit_changes(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		device_group_set_single_change(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_device_group_limit_signature = { _hs_type_void, 0, hs_device_group_limit_changes, NULL, 2, { _hs_type_device_group, _hs_type_boolean } };

/* [266, 267] A script can select a named position or power animation.
   The position channel also takes a blend time in seconds. */
// @retail 0x2a4b90
void __stdcall hs_device_select_position_animation(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = device_change_position_animation(arguments[0], arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_device_position_animation_signature = { _hs_type_boolean, 0, hs_device_select_position_animation, NULL, 3, { _hs_type_device, _hs_type_string_id, _hs_type_real } };

bool device_change_power_animation(long device_index, long name);

// @retail 0x2a4bf0
void __stdcall hs_device_select_power_animation(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = device_change_power_animation(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_device_power_animation_signature = { _hs_type_boolean, 0, hs_device_select_power_animation, NULL, 2, { _hs_type_device, _hs_type_string_id } };

void device_position_motion_start(long device_index, real a, real b, real c, real d, bool flag);

/* [268, 269] Both channels take a target, duration and times to speed up and slow down.
   Position can keep its current velocity. Each channel needs a selected animation. */
// @retail 0x2a4c50
void __stdcall hs_device_animate_position(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		device_position_motion_start(arguments[0], *(real *)&arguments[1], *(real *)&arguments[2], *(real *)&arguments[3], *(real *)&arguments[4], *(bool *)&arguments[5]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_device_animate_position_signature = { _hs_type_void, 0, hs_device_animate_position, NULL, 6, { _hs_type_device, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_boolean } };

void device_power_motion_start(long device_index, real a, real b, real c, real d);

// @retail 0x2a4cb0
void __stdcall hs_device_animate_power(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		device_power_motion_start(arguments[0], *(real *)&arguments[1], *(real *)&arguments[2], *(real *)&arguments[3], *(real *)&arguments[4]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_device_animate_power_signature = { _hs_type_void, 0, hs_device_animate_power, NULL, 5, { _hs_type_device, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };

/* [278-280] Scripts can suspend and resume AI,
   check whether it is running and separately allow grenade use. */
// @retail 0x2a4d00
void __stdcall hs_ai_set_enabled(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_ai_shared_state->enabled = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_set_enabled_signature = { _hs_type_void, 0, hs_ai_set_enabled, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a4d40
void __stdcall hs_ai_is_enabled(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = g_ai_shared_state->enabled;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_ai_is_enabled_signature = { _hs_type_boolean, 0, hs_ai_is_enabled, NULL, 0 };

// @retail 0x2a4d70
void __stdcall hs_ai_allow_grenades(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_ai_shared_state->grenades_enabled = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_allow_grenades_signature = { _hs_type_void, 0, hs_ai_allow_grenades, NULL, 1, { _hs_type_boolean } };

/* [281] The global AI permission for vocalizations is
   cleared at the start of a cutscene and restored at the end. */
// @retail 0x2a4dc0
void __stdcall hs_ai_allow_vocalizations(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_ai_shared_state->vocalizations_enabled = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_allow_vocalizations_signature = { _hs_type_void, 0, hs_ai_allow_vocalizations, NULL, 1, { _hs_type_boolean } };

bool game_allegiance_disband_team_alliance(short team_a, short team_b);

/* Both teams must be specified to disband an alliance. */
inline void allegiance_remove(short team_a, short team_b)
{
	if (team_a != NONE && team_b != NONE)
		game_allegiance_disband_team_alliance(team_a, team_b);
}

/* Only the first actor in the selection supplies a unit. An empty selection gives NONE. */
inline long ai_get_unit(long ai_index)
{
	long unit_index = NONE;
	if (ai_index != NONE)
	{
		s_ai_actor_iterator iterator;
		ai_actor_iterator_new(ai_index, &iterator);
		s_actor_datum *actor = ai_actor_iterator_next(&iterator);
		if (actor)
			unit_index = actor->unit_index;
	}
	return unit_index;
}

/* [284, 285] The same unit index serves as an object result or a unit result. */
// @retail 0x2a4e10
void __stdcall hs_evaluate_ai_unit(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, ai_get_unit(arguments[0]));
}

extern s_hs_builtin_signature const g_hs_ai_get_object_signature = { _hs_type_object, 0, hs_evaluate_ai_unit, NULL, 1, { _hs_type_ai } };
extern s_hs_builtin_signature const g_hs_ai_get_unit_signature = { _hs_type_unit, 0, hs_evaluate_ai_unit, NULL, 1, { _hs_type_ai } };
void ai_attach_unit_to_squad(long unit_index, long squad_index);
void ai_attach_list_to_squad(long list_index, long squad_index);

/* [286-289] Attaching a unit gives it an actor in the selected squad.
   Detaching releases the actor. Both operations also accept a list. */
// @retail 0x2a4e80
void __stdcall hs_ai_attach_unit(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_attach_unit_to_squad(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_attach_unit_signature = { _hs_type_void, 0, hs_ai_attach_unit, NULL, 2, { _hs_type_unit, _hs_type_ai } };

// @retail 0x2a4ed0
void __stdcall hs_ai_attach_list(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_attach_list_to_squad(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_attach_list_signature = { _hs_type_void, 0, hs_ai_attach_list, NULL, 2, { _hs_type_object_list, _hs_type_ai } };

// @retail 0x2a4f20
void __stdcall hs_ai_detach_unit(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0];
		if (unit_index != NONE)
		{
			s_unit *unit = (s_unit *)object_get(unit_index);
			if (unit->actor_index != NONE)
				actor_release_and_unlink(unit->actor_index, 0);
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_detach_unit_signature = { _hs_type_void, 0, hs_ai_detach_unit, NULL, 1, { _hs_type_unit } };

// @retail 0x2a4f90
void __stdcall hs_ai_detach_list(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_detach_list_actors(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_detach_list_signature = { _hs_type_void, 0, hs_ai_detach_list, NULL, 1, { _hs_type_object_list } };

void ai_spawn_selection(long ai_index);

/* [290] A starting location spawns one actor. A squad or group selects whole squads to spawn. */
// @retail 0x2a4fd0
void __stdcall hs_ai_spawn(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_spawn_selection(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_spawn_signature = { _hs_type_void, 0, hs_ai_spawn, NULL, 1, { _hs_type_ai } };

void squad_spawn(short value, long type, short a, bool b, bool c);

/* [291] Only a squad and a positive count cause a spawn.
   Every index other than NONE still becomes the last spawn selection. */
// @retail 0x2a5010
void __stdcall hs_ai_spawn_counted(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		short value = *(short *)&arguments[1];
		long ai_index = arguments[0];
		if (ai_index != NONE)
		{
			if (!(ai_index & 0xc0000000) && value > 0)
				squad_spawn(value, (short)ai_index, NONE, 0, 1);
			g_ai_shared_state->last_spawned_index = ai_index;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_spawn_counted_signature = { _hs_type_void, 0, hs_ai_spawn_counted, NULL, 2, { _hs_type_ai, _hs_type_short_integer } };

void ai_spawn_aboard_transports(long ai_index, long other_ai_index);

/* [292] Spawns the first selection aboard the second squad's vehicles. */
// @retail 0x2a5080
void __stdcall hs_ai_spawn_aboard(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_spawn_aboard_transports(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_spawn_aboard_signature = { _hs_type_void, 0, hs_ai_spawn_aboard, NULL, 2, { _hs_type_ai, _hs_type_ai } };

/* [293, 294] Each selected unit or swarm creature must have death protection and
   body vitality at or below 0.0002 to pass the floor test. An empty selection passes. */
// @retail 0x2a50d0
void __stdcall hs_ai_prevent_death(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_death_prevention(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_prevent_death_signature = { _hs_type_void, 0, hs_ai_prevent_death, NULL, 2, { _hs_type_ai, _hs_type_boolean } };

// @retail 0x2a5120
void __stdcall hs_ai_is_at_floor(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = ai_is_at_vitality_floor(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_vitality_floor_signature = { _hs_type_boolean, 0, hs_ai_is_at_floor, NULL, 1, { _hs_type_ai } };

void ai_kill_selected_actors(long ai_index, bool flag);

/* [295, 296] Both kill the selected actors' units and swarms. The second suppresses death reactions. */
// @retail 0x2a5170
void __stdcall hs_ai_kill(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_kill_selected_actors(arguments[0], false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_kill_signature = { _hs_type_void, 0, hs_ai_kill, NULL, 1, { _hs_type_ai } };

// @retail 0x2a51c0
void __stdcall hs_ai_kill_without_reaction(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_kill_selected_actors(arguments[0], true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_reactionless_kill_signature = { _hs_type_void, 0, hs_ai_kill_without_reaction, NULL, 1, { _hs_type_ai } };

/* [297-299] A script can erase a selection or all squads.
   Allowing cleanup instead makes actors eligible for removal when out of view. */
// @retail 0x2a5210
void __stdcall hs_ai_erase(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_erase_selection(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_erase_signature = { _hs_type_void, 0, hs_ai_erase, NULL, 1, { _hs_type_ai } };

void ai_remove_squad_actors(long a, bool b);

// @retail 0x2a5250
void __stdcall hs_ai_erase_all(short function_index, long thread_index, bool initialize)
{
	ai_remove_squad_actors(NONE, 0);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_ai_erase_all_signature = { _hs_type_void, 0, hs_ai_erase_all, NULL, 0 };

// @retail 0x2a5270
void __stdcall hs_ai_allow_cleanup(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_cleanup_eligibility(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_allow_cleanup_signature = { _hs_type_void, 0, hs_ai_allow_cleanup, NULL, 2, { _hs_type_ai, _hs_type_boolean } };

/* [302, 303] Hearing can be suppressed for whole squads. Sight can also be suppressed for one actor. */
// @retail 0x2a52c0
void __stdcall hs_ai_set_deaf(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_suppress_squad_hearing(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_set_deaf_signature = { _hs_type_void, 0, hs_ai_set_deaf, NULL, 2, { _hs_type_ai, _hs_type_boolean } };

// @retail 0x2a5310
void __stdcall hs_ai_suppress_perception(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_perception_suppressed(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_suppress_perception_signature = { _hs_type_void, 0, hs_ai_suppress_perception, NULL, 2, { _hs_type_ai, _hs_type_boolean } };

/* [304, 305] These calls give actors five seconds of full awareness of
   targets their clump already knows. Revealing an object requires a squad. */
// @retail 0x2a5360
void __stdcall hs_ai_reveal_actors(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_reveal_target_actors(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_reveal_actors_signature = { _hs_type_void, 0, hs_ai_reveal_actors, NULL, 2, { _hs_type_ai, _hs_type_ai } };

// @retail 0x2a53b0
void __stdcall hs_ai_reveal_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_reveal_object_to_squad(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_reveal_object_signature = { _hs_type_void, 0, hs_ai_reveal_object, NULL, 2, { _hs_type_ai, _hs_type_object } };

void ai_set_active_camouflage(long ai_index, bool flag);

/* [306, 307] These switches control active camouflage and
   whether actors may approach their targets at close range. */
// @retail 0x2a5400
void __stdcall hs_ai_set_camouflage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_active_camouflage(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_set_camouflage_signature = { _hs_type_void, 0, hs_ai_set_camouflage, NULL, 2, { _hs_type_ai, _hs_type_boolean } };

// @retail 0x2a5450
void __stdcall hs_ai_allow_close_approach(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_close_approach(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_close_approach_signature = { _hs_type_void, 0, hs_ai_allow_close_approach, NULL, 2, { _hs_type_ai, _hs_type_boolean } };

void ai_transfer_to_squad(long ai_index, long squad_index);

/* [308] Transfers actors and vehicles to a squad. The top two bits of
   a squad reference are zero and the low 16 bits hold the squad index. */
// @retail 0x2a54a0
void __stdcall hs_ai_transfer_squad(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long squad_index = arguments[1];
		if (!(squad_index & 0xc0000000))
			ai_transfer_to_squad(arguments[0], squad_index & 0xffff);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_transfer_squad_signature = { _hs_type_void, 0, hs_ai_transfer_squad, NULL, 2, { _hs_type_ai, _hs_type_ai } };

/* [309, 310] Both teams must be specified. An alliance with the
   player's team can break after five incidents caused by that team. */
// @retail 0x2a54f0
void __stdcall hs_ai_create_alliance(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_create_team_alliance(*(short *)&arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_create_alliance_signature = { _hs_type_void, 0, hs_ai_create_alliance, NULL, 2, { _hs_type_team, _hs_type_team } };

// @retail 0x2a5540
void __stdcall hs_ai_remove_alliance(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		allegiance_remove(*(short *)&arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_remove_alliance_signature = { _hs_type_void, 0, hs_ai_remove_alliance, NULL, 2, { _hs_type_team, _hs_type_team } };

void ai_set_actors_braindead(long ai_index, bool flag);

/* [311, 312] Suspends or restores AI control for a selection of actors or a list of units. */
// @retail 0x2a55a0
void __stdcall hs_ai_disable_control(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_actors_braindead(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_actor_control_signature = { _hs_type_void, 0, hs_ai_disable_control, NULL, 2, { _hs_type_ai, _hs_type_boolean } };

void ai_set_list_braindead(long list_index, bool flag);

// @retail 0x2a55f0
void __stdcall hs_ai_disable_list_control(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_list_braindead(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_list_control_signature = { _hs_type_void, 0, hs_ai_disable_list_control, NULL, 2, { _hs_type_object_list, _hs_type_boolean } };

/* [313, 314] A script can make the AI ignore a list of units or give them higher priority as targets. */
// @retail 0x2a5640
void __stdcall hs_ai_ignore_units(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_units_ignored(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_ignore_units_signature = { _hs_type_void, 0, hs_ai_ignore_units, NULL, 2, { _hs_type_object_list, _hs_type_boolean } };

// @retail 0x2a5690
void __stdcall hs_ai_boost_target_priority(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_target_priority_bonus(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_target_priority_signature = { _hs_type_void, 0, hs_ai_boost_target_priority, NULL, 2, { _hs_type_object_list, _hs_type_boolean } };

void ai_restore_vitality_and_grenades(long ai_index);

void ai_relocate_disabled_units(long ai_index);

/* [315] Moves units whose actors cannot become active to nearby squad starting locations. */
// @retail 0x2a56e0
void __stdcall hs_ai_relocate_disabled(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_relocate_disabled_units(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_relocate_disabled_signature = { _hs_type_void, 0, hs_ai_relocate_disabled, NULL, 1, { _hs_type_ai } };

/* [316] Restores health and shields and replenishes grenades
   up to a random count within the character's limits. */
// @retail 0x2a5720
void __stdcall hs_ai_replenish(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_restore_vitality_and_grenades(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_replenish_signature = { _hs_type_void, 0, hs_ai_replenish, NULL, 1, { _hs_type_ai } };

/* [317] Keeps the selected squads active even outside the map's active clusters. */
// @retail 0x2a5760
void __stdcall hs_ai_keep_active(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_squads_set_always_active(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_keep_active_signature = { _hs_type_void, 0, hs_ai_keep_active, NULL, 2, { _hs_type_ai, _hs_type_boolean } };

/* [318] Only an unassigned actor accepts the change to flag00b. */
// @retail 0x2a57b0
void __stdcall hs_ai_set_unassigned_actor_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_unassigned_actor_flag(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_318_signature = { _hs_type_void, 0, hs_ai_set_unassigned_actor_flag, NULL, 2, { _hs_type_unit, _hs_type_boolean } };

/* [321] Toggles aggressive pursuit for the selected actors. */
// @retail 0x2a5800
void __stdcall hs_ai_enable_pursuit(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_aggressive_pursuit(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_enable_pursuit_signature = { _hs_type_void, 0, hs_ai_enable_pursuit, NULL, 2, { _hs_type_ai, _hs_type_boolean } };

void ai_set_squad_team(long ai_index, short team);

/* [322] Changes the team of entire squads, including their actors,
   units and swarms. A single actor cannot be reassigned this way. */
// @retail 0x2a5850
void __stdcall hs_ai_set_team(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_set_squad_team(arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_set_team_signature = { _hs_type_void, 0, hs_ai_set_team, NULL, 2, { _hs_type_ai, _hs_type_team } };

/* [324] Evaluates the AI argument and always returns false. */
// @retail 0x2a58a0
void __stdcall hs_ai_query_return_false(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = false;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_command_324_signature = { _hs_type_boolean, 0, hs_ai_query_return_false, NULL, 1, { _hs_type_ai } };

short ai_get_combatant_count(long ai_index);

/* [325, 326] The combatant count includes only units in combat.
   The population count includes all selected units. */
// @retail 0x2a58f0
void __stdcall hs_evaluate_ai_combatants(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = ai_get_combatant_count(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_combatants_signature = { _hs_type_short_integer, 0, hs_evaluate_ai_combatants, NULL, 1, { _hs_type_ai } };

// @retail 0x2a5940
void __stdcall hs_evaluate_ai_population(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = (short)ai_get_population_statistics(arguments[0], 0, NULL, NULL);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_population_signature = { _hs_type_short_integer, 0, hs_evaluate_ai_population, NULL, 1, { _hs_type_ai } };

/* [327, 328] The first result is the number of units per actor. The second is
   average vitality, with 1 for full health. Both give zero when there are no actors. */
// @retail 0x2a59a0
void __stdcall hs_ai_units_per_actor(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long actor_count;
		real result = 0.0f;
		long count = ai_get_population_statistics(arguments[0], 0, &actor_count, NULL);
		if (actor_count > 0)
			result = (real)count / (real)actor_count;
		hs_return_real(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_population_ratio_signature = { _hs_type_real, 0, hs_ai_units_per_actor, NULL, 1, { _hs_type_ai } };

// @retail 0x2a5a10
void __stdcall hs_evaluate_ai_vitality(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real vitality = 0.0f;
		ai_get_population_statistics(arguments[0], 0, NULL, &vitality);
		hs_return_real(thread_index, vitality);
	}
}

extern s_hs_builtin_signature const g_hs_ai_vitality_signature = { _hs_type_real, 0, hs_evaluate_ai_vitality, NULL, 1, { _hs_type_ai } };

/* [329, 330] Squad counts separate swarm creatures from other units.
   A single actor counts as one in either mode. */
// @retail 0x2a5a70
void __stdcall hs_ai_count_swarm_creatures(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = (short)ai_get_population_statistics(arguments[0], 1, NULL, NULL);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_swarm_count_signature = { _hs_type_short_integer, 0, hs_ai_count_swarm_creatures, NULL, 1, { _hs_type_ai } };

// @retail 0x2a5ad0
void __stdcall hs_ai_count_nonswarm_units(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = (short)ai_get_population_statistics(arguments[0], 2, NULL, NULL);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_nonswarm_count_signature = { _hs_type_short_integer, 0, hs_ai_count_nonswarm_units, NULL, 1, { _hs_type_ai } };
bool game_is_team_hostile(short team_a, short team_b);
bool game_has_team_alliance(short team_a, short team_b);

/* An alliance counts as broken if the teams still have an alliance but have become hostile. */
inline bool allegiance_broken(short team_a, short team_b)
{
	bool result = false;
	if (team_a != NONE && team_b != NONE)
		result = game_has_team_alliance(team_a, team_b) && game_is_team_hostile(team_a, team_b);
	return result;
}

/* [331] Builds a list that includes both the actors' units and their swarm creatures. */
// @retail 0x2a5b30
void __stdcall hs_evaluate_ai_objects(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, ai_build_object_list(arguments[0]));
	}
}

extern s_hs_builtin_signature const g_hs_ai_objects_signature = { _hs_type_object_list, 0, hs_evaluate_ai_objects, NULL, 1, { _hs_type_ai } };

/* [332] A missing team or a disbanded alliance gives a false result. */
// @retail 0x2a5b70
void __stdcall hs_alliance_is_broken(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = allegiance_broken(*(short *)&arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_alliance_is_broken_signature = { _hs_type_boolean, 0, hs_alliance_is_broken, NULL, 2, { _hs_type_team, _hs_type_team } };

void ai_assign_orders(long ai_index, short index);

/* [333] Assigns scenario orders to a squad or squad group. */
// @retail 0x2a5c10
void __stdcall hs_ai_assign_orders(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_assign_orders(arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_assign_orders_signature = { _hs_type_void, 0, hs_ai_assign_orders, NULL, 2, { _hs_type_ai, _hs_type_ai_orders } };

/* [334] Adds the spawn counts of all squads in the selection. */
// @retail 0x2a5c60
void __stdcall hs_ai_spawn_count(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = ai_get_spawn_count(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_spawn_count_signature = { _hs_type_short_integer, 0, hs_ai_spawn_count, NULL, 1, { _hs_type_ai } };

/* [335] Returns an AI reference to the controlling actor.
   Starting location 999 of squad 999 stands for no actor. */
// @retail 0x2a5cb0
void __stdcall hs_ai_from_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, ai_get_unit_actor_reference(arguments[0]));
	}
}

extern s_hs_builtin_signature const g_hs_ai_from_object_signature = { _hs_type_ai, 0, hs_ai_from_object, NULL, 1, { _hs_type_object } };

bool ai_named_trigger_is_true(char const *name, long ai_index);

/* [336] A named trigger can be tested for a squad or squad group. A missing trigger gives false. */
// @retail 0x2a5cf0
void __stdcall hs_ai_is_trigger_true(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = ai_named_trigger_is_true((char const *)arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_trigger_test_signature = { _hs_type_boolean, 0, hs_ai_is_trigger_true, NULL, 2, { _hs_type_string, _hs_type_ai } };

/* [337, 722] Both queries always return false. */
// @retail 0x2a5d50
void __stdcall hs_return_constant_false(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = false;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_command_337_signature = { _hs_type_boolean, 0, hs_return_constant_false, NULL, 0 };
extern s_hs_builtin_signature const g_hs_command_722_signature = { _hs_type_boolean, 0, hs_return_constant_false, NULL, 0 };

long g_command_script_current_index;

/* These helpers write orders and persistent settings to the current command script.
   Type 1 with zero speed gives the same order as command_script_move_to_point.
   The high 16 bits of a point reference select the set and the low 16 select the point. */
inline void command_script_set_point(short type, long index, real value)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->reference = index;
		script->primary_argument = value;
	}
}

inline void command_script_set_points(short type, long index_a, long index_b, real value)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->reference = index_a;
		script->second_reference = index_b;
		script->primary_argument = value;
	}
}

inline void command_script_set_index_pair(short type, long index_a, long index_b)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->reference = index_a;
		script->second_reference = index_b;
	}
}

inline void command_script_set_index(short type, long index)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->reference = index;
	}
}

inline void command_script_set_target(short type, bool enable, long index)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->has_aim_target = enable;
		if (enable)
		{
			script->aim_target_type = type;
			script->aim_target_index = index;
		}
	}
}

inline void command_script_set_value_68(real value)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		if (value > 0.0f)
		{
			script->has_speed_override = true;
			script->speed_override = value;
		}
		else
		{
			script->has_speed_override = false;
		}
	}
}

inline void command_script_set_index_short(short type, long index, short value)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->reference = index;
		script->value_short = value;
	}
}

inline void command_script_set_reals(short type, real value8, real valuec)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->primary_argument = value8;
		script->secondary_argument = valuec;
	}
}

inline void command_script_set_short(short type, short value)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->type = type;
		script->value_short = value;
	}
}

inline void command_script_set_value_60(bool enable, real value)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->is_crouching = enable;
		if (value > 0.0001f)
			script->crouch_speed = 1.0f / value;
	}
}

inline void command_script_set_value_70(bool enable, real value)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->overrides_flight_turn = enable;
		if (enable)
			script->flight_turn_scale = value;
	}
}

inline void command_script_set_flag_7f(bool value)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->allows_targeting = value;
		if (value)
			script->allows_looking = value;
	}
}

inline void command_script_set_style(long style)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		script->style_index = style;
		script->has_style_override = true;
	}
}

inline void command_script_set_value_84(short value)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE && value >= 0 && value < 5)
		command_script_get(script_index)->alertness_override = value;
}

inline long ai_index_get_starting_location_vehicle(long ai_index)
{
	long vehicle_index = NONE;
	if ((ai_index & 0xc0000000) == 0xc0000000)
	{
		vehicle_index = ai_find_starting_location_vehicle(ai_index);
	}
	return vehicle_index;
}

/* [339, 340] The first query finds the vehicle an actor rides.
   The second requires a starting location and finds the vehicle placed there. */
// @retail 0x2a5d70
void __stdcall hs_ai_actor_transport(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, ai_find_current_transport(arguments[0]));
}

extern s_hs_builtin_signature const g_hs_ai_actor_transport_signature = { _hs_type_vehicle, 0, hs_ai_actor_transport, NULL, 1, { _hs_type_ai } };

// @retail 0x2a5db0
void __stdcall hs_ai_starting_vehicle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, ai_index_get_starting_location_vehicle(arguments[0]));
	}
}

extern s_hs_builtin_signature const g_hs_ai_starting_vehicle_signature = { _hs_type_vehicle, 0, hs_ai_starting_vehicle, NULL, 1, { _hs_type_ai } };

/* [341, 342] The boolean reserves or releases the first matching vehicle seat or all seats.
   Both searches collect up to 64 seats. The all-seats form returns true for any vehicle other than NONE. */
// @retail 0x2a5e00
void __stdcall hs_ai_reserve_seat(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = ai_set_seat_reserved(arguments[0], arguments[1], *(bool *)&arguments[2]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_reserve_seat_signature = { _hs_type_boolean, 0, hs_ai_reserve_seat, NULL, 3, { _hs_type_vehicle, _hs_type_string_id, _hs_type_boolean } };

// @retail 0x2a5e60
void __stdcall hs_ai_reserve_all_seats(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = ai_set_all_seats_reserved(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_reserve_all_seats_signature = { _hs_type_boolean, 0, hs_ai_reserve_all_seats, NULL, 2, { _hs_type_vehicle, _hs_type_boolean } };

/* [343-346] Boarding makes actors go to the vehicle. Loading puts them directly in the seats.
   Actors marked busy choose last. Within each group the closest actor chooses first.
   An optional seat mapping limits the choice. */
// @retail 0x2a5ec0
void __stdcall hs_ai_board_selected_seats(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_load_vehicle(arguments[0], arguments[1], arguments[2], false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_board_seats_signature = { _hs_type_void, 0, hs_ai_board_selected_seats, NULL, 3, { _hs_type_ai, _hs_type_unit, _hs_type_unit_seat_mapping } };

// @retail 0x2a5f10
void __stdcall hs_ai_board_vehicle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_load_vehicle(arguments[0], arguments[1], NONE, false);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_board_vehicle_signature = { _hs_type_void, 0, hs_ai_board_vehicle, NULL, 2, { _hs_type_ai, _hs_type_unit } };

// @retail 0x2a5f60
void __stdcall hs_ai_load_selected_seats(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_load_vehicle(arguments[0], arguments[1], arguments[2], true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_load_seats_signature = { _hs_type_void, 0, hs_ai_load_selected_seats, NULL, 3, { _hs_type_ai, _hs_type_unit, _hs_type_unit_seat_mapping } };

// @retail 0x2a5fb0
void __stdcall hs_ai_load_vehicle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_load_vehicle(arguments[0], arguments[1], NONE, true);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_load_vehicle_signature = { _hs_type_void, 0, hs_ai_load_vehicle, NULL, 2, { _hs_type_ai, _hs_type_unit } };

/* [347] Returns the number of actors sent to board their squads' vehicles. */
// @retail 0x2a6000
void __stdcall hs_ai_board_squad_vehicles(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = ai_board_squad_vehicles(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_squad_boarding_signature = { _hs_type_short_integer, 0, hs_ai_board_squad_vehicles, NULL, 1, { _hs_type_ai } };

/* [348, 349] The seat mapping limits which riders leave. Omitting it selects all seats. */
// @retail 0x2a6050
void __stdcall hs_ai_exit_selected_seats(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_exit_vehicles(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_exit_seats_signature = { _hs_type_void, 0, hs_ai_exit_selected_seats, NULL, 2, { _hs_type_ai, _hs_type_unit_seat_mapping } };

// @retail 0x2a60a0
void __stdcall hs_ai_exit_vehicles(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_exit_vehicles(arguments[0], NONE);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_exit_vehicles_signature = { _hs_type_void, 0, hs_ai_exit_vehicles, NULL, 1, { _hs_type_ai } };

__declspec(noinline) bool vehicle_is_overturned(long object_index);

/* [350, 351] A missing vehicle fails the rollover test. Request 0x21 asks to turn a vehicle upright. */
// @retail 0x2a60f0
void __stdcall hs_vehicle_is_overturned(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long vehicle_index = arguments[0];
		bool value = false;

		if (vehicle_index != NONE)
			value = vehicle_is_overturned(vehicle_index);
		*(bool *)&result = value;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_is_overturned_signature = { _hs_type_boolean, 0, hs_vehicle_is_overturned, NULL, 1, { _hs_type_vehicle } };

// @retail 0x2a6150
void __stdcall hs_vehicle_request_flip(short function_index, long thread_index, bool initialize)
{
	s_unit_request request;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0];

		request.type = 0x21;
		request.vehicle_entry.object_index = NONE;
		unit_request_dispatch(unit_index, &request);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_request_flip_signature = { _hs_type_void, 0, hs_vehicle_request_flip, NULL, 1, { _hs_type_vehicle } };

/* [352] Returns the highest alert level in the selection, or zero if there are no actors. */
// @retail 0x2a61b0
void __stdcall hs_ai_maximum_alertness(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = ai_get_maximum_alertness(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_maximum_alertness_signature = { _hs_type_short_integer, 0, hs_ai_maximum_alertness, NULL, 1, { _hs_type_ai } };

inline bool flock_set_active_named(long name, bool active)
{
	bool result = false;
	long index = flock_find_by_name(name);
	if (index != NONE)
	{
		s_record_pool *flocks = g_ai_flock_pool;
		((s_flock_activation_view *)flocks->data)[index & 0xffff].is_enabled = active;
		result = true;
	}
	return result;
}

/* [353, 354] Activation and deactivation require an existing flock.
   Both return whether the name was found. */
// @retail 0x2a6200
void __stdcall hs_flock_activate(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = flock_set_active_named(arguments[0], true);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_flock_activate_signature = { _hs_type_boolean, 0, hs_flock_activate, NULL, 1, { _hs_type_string_id } };

// @retail 0x2a6270
void __stdcall hs_flock_deactivate(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = flock_set_active_named(arguments[0], false);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_flock_deactivate_signature = { _hs_type_boolean, 0, hs_flock_deactivate, NULL, 1, { _hs_type_string_id } };

bool flock_create_by_name(long name);

/* [355, 356] Creation and deletion use scenario flock names. Deleting a flock also removes its members. */
// @retail 0x2a62e0
void __stdcall hs_flock_create(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = flock_create_by_name(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_flock_create_signature = { _hs_type_boolean, 0, hs_flock_create, NULL, 1, { _hs_type_string_id } };

void flock_destroy_with_members(long flock_index);

inline bool flock_delete_named(long name)
{
	bool result = false;
	long flock_index = flock_find_by_name(name);
	if (flock_index != NONE)
	{
		flock_destroy_with_members(flock_index);
		result = true;
	}
	return result;
}

// @retail 0x2a6330
void __stdcall hs_flock_delete(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = flock_delete_named(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_flock_delete_signature = { _hs_type_boolean, 0, hs_flock_delete, NULL, 1, { _hs_type_string_id } };

/* [358] Returns whether the actor's unit accepts the request to take cover. */
// @retail 0x2a6390
void __stdcall hs_ai_request_cover(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = ai_request_cover_pose(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_request_cover_signature = { _hs_type_boolean, 0, hs_ai_request_cover, NULL, 1, { _hs_type_ai } };

bool ai_dialogue_play_object_line(long object_index, long line_name, real *duration);

short ai_play_vocalization(long ai_index, long line_name);

/* [359-361] The first selected actor can speak a line or address a player.
   An object can also supply the voice. Each call returns the number of ticks at 30 per second as a real. */
// @retail 0x2a63e0
void __stdcall hs_ai_speak(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real value = (real)ai_play_vocalization(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, *(long *)&value);
	}
}

extern s_hs_builtin_signature const g_hs_ai_speak_signature = { _hs_type_real, 0, hs_ai_speak, NULL, 2, { _hs_type_ai, _hs_type_string_id } };

short ai_speak_to_player(long ai_index, long line_name);

// @retail 0x2a6440
void __stdcall hs_ai_address_player(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real value = (real)ai_speak_to_player(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, *(long *)&value);
	}
}

extern s_hs_builtin_signature const g_hs_ai_address_player_signature = { _hs_type_real, 0, hs_ai_address_player, NULL, 2, { _hs_type_ai, _hs_type_string_id } };

// @retail 0x2a64a0
void __stdcall hs_object_speak(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real duration = 0.0f;
		long name = arguments[1];
		if (name != NONE)
			ai_dialogue_play_object_line(arguments[0], name, &duration);
		duration *= 30.0f;
		long ticks = real_to_long(duration);
		duration = (real)(short)ticks;
		hs_thread_return_value(thread_index, *(long *)&duration);
	}
}

extern s_hs_builtin_signature const g_hs_object_speak_signature = { _hs_type_real, 0, hs_object_speak, NULL, 2, { _hs_type_object, _hs_type_string_id } };

bool ai_scene_try_start(long name, short command_script_index, long ai_index, long ai_index2, long ai_index3);

inline bool ai_scene_start(long name, long command_script_index, long ai_index, long ai_index2, long ai_index3)
{
	bool result = false;
	if (name != NONE)
		result = ai_scene_try_start(name, command_script_index, ai_index, ai_index2, ai_index3);
	return result;
}

/* [362-364] A named scene pairs a command script with one,
   two or three AI selections. A missing name gives false. */
// @retail 0x2a6530
void __stdcall hs_ai_start_solo_scene(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = ai_scene_start(arguments[0], *(short *)&arguments[1], arguments[2], NONE, NONE);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_solo_scene_signature = { _hs_type_boolean, 0, hs_ai_start_solo_scene, NULL, 3, { _hs_type_string_id, _hs_type_ai_command_script, _hs_type_ai } };

// @retail 0x2a65a0
void __stdcall hs_ai_start_pair_scene(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = ai_scene_start(arguments[0], *(short *)&arguments[1], arguments[2], arguments[3], NONE);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_pair_scene_signature = { _hs_type_boolean, 0, hs_ai_start_pair_scene, NULL, 4, { _hs_type_string_id, _hs_type_ai_command_script, _hs_type_ai, _hs_type_ai } };

// @retail 0x2a6610
void __stdcall hs_ai_start_trio_scene(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = ai_scene_start(arguments[0], *(short *)&arguments[1], arguments[2], arguments[3], arguments[4]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_trio_scene_signature = { _hs_type_boolean, 0, hs_ai_start_trio_scene, NULL, 5, { _hs_type_string_id, _hs_type_ai_command_script, _hs_type_ai, _hs_type_ai, _hs_type_ai } };

/* [365-367] The script can replace each selected actor's queue, go to the end or take the front position. */
// @retail 0x2a6680
void __stdcall hs_ai_replace_scripts(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_replace_command_scripts(arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_replace_scripts_signature = { _hs_type_void, 0, hs_ai_replace_scripts, NULL, 2, { _hs_type_ai, _hs_type_ai_command_script } };

// @retail 0x2a66d0
void __stdcall hs_ai_enqueue_script(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_enqueue_command_script(arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_enqueue_script_signature = { _hs_type_void, 0, hs_ai_enqueue_script, NULL, 2, { _hs_type_ai, _hs_type_ai_command_script } };

// @retail 0x2a6720
void __stdcall hs_ai_push_script(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		ai_push_command_script(arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_push_script_signature = { _hs_type_void, 0, hs_ai_push_script, NULL, 2, { _hs_type_ai, _hs_type_ai_command_script } };

/* [368, 369] Two or three participants share one thread in a joint command script. */
// @retail 0x2a6770
void __stdcall hs_ai_run_pair_script(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		joint_command_script_start_pair(*(short *)&arguments[0], arguments[1], arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_pair_script_signature = { _hs_type_void, 0, hs_ai_run_pair_script, NULL, 3, { _hs_type_ai_command_script, _hs_type_ai, _hs_type_ai } };

// @retail 0x2a67c0
void __stdcall hs_ai_run_trio_script(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		joint_command_script_start_trio(*(short *)&arguments[0], arguments[1], arguments[2], arguments[3]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_ai_trio_script_signature = { _hs_type_void, 0, hs_ai_run_trio_script, NULL, 4, { _hs_type_ai_command_script, _hs_type_ai, _hs_type_ai, _hs_type_ai } };

/* [370-372] A queued script may already be running. Both tests accept any matching actor.
   The count includes the running script and requires an actor or starting location. */
// @retail 0x2a6810
void __stdcall hs_ai_is_script_running(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = ai_is_command_script_running(arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_script_running_signature = { _hs_type_boolean, 0, hs_ai_is_script_running, NULL, 2, { _hs_type_ai, _hs_type_ai_command_script } };

// @retail 0x2a6870
void __stdcall hs_ai_has_queued_script(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = ai_has_command_script_queued(arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_script_queued_signature = { _hs_type_boolean, 0, hs_ai_has_queued_script, NULL, 2, { _hs_type_ai, _hs_type_ai_command_script } };

// @retail 0x2a68d0
void __stdcall hs_ai_script_count(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(short *)&result = ai_command_script_count(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_ai_script_count_signature = { _hs_type_short_integer, 0, hs_ai_script_count, NULL, 1, { _hs_type_ai } };

bool joint_command_script_set_leader(short participant_index, long joint_index);

/* [373, 374] The joint script hands its thread to another participant by role or index.
   The caller yields so the selected participant can continue. */
// @retail 0x2a6920
void __stdcall hs_command_select_role(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		joint_command_script_select_role(arguments[0]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_select_role_signature = { _hs_type_void, 1, hs_command_select_role, NULL, 1, { _hs_type_string_id } };

// @retail 0x2a6980
void __stdcall hs_command_select_participant(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		short participant_index = *(short *)&arguments[0];

		if (g_command_script_current_index != NONE)
		{
			s_command_script *script = command_script_get(g_command_script_current_index);

			script->type = 0x16;
			if (script->joint_index != NONE)
				joint_command_script_set_leader(participant_index, script->joint_index);
		}
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_select_participant_signature = { _hs_type_void, 1, hs_command_select_participant, NULL, 1, { _hs_type_short_integer } };

/* [375-377] Transferring the current script can replace the
   new actor's queue or put the script at the front or back. */
// @retail 0x2a6a10
void __stdcall hs_command_transfer_replace(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_transfer_to_actor(arguments[0], 0);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_transfer_replace_signature = { _hs_type_void, 1, hs_command_transfer_replace, NULL, 1, { _hs_type_ai } };

// @retail 0x2a6a70
void __stdcall hs_command_transfer_push(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_transfer_to_actor(arguments[0], 1);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_transfer_push_signature = { _hs_type_void, 1, hs_command_transfer_push, NULL, 1, { _hs_type_ai } };

// @retail 0x2a6ad0
void __stdcall hs_command_transfer_enqueue(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_transfer_to_actor(arguments[0], 2);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_transfer_enqueue_signature = { _hs_type_void, 1, hs_command_transfer_enqueue, NULL, 1, { _hs_type_ai } };

/* [378-383] These flight orders accept an optional arrival radius. Type 15 flies to a point,
   type 17 also turns toward a second point and type 16 allows the actor to fly through the destination. */
// @retail 0x2a6b30
void __stdcall hs_command_approach_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_point(0xf, arguments[0], 0.0f);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_approach_point_signature = { _hs_type_void, 1, hs_command_approach_point, NULL, 1, { _hs_type_point_reference } };

// @retail 0x2a6bc0
void __stdcall hs_command_approach_with_radius(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_point(0xf, arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_approach_radius_signature = { _hs_type_void, 1, hs_command_approach_with_radius, NULL, 2, { _hs_type_point_reference, _hs_type_real } };

// @retail 0x2a6c50
void __stdcall hs_command_approach_and_turn(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_points(0x11, arguments[0], arguments[1], 0.0f);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_approach_turn_signature = { _hs_type_void, 1, hs_command_approach_and_turn, NULL, 2, { _hs_type_point_reference, _hs_type_point_reference } };

// @retail 0x2a6ce0
void __stdcall hs_command_approach_turn_radius(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_points(0x11, arguments[0], arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_approach_turn_radius_signature = { _hs_type_void, 1, hs_command_approach_turn_radius, NULL, 3, { _hs_type_point_reference, _hs_type_point_reference, _hs_type_real } };

// @retail 0x2a6d70
void __stdcall hs_command_approach_exact(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_point(0x10, arguments[0], 0.0f);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_approach_exact_signature = { _hs_type_void, 1, hs_command_approach_exact, NULL, 1, { _hs_type_point_reference } };

// @retail 0x2a6e00
void __stdcall hs_command_approach_exact_radius(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_point(0x10, arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_approach_exact_radius_signature = { _hs_type_void, 1, hs_command_approach_exact_radius, NULL, 2, { _hs_type_point_reference, _hs_type_real } };

/* [384-387] Ground movement stops at the point unless a speed is given for passing it.
   A second point supplies the direction of travel through the first. */
// @retail 0x2a6e90
void __stdcall hs_command_move_to_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_point(1, arguments[0], 0.0f);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_move_point_signature = { _hs_type_void, 1, hs_command_move_to_point, NULL, 1, { _hs_type_point_reference } };

// @retail 0x2a6f20
void __stdcall hs_command_move_at_speed(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_point(1, arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_move_speed_signature = { _hs_type_void, 1, hs_command_move_at_speed, NULL, 2, { _hs_type_point_reference, _hs_type_real } };

// @retail 0x2a6fb0
void __stdcall hs_command_move_facing_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_points(2, arguments[0], arguments[1], 0.0f);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_move_facing_signature = { _hs_type_void, 1, hs_command_move_facing_point, NULL, 2, { _hs_type_point_reference, _hs_type_point_reference } };

// @retail 0x2a7040
void __stdcall hs_command_move_facing_speed(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_points(2, arguments[0], arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_move_facing_speed_signature = { _hs_type_void, 1, hs_command_move_facing_speed, NULL, 3, { _hs_type_point_reference, _hs_type_point_reference, _hs_type_real } };

/* [388, 389] Order 3 turns toward the second point after arrival.
   Order 19 lets the script continue while the actor moves. */
// @retail 0x2a70d0
void __stdcall hs_command_move_then_turn(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_index_pair(3, arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_move_turn_signature = { _hs_type_void, 1, hs_command_move_then_turn, NULL, 2, { _hs_type_point_reference, _hs_type_point_reference } };

// @retail 0x2a7160
void __stdcall hs_command_start_move(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_index(0x13, arguments[0]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_start_move_signature = { _hs_type_void, 1, hs_command_start_move, NULL, 1, { _hs_type_point_reference } };

void command_script_move_to_nearest(long point_reference);

/* [390] Only the point set matters here. The actor moves to the nearest point in the set. */
// @retail 0x2a71e0
void __stdcall hs_command_move_to_nearest(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_move_to_nearest(arguments[0]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_move_nearest_signature = { _hs_type_void, 1, hs_command_move_to_nearest, NULL, 1, { _hs_type_point_reference } };

/* [391] Movement here means the current actor has a valid path with route status 1. */
// @retail 0x2a7240
void __stdcall hs_command_is_moving(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	long clump_index = g_command_script_current_actor_index;
	bool active = false;
	if (clump_index != NONE)
	{
		s_clump_view *clump = &((s_clump_view *)g_actors->data)[clump_index & 0xffff];
		if (clump->active && clump->state == 1)
			active = true;
	}
	*(bool *)&result = active;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_command_is_moving_signature = { _hs_type_boolean, 0, hs_command_is_moving, NULL, 0 };

/* [392-394] Aiming uses target type 2 for a script point and type 1 for an object.
   The player form chooses a player to watch. */
// @retail 0x2a72a0
void __stdcall hs_command_aim_at_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_target(2, *(bool *)&arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_aim_point_signature = { _hs_type_void, 0, hs_command_aim_at_point, NULL, 2, { _hs_type_boolean, _hs_type_point_reference } };

// @retail 0x2a7310
void __stdcall hs_command_aim_at_player(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_aim_at_player(*(bool *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_aim_player_signature = { _hs_type_void, 0, hs_command_aim_at_player, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a7350
void __stdcall hs_command_aim_at_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_target(1, *(bool *)&arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_aim_object_signature = { _hs_type_void, 0, hs_command_aim_at_object, NULL, 2, { _hs_type_boolean, _hs_type_object } };

inline void command_script_look_at_point(bool enable, long point_index)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		command_script_target_point(enable, point_index);
		if (enable)
		{
			script->should_face_target = true;
			script->lowers_weapon = true;
		}
	}
}

inline void command_script_look_at_object(bool enable, long object_index)
{
	long script_index = g_command_script_current_index;
	if (script_index != NONE)
	{
		s_command_script *script = command_script_get(script_index);
		command_script_target_object(enable, object_index);
		if (enable)
		{
			script->should_face_target = true;
			script->lowers_weapon = true;
		}
	}
}

/* [395-397] These commands set both the look target and the aim target. */
// @retail 0x2a73c0
void __stdcall hs_command_target_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_target_point(*(bool *)&arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_target_point_signature = { _hs_type_void, 0, hs_command_target_point, NULL, 2, { _hs_type_boolean, _hs_type_point_reference } };

// @retail 0x2a7410
void __stdcall hs_command_target_player(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_target_player(*(bool *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_target_player_signature = { _hs_type_void, 0, hs_command_target_player, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a7450
void __stdcall hs_command_target_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_target_object(*(bool *)&arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_target_object_signature = { _hs_type_void, 0, hs_command_target_object, NULL, 2, { _hs_type_boolean, _hs_type_object } };

/* [398-400] Looking at a point, player or object also turns the actor to face it and lowers the weapon. */
// @retail 0x2a74a0
void __stdcall hs_command_look_at_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_look_at_point(*(bool *)&arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_face_point_signature = { _hs_type_void, 0, hs_command_look_at_point, NULL, 2, { _hs_type_boolean, _hs_type_point_reference } };

// @retail 0x2a7520
void __stdcall hs_command_look_at_player(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool enable = *(bool *)&arguments[0];
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
		{
			s_command_script *script = command_script_get(script_index);
			command_script_target_player(enable);
			if (enable)
			{
				script->should_face_target = true;
				script->lowers_weapon = true;
			}
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_face_player_signature = { _hs_type_void, 0, hs_command_look_at_player, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a75a0
void __stdcall hs_command_look_at_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_look_at_object(*(bool *)&arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_face_object_signature = { _hs_type_void, 0, hs_command_look_at_object, NULL, 2, { _hs_type_boolean, _hs_type_object } };

/* [401] Takes a heading, a travel distance and a facing angle relative to the move.
   Both angles use degrees. The facing angle selects one of four directions. */
// @retail 0x2a7620
void __stdcall hs_command_move_by_heading(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_move_by_heading(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_move_heading_signature = { _hs_type_void, 1, hs_command_move_by_heading, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };

/* [402] Converts the wait in seconds to game ticks before suspending the thread. */
// @retail 0x2a7690
void __stdcall hs_command_wait(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_wait_seconds(*(real *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_wait_signature = { _hs_type_void, 1, hs_command_wait, NULL, 1, { _hs_type_real } };

/* [403-405] The firing switch can stand alone. Starting fire at an object or point
   other than NONE sets the look target and clears the separate aim target. */
// @retail 0x2a76f0
void __stdcall hs_command_set_firing(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long index = g_command_script_current_index;
		if (index != NONE)
			command_script_get(index)->is_firing = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_set_firing_signature = { _hs_type_void, 0, hs_command_set_firing, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a7750
void __stdcall hs_command_fire_at_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_fire_at_object(*(bool *)&arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_object_fire_signature = { _hs_type_void, 0, hs_command_fire_at_object, NULL, 2, { _hs_type_boolean, _hs_type_object } };

// @retail 0x2a7790
void __stdcall hs_command_fire_at_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_fire_at_point(*(bool *)&arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_point_fire_signature = { _hs_type_void, 0, hs_command_fire_at_point, NULL, 2, { _hs_type_boolean, _hs_type_point_reference } };

/* [406] A positive speed overrides the actor's speed. Zero or a negative value releases the override. */
// @retail 0x2a77d0
void __stdcall hs_command_set_speed(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_value_68(*(real *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_set_speed_signature = { _hs_type_void, 0, hs_command_set_speed, NULL, 1, { _hs_type_real } };

/* [407] Order 5 sends a grenade toward the script point. */
// @retail 0x2a7850
void __stdcall hs_command_throw_grenade(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_index_short(5, arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_throw_grenade_signature = { _hs_type_void, 1, hs_command_throw_grenade, NULL, 2, { _hs_type_point_reference, _hs_type_short_integer } };

/* [408, 409] A jump takes either an angle in degrees and a speed or separate forward and upward speeds. */
// @retail 0x2a78e0
void __stdcall hs_command_jump_by_angle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_reals(7, *(real *)&arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_jump_angle_signature = { _hs_type_void, 1, hs_command_jump_by_angle, NULL, 2, { _hs_type_real, _hs_type_real } };

// @retail 0x2a7970
void __stdcall hs_command_jump_velocity(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_reals(8, *(real *)&arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_jump_velocity_signature = { _hs_type_void, 1, hs_command_jump_velocity, NULL, 2, { _hs_type_real, _hs_type_real } };

/* [410] The thread yields, but command_script_start_order skips order 11.
   Its update would wait while the unit's dialogue priority is 14. */
// @retail 0x2a7a00
void __stdcall hs_command_wait_for_dialogue(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_short(0xb, *(short *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_dialogue_wait_signature = { _hs_type_void, 1, hs_command_wait_for_dialogue, NULL, 1, { _hs_type_short_integer } };

/* [411-413] The first optional factor multiplies the wait time for the sound.
   The second scales playback. Both default to 1. */
// @retail 0x2a7a80
void __stdcall hs_command_play_sound(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
		{
			ai_play_sound_and_wait(g_command_script_current_actor_index, script_index, 0, arguments[0], 1.0f, 1.0f);
		}
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_play_sound_signature = { _hs_type_void, 1, hs_command_play_sound, NULL, 1, { _hs_type_sound } };

// @retail 0x2a7b00
void __stdcall hs_command_play_timed_sound(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
		{
			ai_play_sound_and_wait(g_command_script_current_actor_index, script_index, 0, arguments[0], *(real *)&arguments[1], 1.0f);
		}
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_timed_sound_signature = { _hs_type_void, 1, hs_command_play_timed_sound, NULL, 2, { _hs_type_sound, _hs_type_real } };

// @retail 0x2a7b80
void __stdcall hs_command_play_scaled_sound(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long script_index = g_command_script_current_index;
		if (script_index != NONE)
		{
			ai_play_sound_and_wait(g_command_script_current_actor_index, script_index, 0, arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		}
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_scaled_sound_signature = { _hs_type_void, 1, hs_command_play_scaled_sound, NULL, 3, { _hs_type_sound, _hs_type_real, _hs_type_real } };

void sound_impulse_slot_fade_and_release(long datum_index);

/* [414] Fades the sound, releases its slot and yields to the command script. */
// @retail 0x2a7c00
void __stdcall hs_command_stop_sound(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_impulse_slot_fade_and_release(arguments[0]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_stop_sound_signature = { _hs_type_void, 1, hs_command_stop_sound, NULL, 1, { _hs_type_sound } };

/* [415, 416] The wait is a multiple of the animation length and is zero if playback fails.
   Stopping an animation leaves the script free to continue. */
// @retail 0x2a7c60
void __stdcall hs_command_play_animation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_play_animation(arguments[0], arguments[1], *(real *)&arguments[2], *(bool *)&arguments[3]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_play_animation_signature = { _hs_type_void, 1, hs_command_play_animation, NULL, 4, { _hs_type_animation_graph, _hs_type_string_id, _hs_type_real, _hs_type_boolean } };

// @retail 0x2a7cd0
void __stdcall hs_command_stop_animation(short function_index, long thread_index, bool initialize)
{
	command_script_stop_animation();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_command_stop_animation_signature = { _hs_type_void, 0, hs_command_stop_animation, NULL, 0 };

bool ai_dialogue_play_actor_line(long line_name, long actor_index, long script_index, real *duration);

/* [417] The current actor speaks the named line. The thread yields even if there is no actor. */
// @retail 0x2a7cf0
void __stdcall hs_command_speak(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		if (g_command_script_current_index != NONE && g_command_script_current_actor_index != NONE)
		{
			ai_dialogue_play_actor_line(arguments[0], g_command_script_current_actor_index, g_command_script_current_index, NULL);
		}
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_speak_signature = { _hs_type_void, 1, hs_command_speak, NULL, 1, { _hs_type_string_id } };

/* [418] A selector of 1 requests a silent kill. */
// @retail 0x2a7d70
void __stdcall hs_command_kill_actor(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_short(0xd, *(short *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_kill_actor_signature = { _hs_type_void, 1, hs_command_kill_actor, NULL, 1, { _hs_type_short_integer } };

void command_script_teleport_actor(long point_reference, long facing_point_reference);

/* [419] Moves the actor to the first point and faces it toward the second. Both points must be valid. */
// @retail 0x2a7df0
void __stdcall hs_command_teleport_actor(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_teleport_actor(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_teleport_actor_signature = { _hs_type_void, 0, hs_command_teleport_actor, NULL, 2, { _hs_type_point_reference, _hs_type_point_reference } };

/* [421] Indices 0 through 6 select an animation mode. Other values clear the override. */
// @retail 0x2a7e40
void __stdcall hs_command_set_animation_mode(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_animation_mode(*(short *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_animation_mode_signature = { _hs_type_void, 0, hs_command_set_animation_mode, NULL, 1, { _hs_type_short_integer } };

/* [422, 423] The timed crouch uses the reciprocal of the duration as its speed.
   Durations at or below 0.0001 leave the speed unchanged. */
// @retail 0x2a7e80
void __stdcall hs_command_crouch(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long index = g_command_script_current_index;
		if (index != NONE)
			command_script_get(index)->is_crouching = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_crouch_signature = { _hs_type_void, 0, hs_command_crouch, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a7ee0
void __stdcall hs_command_timed_crouch(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_value_60(*(bool *)&arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_timed_crouch_signature = { _hs_type_void, 0, hs_command_timed_crouch, NULL, 2, { _hs_type_boolean, _hs_type_real } };

/* [420, 424] Both calls evaluate their arguments and yield without issuing an order.
   One takes two integers and the other takes a real. */
// @retail 0x2a7f60
void __stdcall hs_command_yield(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_yield_integers_signature = { _hs_type_void, 1, hs_command_yield, NULL, 2, { _hs_type_long_integer, _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_command_yield_real_signature = { _hs_type_void, 1, hs_command_yield, NULL, 1, { _hs_type_real } };

/* [425, 426] The actor enters the specified vehicle or runs the selected behavior while the thread waits. */
// @retail 0x2a7fc0
void __stdcall hs_command_enter_vehicle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_index(6, arguments[0]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_enter_vehicle_signature = { _hs_type_void, 1, hs_command_enter_vehicle, NULL, 1, { _hs_type_vehicle } };

// @retail 0x2a8040
void __stdcall hs_command_run_behavior(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_short(0xe, *(short *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_run_behavior_signature = { _hs_type_void, 1, hs_command_run_behavior, NULL, 1, { _hs_type_ai_behavior } };

/* [427] Orders a group into one of six formations between two script points.
   The actor also starts crouching. */
// @retail 0x2a80c0
void __stdcall hs_command_set_formation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_formation(*(short *)&arguments[0], arguments[1], arguments[2], arguments[3]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_set_formation_signature = { _hs_type_void, 1, hs_command_set_formation, NULL, 4, { _hs_type_short_integer, _hs_type_ai, _hs_type_point_reference, _hs_type_point_reference } };

/* [428] Order 21 deploys a weapon at a script point. */
// @retail 0x2a8130
void __stdcall hs_command_deploy(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_index(0x15, arguments[0]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_deploy_signature = { _hs_type_void, 1, hs_command_deploy, NULL, 1, { _hs_type_point_reference } };

/* [429-432] The distances give the stopping distance, the search radius from the actor's start
   and the follow radius from where the actor first reaches the target. Approach orders wait for
   arrival. Follow orders let the script continue once the target is in range. */
// @retail 0x2a81b0
void __stdcall hs_command_approach_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_approach_object(arguments[0], *(real *)&arguments[1], *(real *)&arguments[2], *(real *)&arguments[3]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_approach_object_signature = { _hs_type_void, 1, hs_command_approach_object, NULL, 4, { _hs_type_object, _hs_type_real, _hs_type_real, _hs_type_real } };

// @retail 0x2a8220
void __stdcall hs_command_follow_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_start_object_follow(arguments[0], *(real *)&arguments[1], *(real *)&arguments[2], *(real *)&arguments[3]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_follow_object_signature = { _hs_type_void, 1, hs_command_follow_object, NULL, 4, { _hs_type_object, _hs_type_real, _hs_type_real, _hs_type_real } };

// @retail 0x2a8290
void __stdcall hs_command_approach_player(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_approach_nearest_player(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_approach_player_signature = { _hs_type_void, 1, hs_command_approach_player, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };

// @retail 0x2a8300
void __stdcall hs_command_follow_player(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_start_player_follow(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
		hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
	}
}

extern s_hs_builtin_signature const g_hs_command_follow_player_signature = { _hs_type_void, 1, hs_command_follow_player, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };

void command_script_clear_follow_target(long cs_index);

/* [433] Clears the current follow target before yielding to the command script. */
// @retail 0x2a8370
void __stdcall hs_command_stop_following(short function_index, long thread_index, bool initialize)
{
	if (g_command_script_current_index != NONE)
		command_script_clear_follow_target(g_command_script_current_index);
	hs_thread_return_value(thread_index, 0);
	hs_thread_set_sleep(thread_index, k_hs_sleep_command_script);
}

extern s_hs_builtin_signature const g_hs_command_stop_following_signature = { _hs_type_void, 1, hs_command_stop_following, NULL, 0 };

/* [434, 435] The actor can ignore obstacles or turn in flight at a scale set by the script. */
// @retail 0x2a83b0
void __stdcall hs_command_ignore_obstacles(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long index = g_command_script_current_index;
		if (index != NONE)
			command_script_get(index)->ignores_obstacles = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_ignore_obstacles_signature = { _hs_type_void, 0, hs_command_ignore_obstacles, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a8410
void __stdcall hs_command_override_flight_turn(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_value_70(*(bool *)&arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_flight_turn_signature = { _hs_type_void, 0, hs_command_override_flight_turn, NULL, 2, { _hs_type_boolean, _hs_type_real } };

/* [436] If the actor is driving, the vehicle's forward speed changes immediately.
   The script keeps that speed as its override. */
// @retail 0x2a8480
void __stdcall hs_command_set_vehicle_speed(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_vehicle_speed(*(real *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_vehicle_speed_signature = { _hs_type_void, 0, hs_command_set_vehicle_speed, NULL, 1, { _hs_type_real } };

/* [437] The actor requests boost on each update while this setting is on. */
// @retail 0x2a84c0
void __stdcall hs_command_boost(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long index = g_command_script_current_index;
		if (index != NONE)
			command_script_get(index)->is_boosting = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_boost_signature = { _hs_type_void, 0, hs_command_boost, NULL, 1, { _hs_type_boolean } };

/* [438-440] Alert and damage can each end a command script.
   An alert limit of 10 or more disables the alert level cutoff. */
// @retail 0x2a8520
void __stdcall hs_command_end_on_alert(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long index = g_command_script_current_index;
		if (index != NONE)
			command_script_get(index)->ends_on_alert = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_alert_exit_signature = { _hs_type_void, 0, hs_command_end_on_alert, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a8580
void __stdcall hs_command_end_on_damage(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long index = g_command_script_current_index;
		if (index != NONE)
			command_script_get(index)->ends_on_damage = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_damage_exit_signature = { _hs_type_void, 0, hs_command_end_on_damage, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a85e0
void __stdcall hs_command_set_alert_limit(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long index = g_command_script_current_index;
		if (index != NONE)
			command_script_get(index)->alert_limit = *(short *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_alert_limit_signature = { _hs_type_void, 0, hs_command_set_alert_limit, NULL, 1, { _hs_type_short_integer } };

/* [441-443] Allowing targeting also allows looking.
   Disabling targeting leaves looking unchanged. Movement has its own permission. */
// @retail 0x2a8640
void __stdcall hs_command_allow_targeting(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_flag_7f(*(bool *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_allow_targeting_signature = { _hs_type_void, 0, hs_command_allow_targeting, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a86b0
void __stdcall hs_command_allow_looking(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long index = g_command_script_current_index;
		if (index != NONE)
			command_script_get(index)->allows_looking = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_allow_looking_signature = { _hs_type_void, 0, hs_command_allow_looking, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a8710
void __stdcall hs_command_allow_movement(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long index = g_command_script_current_index;
		if (index != NONE)
			command_script_get(index)->allows_movement = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_allow_movement_signature = { _hs_type_void, 0, hs_command_allow_movement, NULL, 1, { _hs_type_boolean } };

/* [444, 445] Permission to speak and suppression of
   vocalizations are separate flags on the current script. */
// @retail 0x2a8770
void __stdcall hs_command_allow_vocalizations(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long index = g_command_script_current_index;
		if (index != NONE)
			command_script_get(index)->allows_vocalizations = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_allow_vocalizations_signature = { _hs_type_void, 0, hs_command_allow_vocalizations, NULL, 1, { _hs_type_boolean } };

// Sets whether the running command script keeps a global AI timer at two seconds or more.
// @retail 0x2a87d0
void __stdcall hs_command_suppress_vocalizations(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long index = g_command_script_current_index;
		if (index != NONE)
			command_script_get(index)->suppresses_vocalizations = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_suppress_vocalizations_signature = { _hs_type_void, 0, hs_command_suppress_vocalizations, NULL, 1, { _hs_type_boolean } };

/* [446, 447] The script can override the actor's style and alertness.
   Only alertness values 0 through 4 change the override. */
// @retail 0x2a8830
void __stdcall hs_command_set_style(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_style(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_set_style_signature = { _hs_type_void, 0, hs_command_set_style, NULL, 1, { _hs_type_style } };

// @retail 0x2a88a0
void __stdcall hs_command_override_alertness(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		command_script_set_value_84(*(short *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_override_alertness_signature = { _hs_type_void, 0, hs_command_override_alertness, NULL, 1, { _hs_type_short_integer } };

/* [448] Controls whether the actor retries its path during the current command script. */
// @retail 0x2a8910
void __stdcall hs_command_retry_path(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long index = g_command_script_current_index;
		if (index != NONE)
			command_script_get(index)->retries_path = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_command_retry_path_signature = { _hs_type_void, 0, hs_command_retry_path, NULL, 1, { _hs_type_boolean } };

void __stdcall camera_scripting_set_enabled(byte value);

/* [449] Gives camera control to the script or releases it. */
// @retail 0x2a8970
void __stdcall hs_camera_toggle_control(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_set_enabled(*(bool *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_toggle_control_signature = { _hs_type_void, 0, hs_camera_toggle_control, NULL, 1, { _hs_type_boolean } };

void camera_scripting_set_point(short camera_point_index, short value, long object_index);

/* [450, 451] Camera moves use ticks at 30 per second. The destination can be relative to an object. */
// @retail 0x2a89b0
void __stdcall hs_camera_set_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_set_point(*(short *)&arguments[0], *(short *)&arguments[1], NONE);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_set_point_signature = { _hs_type_void, 0, hs_camera_set_point, NULL, 2, { _hs_type_cutscene_camera_point, _hs_type_short_integer } };

// @retail 0x2a8a00
void __stdcall hs_camera_set_relative_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_set_point(*(short *)&arguments[0], *(short *)&arguments[1], arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_relative_point_signature = { _hs_type_void, 0, hs_camera_set_relative_point, NULL, 3, { _hs_type_cutscene_camera_point, _hs_type_short_integer, _hs_type_object } };

void camera_scripting_start_animation(long animation_graph_index, long animation_name, long unit_index, short cutscene_flag_index);

/* [452, 453] A unit can synchronize the camera to its scripted animation.
   A cutscene flag places the camera animation in the scene. */
// @retail 0x2a8a50
void __stdcall hs_camera_play_animation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_start_animation(arguments[0], arguments[1], NONE, NONE);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_animation_signature = { _hs_type_void, 0, hs_camera_play_animation, NULL, 2, { _hs_type_animation_graph, _hs_type_string_id } };

// @retail 0x2a8aa0
void __stdcall hs_camera_play_relative_animation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_start_animation(arguments[0], arguments[1], arguments[2], *(short *)&arguments[3]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_relative_animation_signature = { _hs_type_void, 0, hs_camera_play_relative_animation, NULL, 4, { _hs_type_animation_graph, _hs_type_string_id, _hs_type_unit, _hs_type_cutscene_flag } };

void camera_scripting_frame_request_resources(long animation_graph_index, long animation_name, long unit_index, short cutscene_flag_index, long value);

/* [454, 455] Requests resources visible from a future animation
   frame or a fixed camera point before the camera gets there. */
// @retail 0x2a8af0
void __stdcall hs_camera_predict_frame(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_frame_request_resources(arguments[0], arguments[1], arguments[2], *(short *)&arguments[3], arguments[4]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_predict_frame_signature = { _hs_type_void, 0, hs_camera_predict_frame, NULL, 5, { _hs_type_animation_graph, _hs_type_string_id, _hs_type_unit, _hs_type_cutscene_flag, _hs_type_long_integer } };

void camera_scripting_point_request_resources(short camera_point_index);

// @retail 0x2a8b40
void __stdcall hs_camera_predict_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_point_request_resources(*(short *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_predict_point_signature = { _hs_type_void, 0, hs_camera_predict_point, NULL, 1, { _hs_type_cutscene_camera_point } };

/* [456] Camera mode 4 uses the specified unit's first-person view.
   A missing unit leaves the camera unchanged. */
// @retail 0x2a8b80
void __stdcall hs_camera_use_first_person(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0];
		if (unit_index != NONE)
		{
			((s_hs_camera_state *)g_camera_scripting_globals)->mode = 4;
			((s_hs_camera_state *)g_camera_scripting_globals)->has_new_command = true;
			((s_hs_camera_state *)g_camera_scripting_globals)->unit_index = unit_index;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_first_person_signature = { _hs_type_void, 0, hs_camera_use_first_person, NULL, 1, { _hs_type_unit } };

/* [459] Returns the camera move's remaining time in ticks at 30 per second. */
// @retail 0x2a8bd0
void __stdcall hs_evaluate_camera_duration(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	long ticks = real_to_long((real)((s_hs_camera_state *)g_camera_scripting_globals)->remaining_ticks * g_game_time_globals->rate * 30.0f);
	*(short *)&result = (short)ticks;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_camera_duration_signature = { _hs_type_short_integer, 0, hs_evaluate_camera_duration, NULL, 0 };

/* [460] Changes the field of view in degrees over a duration in ticks at 30 per second.
   An invalid angle restores the default view. */
// @retail 0x2a8c20
void __stdcall hs_camera_set_view_angle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_set_field_of_view(*(real *)&arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_view_angle_signature = { _hs_type_void, 0, hs_camera_set_view_angle, NULL, 2, { _hs_type_real, _hs_type_short_integer } };

void camera_scripting_pan_to_point(short camera_point_index, short value);

/* [461] Pans at constant speed from the last camera point.
   A duration of zero or less cuts straight to the new point. */
// @retail 0x2a8c70
void __stdcall hs_camera_pan_to_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_pan_to_point(*(short *)&arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_constant_pan_signature = { _hs_type_void, 0, hs_camera_pan_to_point, NULL, 2, { _hs_type_cutscene_camera_point, _hs_type_short_integer } };

void camera_scripting_pan_between_points(short a, short b, short c, short d, real e, short f, real g);

/* [462] Cuts to the first point and pans to the second. Total, acceleration and deceleration
   times use ticks at 30 per second. The starting and ending speeds are fractions of peak speed. */
// @retail 0x2a8cc0
void __stdcall hs_camera_pan_between_points(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		camera_scripting_pan_between_points(*(short *)&arguments[0], *(short *)&arguments[1], *(short *)&arguments[2], *(short *)&arguments[3], *(real *)&arguments[4], *(short *)&arguments[5], *(real *)&arguments[6]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_profiled_pan_signature = { _hs_type_void, 0, hs_camera_pan_between_points, NULL, 7, { _hs_type_cutscene_camera_point, _hs_type_cutscene_camera_point, _hs_type_short_integer, _hs_type_short_integer, _hs_type_real, _hs_type_short_integer, _hs_type_real } };

/* [468, 469] Both queries return 1 outside the campaign. In a campaign the first
   raises any difficulty below 1 to 1, and the second returns the selected difficulty. */
// @retail 0x2a8d30
void __stdcall hs_game_difficulty_clamped(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_game_options_view *options = g_current_game_options;
	if (options->state == 1)
	{
		long difficulty = options->difficulty;
		*(short *)&result = (short)difficulty;
		if ((short)difficulty > 1)
			goto done;
	}
	*(short *)&result = 1;
done:
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_game_clamped_difficulty_signature = { _hs_type_game_difficulty, 0, hs_game_difficulty_clamped, NULL, 0 };

// @retail 0x2a8d70
void __stdcall hs_evaluate_game_difficulty(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_game_options_view *options = g_current_game_options;
	if (options->state == 1)
		*(short *)&result = options->difficulty;
	else
		*(short *)&result = 1;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_game_difficulty_signature = { _hs_type_game_difficulty, 0, hs_evaluate_game_difficulty, NULL, 0 };

/* [470-472] Scripts can focus the game on an object or on the cluster containing a camera point.
   A missing object or a point outside the map clears the focus. */
// @retail 0x2a8dc0
void __stdcall hs_game_focus_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long object_index = arguments[0];
		s_game_options_view *options = g_current_game_options;
		if (object_index == NONE)
		{
			options->focus_type = 0;
		}
		else
		{
			options->focus_object_index = object_index;
			options->focus_type = 1;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_game_focus_object_signature = { _hs_type_void, 0, hs_game_focus_object, NULL, 1, { _hs_type_object } };

void game_focus_point_set(short point_index);

// @retail 0x2a8e30
void __stdcall hs_game_focus_point(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		game_focus_point_set(*(short *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_game_focus_point_signature = { _hs_type_void, 0, hs_game_focus_point, NULL, 1, { _hs_type_cutscene_camera_point } };

// @retail 0x2a8e70
void __stdcall hs_game_clear_focus(short function_index, long thread_index, bool initialize)
{
	g_current_game_options->focus_type = 0;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_game_clear_focus_signature = { _hs_type_void, 0, hs_game_clear_focus, NULL, 0 };

/* [473] Resets zoom for all four local player slots. */
// @retail 0x2a8e90
void __stdcall hs_players_reset_zoom(short function_index, long thread_index, bool initialize)
{
	for (long i = 0; i < 4; i++)
	{
		s_player_control_view *entry = &g_player_control_globals->entries[i];
		entry->index = NONE;
		entry->flag = false;
	}
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_players_reset_zoom_signature = { _hs_type_void, 0, hs_players_reset_zoom, NULL, 0 };

/* [474, 475] Local players share the control switch.
   A separate flag allows looking while other controls are disabled. */
// @retail 0x2a8ee0
void __stdcall hs_players_enable_control(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		((s_local_player_flags_view *)g_local_player_assignments)->control_disabled = !*(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_players_enable_control_signature = { _hs_type_void, 0, hs_players_enable_control, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a8f30
void __stdcall hs_players_allow_look_only(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		((s_local_player_flags_view *)g_local_player_assignments)->allows_look_only = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_player_look_only_signature = { _hs_type_void, 0, hs_players_allow_look_only, NULL, 1, { _hs_type_boolean } };

/* [476, 477] Any player can satisfy either test, but the
   flashlight or camouflage must have reached full strength. */
// @retail 0x2a8f80
void __stdcall hs_player_has_flashlight_on(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = players_any_flashlight_is_on();
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_flashlight_query_signature = { _hs_type_boolean, 0, hs_player_has_flashlight_on, NULL, 0 };

// @retail 0x2a8fa0
void __stdcall hs_player_is_fully_camouflaged(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = players_any_is_fully_camouflaged();
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_camouflage_query_signature = { _hs_type_boolean, 0, hs_player_is_fully_camouflaged, NULL, 0 };

/* [478] The script receives the requested setting. The stored bit blocks looking when set. */
// @retail 0x2a8fc0
void __stdcall hs_player_enable_look(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool value = *(bool *)&arguments[0];
		dword *flags = &g_player_control_globals->look_restrictions;
		SET_FLAG(*flags, 0, !value);
		*(bool *)&result = value;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_player_enable_look_signature = { _hs_type_boolean, 0, hs_player_enable_look, NULL, 1, { _hs_type_boolean } };

/* [479] Clears the action history and suppression flags. Locks for buttons still held survive this reset. */
// @retail 0x2a9020
void __stdcall hs_player_reset_actions(short function_index, long thread_index, bool initialize)
{
	s_player_control_globals_view *globals = g_player_control_globals;
	globals->action_mask = 0;
	globals->suppression_mask = 0;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_player_reset_actions_signature = { _hs_type_void, 0, hs_player_reset_actions, NULL, 0 };

/* [480-487] These tests read actions recorded since the last reset. Checking an action leaves its bit set. */
// @retail 0x2a9040
void __stdcall hs_player_has_requested_jump(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_requested_jump);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_jump_query_signature = { _hs_type_boolean, 0, hs_player_has_requested_jump, NULL, 0 };

// @retail 0x2a9070
void __stdcall hs_player_has_trigger_input(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_trigger_input);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_trigger_query_signature = { _hs_type_boolean, 0, hs_player_has_trigger_input, NULL, 0 };

// @retail 0x2a90a0
void __stdcall hs_player_has_requested_grenade(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_requested_grenade);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_grenade_throw_signature = { _hs_type_boolean, 0, hs_player_has_requested_grenade, NULL, 0 };

// @retail 0x2a90d0
void __stdcall hs_player_has_toggled_light(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_toggled_flashlight);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_light_toggle_signature = { _hs_type_boolean, 0, hs_player_has_toggled_light, NULL, 0 };

// @retail 0x2a9100
void __stdcall hs_player_has_requested_zoom(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_requested_zoom);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_zoom_request_signature = { _hs_type_boolean, 0, hs_player_has_requested_zoom, NULL, 0 };

// @retail 0x2a9130
void __stdcall hs_player_has_switched_weapon(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_requested_weapon_switch);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_weapon_switch_signature = { _hs_type_boolean, 0, hs_player_has_switched_weapon, NULL, 0 };

// @retail 0x2a9160
void __stdcall hs_player_has_switched_grenade(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_requested_grenade_switch);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_grenade_switch_signature = { _hs_type_boolean, 0, hs_player_has_switched_grenade, NULL, 0 };

// @retail 0x2a9190
void __stdcall hs_player_has_requested_melee(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_requested_melee);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_melee_query_signature = { _hs_type_boolean, 0, hs_player_has_requested_melee, NULL, 0 };

/* [488-490] Checking interaction, confirm or cancel also blocks that input.
   A held button stays blocked after the script resets the action flags until the player releases it. */
// @retail 0x2a91c0
void __stdcall hs_player_has_primary_interaction(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_player_control_globals_view *globals = g_player_control_globals;
	globals->suppression_flags.has_requested_interaction = true;
	globals->bitsc.has_requested_interaction = true;
	*(bool *)&result = TEST_FIELD_BIT(globals->action_flags.has_requested_interaction);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_primary_interaction_signature = { _hs_type_boolean, 0, hs_player_has_primary_interaction, NULL, 0 };

// @retail 0x2a9200
void __stdcall hs_player_has_confirm_input(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_player_control_globals_view *globals = g_player_control_globals;
	globals->suppression_flags.has_confirmed = true;
	globals->bitsc.has_confirmed = true;
	*(bool *)&result = TEST_FIELD_BIT(globals->action_flags.has_confirmed);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_confirm_query_signature = { _hs_type_boolean, 0, hs_player_has_confirm_input, NULL, 0 };

// @retail 0x2a9240
void __stdcall hs_player_has_cancel_input(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_player_control_globals_view *globals = g_player_control_globals;
	globals->suppression_flags.has_cancelled = true;
	globals->bitsc.has_cancelled = true;
	*(bool *)&result = TEST_FIELD_BIT(globals->action_flags.has_cancelled);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_cancel_query_signature = { _hs_type_boolean, 0, hs_player_has_cancel_input, NULL, 0 };

/* [491-494] In the input record, yaw measures up and down and
   pitch measures left and right. Positive values mean up and left. */
// @retail 0x2a9280
void __stdcall hs_player_has_positive_yaw(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_looked_up);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_positive_yaw_signature = { _hs_type_boolean, 0, hs_player_has_positive_yaw, NULL, 0 };

// @retail 0x2a92b0
void __stdcall hs_player_has_negative_yaw(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_looked_down);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_negative_yaw_signature = { _hs_type_boolean, 0, hs_player_has_negative_yaw, NULL, 0 };

// @retail 0x2a92e0
void __stdcall hs_player_has_positive_pitch(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_turned_left);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_positive_pitch_signature = { _hs_type_boolean, 0, hs_player_has_positive_pitch, NULL, 0 };

// @retail 0x2a9310
void __stdcall hs_player_has_negative_pitch(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_turned_right);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_negative_pitch_signature = { _hs_type_boolean, 0, hs_player_has_negative_pitch, NULL, 0 };

/* [495, 496] Bits 10 through 13 cover the four look directions. Bits 14 through 17 cover movement. */
// @retail 0x2a9340
void __stdcall hs_player_has_looked(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = (g_player_control_globals->action_mask & 0x3c00) != 0;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_look_query_signature = { _hs_type_boolean, 0, hs_player_has_looked, NULL, 0 };

// @retail 0x2a9370
void __stdcall hs_player_has_moved(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = (g_player_control_globals->action_mask & 0x3c000) != 0;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_movement_query_signature = { _hs_type_boolean, 0, hs_player_has_moved, NULL, 0 };

/* [497, 498] The input record uses the left and right trigger fields for the Start and Back buttons. */
// @retail 0x2a93a0
void __stdcall hs_player_has_left_trigger(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_pressed_start);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_left_trigger_signature = { _hs_type_boolean, 0, hs_player_has_left_trigger, NULL, 0 };

// @retail 0x2a93d0
void __stdcall hs_player_has_right_trigger(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.has_pressed_back);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_right_trigger_signature = { _hs_type_boolean, 0, hs_player_has_right_trigger, NULL, 0 };

real player_control_get_look_pitch(void);

extern real const g_player_look_pitch_threshold;
real g_player_look_test_pitch = g_player_look_pitch_threshold;

/* [499, 500] These test the first local player's actual view angle above or below the horizon.
   The default threshold is 15 degrees in either direction. */
// @retail 0x2a9400
void __stdcall hs_player_is_looking_up(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = player_control_get_look_pitch() >= g_player_look_test_pitch;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_looking_up_signature = { _hs_type_boolean, 0, hs_player_is_looking_up, NULL, 0 };

// @retail 0x2a9430
void __stdcall hs_player_is_looking_down(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = -player_control_get_look_pitch() >= g_player_look_test_pitch;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_looking_down_signature = { _hs_type_boolean, 0, hs_player_is_looking_down, NULL, 0 };

inline void flag_set(dword &flags, long bit, bool value)
{
	flags = value ? (flags | FLAG(bit)) : (flags & ~FLAG(bit));
}

// [501, 502] Both block horizontal turning. The input code forces the vertical component,
// called yaw here, to be positive or negative. Positive takes precedence if both flags are set.
// @retail 0x2a9470
void __stdcall hs_player_force_positive_yaw(short function_index, long thread_index, bool initialize)
{
	s_player_control_globals_view *globals = g_player_control_globals;
	flag_set(globals->input_lock_mask, 12, true);
	flag_set(globals->input_lock_mask, 13, true);
	globals->action_mask |= FLAG(21);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_force_positive_yaw_signature = { _hs_type_void, 0, hs_player_force_positive_yaw, NULL, 0 };

// @retail 0x2a94b0
void __stdcall hs_player_force_negative_yaw(short function_index, long thread_index, bool initialize)
{
	s_player_control_globals_view *globals = g_player_control_globals;
	flag_set(globals->input_lock_mask, 12, true);
	flag_set(globals->input_lock_mask, 13, true);
	globals->action_mask |= FLAG(22);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_force_negative_yaw_signature = { _hs_type_void, 0, hs_player_force_negative_yaw, NULL, 0 };

/* [503] Releases both horizontal directions. The action reset clears the forced vertical direction. */
// @retail 0x2a94f0
void __stdcall hs_player_unlock_pitch(short function_index, long thread_index, bool initialize)
{
	s_player_control_globals_view *globals = g_player_control_globals;
	flag_set(globals->input_lock_mask, 12, false);
	flag_set(globals->input_lock_mask, 13, false);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_player_unlock_pitch_signature = { _hs_type_void, 0, hs_player_unlock_pitch, NULL, 0 };

/* [504, 505] The zoom field records vertical stick input before the player's look inversion is applied. */
// @retail 0x2a9520
void __stdcall hs_player_has_positive_zoom(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.was_stick_pushed_up);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_positive_zoom_signature = { _hs_type_boolean, 0, hs_player_has_positive_zoom, NULL, 0 };

// @retail 0x2a9550
void __stdcall hs_player_has_negative_zoom(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = TEST_FIELD_BIT(g_player_control_globals->action_flags.was_stick_pushed_down);
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_player_negative_zoom_signature = { _hs_type_boolean, 0, hs_player_has_negative_zoom, NULL, 0 };

/* [510] Returns the index of the currently loaded structure. */
// @retail 0x2a95c0
void __stdcall hs_evaluate_current_bsp(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(short *)&result = g_scenario_loaded_structure;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_current_bsp_signature = { _hs_type_short_integer, 0, hs_evaluate_current_bsp, NULL, 0 };

/* Stores the color in g_screen_fade_color and starts the timer in g_camera_effects_globals.
   Scripts count 30 ticks per second and the timer counts game ticks. */
inline void point_timer_start(real x, real y, real z, short script_ticks)
{
	g_screen_fade_color.x = x;
	g_screen_fade_color.y = y;
	g_screen_fade_color.z = z;
	g_camera_effects_globals->duration = (short)game_seconds_to_ticks_round((real)script_ticks * (1.0f / 30.0f));
	g_camera_effects_globals->reverse = true;
	g_camera_effects_globals->start_time = g_game_time_globals->game_time;
}

void screen_fade_from_color(real x, short seconds, real y, real z);

void game_time_clock_blend_rates(real initial_speed, real speed, real duration);

/* [530] Blends from the initial game speed to the target over seconds of real time.
   Both speeds are limited to the range 0.2 to 5. */
// @retail 0x2a95f0
void __stdcall hs_game_ramp_speed(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		game_time_clock_blend_rates(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_game_speed_ramp_signature = { _hs_type_void, 0, hs_game_ramp_speed, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };

/* [552, 553] Fades from or to the supplied red, green and blue values.
   The duration is in thirtieths of a second. */
// @retail 0x2a9640
void __stdcall hs_screen_fade_from_color(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		screen_fade_from_color(*(real *)&arguments[0], *(short *)&arguments[3], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_fade_from_color_signature = { _hs_type_void, 0, hs_screen_fade_from_color, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_short_integer } };

// @retail 0x2a9690
void __stdcall hs_screen_fade_to_color(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		point_timer_start(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2], *(short *)&arguments[3]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_fade_to_color_signature = { _hs_type_void, 0, hs_screen_fade_to_color, NULL, 4, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_short_integer } };

/* [554, 555] Starting a cutscene takes control from players, silences AI, deletes projectiles
   and shows the letterbox. Ending it restores control and voices and clears the screen effects. */
// @retail 0x2a9740
void __stdcall hs_cutscene_begin(short function_index, long thread_index, bool initialize)
{
	cutscene_begin();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_begin_signature = { _hs_type_void, 0, hs_cutscene_begin, NULL, 0 };

// @retail 0x2a9760
void __stdcall hs_cutscene_end(short function_index, long thread_index, bool initialize)
{
	cutscene_end();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_end_signature = { _hs_type_void, 0, hs_cutscene_end, NULL, 0 };

/* [556, 557] These switches let players revert during a cutscene or revoke that permission. */
// @retail 0x2a9780
void __stdcall hs_cutscene_allow_revert(short function_index, long thread_index, bool initialize)
{
	((s_hs_cutscene_state *)g_cutscene_globals)->allows_player_revert = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_allow_revert_signature = { _hs_type_void, 0, hs_cutscene_allow_revert, NULL, 0 };

// @retail 0x2a97a0
void __stdcall hs_cutscene_block_revert(short function_index, long thread_index, bool initialize)
{
	((s_hs_cutscene_state *)g_cutscene_globals)->allows_player_revert = false;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_block_revert_signature = { _hs_type_void, 0, hs_cutscene_block_revert, NULL, 0 };

/* [558, 559] The usual switch lets the letterbox fade.
   The immediate form also sets the fade to its endpoint. */
// @retail 0x2a97c0
void __stdcall hs_cutscene_set_letterbox(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		((s_hs_cutscene_state *)g_cutscene_globals)->shows_letterbox = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cutscene_set_letterbox_signature = { _hs_type_void, 0, hs_cutscene_set_letterbox, NULL, 1, { _hs_type_boolean } };

// @retail 0x2a9810
void __stdcall hs_cutscene_snap_letterbox(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool value = *(bool *)&arguments[0];
		s_hs_cutscene_state *state = (s_hs_cutscene_state *)g_cutscene_globals;
		state->shows_letterbox = value;
		state->letterbox_fade = value ? 1.0f : 0.0f;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cutscene_snap_letterbox_signature = { _hs_type_void, 0, hs_cutscene_snap_letterbox, NULL, 1, { _hs_type_boolean } };

/* [560, 561] The optional delay before a title appears is in seconds.
   A title is dropped when all four slots are occupied. */
// @retail 0x2a9870
void __stdcall hs_cutscene_show_title(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		cutscene_title_show(*(short *)&arguments[0], 0.0f);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cutscene_show_title_signature = { _hs_type_void, 0, hs_cutscene_show_title, NULL, 1, { _hs_type_cutscene_title } };

// @retail 0x2a98c0
void __stdcall hs_cutscene_schedule_title(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		cutscene_title_show(*(short *)&arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cutscene_schedule_title_signature = { _hs_type_void, 0, hs_cutscene_schedule_title, NULL, 2, { _hs_type_cutscene_title, _hs_type_real } };

/* [562] Controls whether object placement is skipped during the cutscene. */
// @retail 0x2a9910
void __stdcall hs_cutscene_skip_object_placement(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		((s_hs_cutscene_state *)g_cutscene_globals)->skips_object_placement = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cutscene_skip_placement_signature = { _hs_type_void, 0, hs_cutscene_skip_object_placement, NULL, 1, { _hs_type_boolean } };

void cutscene_subtitle_show(long string_handle, real seconds);

/* [563] A subtitle stays up for the requested number of seconds, then fades out over another 1.5 seconds. */
// @retail 0x2a9960
void __stdcall hs_cutscene_show_subtitle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		cutscene_subtitle_show(arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_cutscene_show_subtitle_signature = { _hs_type_void, 0, hs_cutscene_show_subtitle, NULL, 2, { _hs_type_string_id, _hs_type_real } };

/* [566] Finishing a campaign map records progress and requests the next map or the main menu. */
// @retail 0x2a99b0
void __stdcall hs_game_finish(short function_index, long thread_index, bool initialize)
{
	game_finish();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_game_finish_signature = { _hs_type_void, 0, hs_game_finish, NULL, 0 };

void game_revert_countdown_set(bool start);

/* [567] Starts or stops the five-second countdown to the last checkpoint. */
// @retail 0x2a99d0
void __stdcall hs_game_set_revert_countdown(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		game_revert_countdown_set(*(bool *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_game_revert_countdown_signature = { _hs_type_void, 0, hs_game_set_revert_countdown, NULL, 1, { _hs_type_boolean } };

/* [568] Requests a revert with cinematic music and revert sounds preserved. */
// @retail 0x2a9a10
void __stdcall hs_game_request_revert(short function_index, long thread_index, bool initialize)
{
	main_globals.revert_pending = true;
	main_globals.preserves_cinematic_music = true;
	main_globals.preserves_revert_sounds = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_game_request_revert_signature = { _hs_type_void, 0, hs_game_request_revert, NULL, 0 };

/* [569] Only a cooperative campaign passes this test. */
// @retail 0x2a9a30
void __stdcall hs_game_is_campaign_shared(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_game_options_view *options = g_current_game_options;
	*(bool *)&result = options->state == 1 && options->is_cooperative;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_game_shared_campaign_signature = { _hs_type_boolean, 0, hs_game_is_campaign_shared, NULL, 0 };

/* [570] Returns flag130 from the current game options, regardless of game mode. */
// @retail 0x2a9a70
void __stdcall function_2a9a70(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = g_current_game_options->flag130;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_command_570_signature = { _hs_type_boolean, 0, function_2a9a70, NULL, 0 };

/* A request only advances the checkpoint sequence.
   Repeating the same stage leaves its timer and safety checks intact. */
inline void sequence_start_stage(long stage)
{
	if (g_checkpoint_sequence_globals.stage < stage)
	{
		g_checkpoint_sequence_globals.stage = stage;
		g_checkpoint_sequence_globals.retry_delay_ticks = 0;
		g_checkpoint_sequence_globals.start_time = g_game_time_globals->game_time;
		g_checkpoint_sequence_globals.safe_check_count = 0;
	}
}

/* [571] A change in the light switch starts a timed transition.
   Repeating the setting leaves its start time intact. */
// @retail 0x2a9aa0
void __stdcall hs_lights_set_switch(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_light_globals *globals = g_light_globals;
		bool value = *(bool *)&arguments[0];
		if (globals->is_switched_on != value)
		{
			globals->is_switched_on = value;
			globals->switch_start_time = g_current_game_options && g_current_game_options->is_running ? g_game_time_globals->game_time : 0;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_lights_set_switch_signature = { _hs_type_void, 0, hs_lights_set_switch, NULL, 1, { _hs_type_boolean } };

/* Queues a saved game file for loading by the main loop. The stored name is always terminated. */
inline void core_load_name(char const *name)
{
	main_globals.core_load_pending = true;
	strncpy(main_globals.core_file_name, name, sizeof(main_globals.core_file_name));
	main_globals.core_file_name[sizeof(main_globals.core_file_name) - 1] = 0;
}

/* [576, 577] The default save file is named "core". Scripts can also supply a file name. */
// @retail 0x2a9b20
void __stdcall hs_game_load_default_core(short function_index, long thread_index, bool initialize)
{
	core_load_name("core");
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_load_default_core_signature = { _hs_type_void, 0, hs_game_load_default_core, NULL, 0 };

// @retail 0x2a9b50
void __stdcall hs_game_load_named_core(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		core_load_name((char const *)arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_load_named_core_signature = { _hs_type_void, 0, hs_game_load_named_core, NULL, 1, { _hs_type_string } };

/* [585-587] The first query tests whether the game can save and the last checks for combat.
   Entry 586 checks only for projectiles and dead local players. Either blocks the checkpoint. */
// @retail 0x2a9bb0
void __stdcall hs_checkpoint_can_save(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = checkpoint_can_save();
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_checkpoint_can_save_signature = { _hs_type_boolean, 0, hs_checkpoint_can_save, NULL, 0 };

// @retail 0x2a9bd0
void __stdcall hs_checkpoint_is_projectile_clear(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	long value;
	*(bool *)&result = !projectile_find_first(&value) && !((s_local_player_flags_view *)g_local_player_assignments)->any_player_dead;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_checkpoint_projectile_check_signature = { _hs_type_boolean, 0, hs_checkpoint_is_projectile_clear, NULL, 0 };

// @retail 0x2a9c10
void __stdcall hs_checkpoint_is_combat_clear(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = checkpoint_is_combat_clear();
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_checkpoint_combat_check_signature = { _hs_type_boolean, 0, hs_checkpoint_is_combat_clear, NULL, 0 };

/* [588-591] A normal checkpoint request waits up to eight seconds for safety. Stage 0 cancels it, stage
   2 waits indefinitely and stage 3 skips safety checks. All save stages here wait for cutscenes to end. */
// @retail 0x2a9c30
void __stdcall hs_checkpoint_request(short function_index, long thread_index, bool initialize)
{
	sequence_start_stage(1);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_checkpoint_request_signature = { _hs_type_void, 0, hs_checkpoint_request, NULL, 0 };

// @retail 0x2a9c70
void __stdcall hs_checkpoint_cancel(short function_index, long thread_index, bool initialize)
{
	g_checkpoint_sequence_globals.stage = 0;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_checkpoint_cancel_signature = { _hs_type_void, 0, hs_checkpoint_cancel, NULL, 0 };

// @retail 0x2a9c90
void __stdcall hs_checkpoint_wait_until_safe(short function_index, long thread_index, bool initialize)
{
	sequence_start_stage(2);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_checkpoint_wait_signature = { _hs_type_void, 0, hs_checkpoint_wait_until_safe, NULL, 0 };

// @retail 0x2a9cd0
void __stdcall hs_checkpoint_force(short function_index, long thread_index, bool initialize)
{
	sequence_start_stage(3);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_checkpoint_force_signature = { _hs_type_void, 0, hs_checkpoint_force, NULL, 0 };

/* [592, 593] A checkpoint is pending during the sequence or while a map save is requested.
   It is current only if its saved game time matches this tick. */
// @retail 0x2a9d10
void __stdcall hs_checkpoint_is_pending(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	bool active = false;
	if (main_globals.save_map || g_checkpoint_sequence_globals.stage != 0)
		active = true;
	*(bool *)&result = active;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_checkpoint_is_pending_signature = { _hs_type_boolean, 0, hs_checkpoint_is_pending, NULL, 0 };

// @retail 0x2a9d40
void __stdcall hs_checkpoint_is_current(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = game_state_globals.game_time == g_game_time_globals->game_time;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_checkpoint_is_current_signature = { _hs_type_boolean, 0, hs_checkpoint_is_current, NULL, 0 };

inline s_looping_sound_script_view *looping_sound_get(long sound_index)
{
	return (s_looping_sound_script_view *)g_object_looping_sounds->data + (sound_index & 0xffff);
}

inline void looping_sound_set_scale(long tag_index, real scale)
{
	if (tag_index != NONE)
	{
		long sound_index = looping_sound_find_by_tag(tag_index);
		if (sound_index != NONE)
		{
			s_looping_sound_script_view *element = looping_sound_get(sound_index);
			element->scale = real_pin(scale, 0.0f, 1.0f);
		}
	}
}

void sound_definition_request_first_chunk(long definition_index);

/* [595] Requests only the first chunk so the sound can start before all its data is loaded. */
// @retail 0x2a9d70
void __stdcall hs_sound_request_first_chunk(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_definition_request_first_chunk(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_preload_signature = { _hs_type_void, 0, hs_sound_request_first_chunk, NULL, 1, { _hs_type_sound } };

/* [597-599] The basic sound and the labeled permutation use default gains.
   The version with explicit gains converts each one to decibels before playback. */
// @retail 0x2a9e00
void __stdcall hs_sound_play_impulse(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_impulse_slot_play_permutation(arguments[0], arguments[1], *(real *)&arguments[2], g_sound_source_default_gain, g_sound_source_default_gain, NONE, 0);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_play_impulse_signature = { _hs_type_void, 0, hs_sound_play_impulse, NULL, 3, { _hs_type_sound, _hs_type_object, _hs_type_real } };

/* Converts a linear gain from 0 to 1 into decibels from -64 to 0 and returns the bits of the result. */
long sound_gain_to_decibels(real gain);

// @retail 0x2a9e60
void __stdcall hs_sound_play_with_gains(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		struct { long fourth, fifth; } gains;
		gains.fifth = sound_gain_to_decibels(*(real *)&arguments[4]);
		gains.fourth = sound_gain_to_decibels(*(real *)&arguments[3]);
		sound_impulse_slot_play_permutation(arguments[0], arguments[1], *(real *)&arguments[2], gains.fourth, gains.fifth, NONE, 0);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_impulse_gains_signature = { _hs_type_void, 0, hs_sound_play_with_gains, NULL, 5, { _hs_type_sound, _hs_type_object, _hs_type_real, _hs_type_real, _hs_type_real } };

// @retail 0x2a9ed0
void __stdcall hs_sound_play_labeled_impulse(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_impulse_slot_play_permutation(arguments[0], arguments[1], *(real *)&arguments[2], g_sound_source_default_gain, g_sound_source_default_gain, arguments[3], 0);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_labeled_impulse_signature = { _hs_type_void, 0, hs_sound_play_labeled_impulse, NULL, 4, { _hs_type_sound, _hs_type_object, _hs_type_real, _hs_type_string_id } };

long sound_impulse_tag_time_left(long datum_index);
long sound_impulse_get_remaining_ticks(long datum_index, long seconds);
void looping_sound_stop_by_tag(long tag_index);
void looping_sound_stop_tag_quickly(long tag_index);

/* [600-602] Remaining time is in thirtieths of a second. The interval starts with playback
   and comes from the tag, a script duration in the same units or the playing permutation. */
// @retail 0x2a9f30
void __stdcall hs_sound_time_left(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, sound_impulse_tag_time_left(arguments[0]));
}

extern s_hs_builtin_signature const g_hs_sound_time_left_signature = { _hs_type_long_integer, 0, hs_sound_time_left, NULL, 1, { _hs_type_sound } };

// @retail 0x2a9f70
void __stdcall hs_sound_interval_remaining(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long seconds = arguments[1];
		long datum_index = arguments[0];
		long ticks = sound_impulse_get_remaining_ticks(datum_index, seconds);
		long rounded = real_to_long((real)ticks * g_game_time_globals->rate * 30.0f);
		hs_thread_return_value(thread_index, rounded);
	}
}

extern s_hs_builtin_signature const g_hs_sound_interval_remaining_signature = { _hs_type_long_integer, 0, hs_sound_interval_remaining, NULL, 2, { _hs_type_sound, _hs_type_long_integer } };

void sound_impulse_slot_fade_and_release(long datum_index);
void sound_play_at_camera_angle(long tag_index, real angle, real scale);

long sound_impulse_permutation_time_left(long sound_index);

// @retail 0x2a9fe0
void __stdcall hs_sound_permutation_time_left(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, sound_impulse_permutation_time_left(arguments[0]));
}

extern s_hs_builtin_signature const g_hs_sound_permutation_time_signature = { _hs_type_long_integer, 0, hs_sound_permutation_time_left, NULL, 1, { _hs_type_sound } };

/* [603] Fades out the sound with this tag and frees its playback slot. */
// @retail 0x2aa020
void __stdcall hs_sound_end_tagged(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_impulse_slot_fade_and_release(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_end_impulse_signature = { _hs_type_void, 0, hs_sound_end_tagged, NULL, 1, { _hs_type_sound } };

/* [604] The angle is in degrees from the first local player's camera direction.
   The sound plays at its minimum distance. */
// @retail 0x2aa060
void __stdcall hs_sound_play_at_angle(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_play_at_camera_angle(arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_angular_playback_signature = { _hs_type_void, 0, hs_sound_play_at_angle, NULL, 3, { _hs_type_sound, _hs_type_real, _hs_type_real } };

/* [606-608] A loop can play on an object. The normal stop lets
   the loop end and the quick stop requests a ten-millisecond fade. */
// @retail 0x2aa0f0
void __stdcall hs_looping_sound_start(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_start_by_tag(arguments[0], arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_looping_sound_start_signature = { _hs_type_void, 0, hs_looping_sound_start, NULL, 3, { _hs_type_looping_sound, _hs_type_object, _hs_type_real } };

// @retail 0x2aa140
void __stdcall hs_looping_sound_request_normal_loop_end(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_stop_by_tag(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_looping_sound_stop_signature = { _hs_type_void, 0, hs_looping_sound_request_normal_loop_end, NULL, 1, { _hs_type_looping_sound } };

// @retail 0x2aa180
void __stdcall hs_looping_sound_stop_quickly(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_stop_tag_quickly(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_looping_sound_fadeout_signature = { _hs_type_void, 0, hs_looping_sound_stop_quickly, NULL, 1, { _hs_type_looping_sound } };

/* [609, 610] A running loop accepts a scale from 0 to 1. Bit 4 selects its alternate playback. */
// @retail 0x2aa1c0
void __stdcall hs_looping_sound_set_scale(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_set_scale(arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_looping_sound_scale_signature = { _hs_type_void, 0, hs_looping_sound_set_scale, NULL, 2, { _hs_type_looping_sound, _hs_type_real } };

inline void looping_sound_set_flag4(long tag_index, bool value)
{
	if (tag_index != NONE)
	{
		long sound_index = looping_sound_find_by_tag(tag_index);
		if (sound_index != NONE)
		{
			word *flags = &looping_sound_get(sound_index)->flags;
			SET_FLAG(*flags, 4, value);
		}
	}
}

// @retail 0x2aa240
void __stdcall hs_looping_sound_set_alternate(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_set_flag4(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_looping_sound_alternate_signature = { _hs_type_void, 0, hs_looping_sound_set_alternate, NULL, 2, { _hs_type_looping_sound, _hs_type_boolean } };

inline void sound_classes_fade_script_ticks(char const *name, real gain, short ticks)
{
	real *gain_reference = &gain;
	sound_classes_fade_by_name(name, *(long *)gain_reference, (real)ticks * (1.0f / 30.0f));
}

/* [615, 616] Fades every sound class whose name contains the supplied text.
   The target is linear gain or decibels and the duration is in ticks at 30 per second. */
// @retail 0x2aa2c0
void __stdcall hs_sound_class_fade_gain(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long gain = sound_gain_to_decibels(*(real *)&arguments[1]);
		sound_classes_fade_script_ticks((char const *)arguments[0], *(real *)&gain, *(short *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_class_gain_signature = { _hs_type_void, 0, hs_sound_class_fade_gain, NULL, 3, { _hs_type_string, _hs_type_real, _hs_type_short_integer } };

// @retail 0x2aa330
void __stdcall hs_sound_class_fade_decibels(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_classes_fade_script_ticks((char const *)arguments[0], *(real *)&arguments[1], *(short *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_class_decibels_signature = { _hs_type_void, 0, hs_sound_class_fade_decibels, NULL, 3, { _hs_type_string, _hs_type_real, _hs_type_short_integer } };

/* [617] Controls ambience ducking for every sound class whose name contains the supplied text. */
// @retail 0x2aa3a0
void __stdcall hs_sound_class_set_ducking(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_classes_set_ducking((char const *)arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_class_ducking_signature = { _hs_type_void, 0, hs_sound_class_set_ducking, NULL, 2, { _hs_type_string, _hs_type_boolean } };

void sound_effect_start_script_track(long label);

/* [619, 620] Starting an effect uses only the label and ignores the supplied scale.
   A later scale change applies only if the same effect is playing. */
// @retail 0x2aa3f0
void __stdcall hs_sound_effect_start(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_effect_start_script_track(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_effect_start_signature = { _hs_type_void, 0, hs_sound_effect_start, NULL, 2, { _hs_type_string_id, _hs_type_real } };

// @retail 0x2aa430
void __stdcall hs_sound_effect_set_scale(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_script_sound_track_view *state = (s_script_sound_track_view *)g_sound_effect_tracks;
		if (state->has_playing_effect && state->label == arguments[0])
			state->playback_strength = *(real *)&arguments[1];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_effect_scale_signature = { _hs_type_void, 0, hs_sound_effect_set_scale, NULL, 2, { _hs_type_string_id, _hs_type_real } };

void vehicle_set_fixed_motion(long vehicle_index, bool set);

/* [621] Switching fixed motion rebuilds the vehicle's physics bodies.
   Fixed motion bypasses the usual update for that vehicle type. */
// @retail 0x2aa480
void __stdcall hs_vehicle_set_fixed_motion(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		vehicle_set_fixed_motion(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_fixed_motion_signature = { _hs_type_void, 0, hs_vehicle_set_fixed_motion, NULL, 2, { _hs_type_vehicle, _hs_type_boolean } };

/* [622] Returns the vehicle's value_3ac field, or zero when there is no vehicle. */
// @retail 0x2aa4c0
void __stdcall function_2aa4c0(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long vehicle_index = arguments[0];
		long result = 0;
		if (vehicle_index != NONE)
			result = ((s_vehicle *)object_get(vehicle_index))->value_3ac;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_command_622_signature = { _hs_type_long_integer, 0, function_2aa4c0, NULL, 1, { _hs_type_vehicle } };

/* [623] Only bipeds accept this request. Bit 6 requests death without a reaction.
   Unit flag 27 also marks a hit on a lethal region. */
// @retail 0x2aa520
void __stdcall hs_biped_request_ragdoll_death(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0];
		if (unit_index != NONE)
		{
			s_object *object = object_try_get(unit_index, 1);
			if (object)
			{
				word *flags = &object->vitality_status;
				*flags |= FLAG(6);
				((s_unit *)object)->unit_flag27 = true;
				object_wake_with_parents(unit_index);
			}
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_biped_ragdoll_death_signature = { _hs_type_void, 0, hs_biped_request_ragdoll_death, NULL, 1, { _hs_type_unit } };

/* [624] Fades the whole HUD to the target opacity over the given seconds.
   Zero seconds changes it immediately. */
// @retail 0x2aa590
void __stdcall hs_hud_fade(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		new_hud_fade_start(*(real *)&arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_fade_signature = { _hs_type_void, 0, hs_hud_fade, NULL, 2, { _hs_type_real, _hs_type_real } };

/* [625-627] The HUD, tutorial and message switches each return the setting just applied. */
// @retail 0x2aa5e0
void __stdcall hs_hud_set_visible(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool value = *(bool *)&arguments[0];
		g_new_hud_state->is_visible = value;
		*(bool *)&result = value;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_hud_visibility_signature = { _hs_type_boolean, 0, hs_hud_set_visible, NULL, 1, { _hs_type_boolean } };

// @retail 0x2aa640
void __stdcall hs_hud_enable_tutorials(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool value = *(bool *)&arguments[0];
		((s_hud_script_flags *)g_hud_visibility_flags)->tutorials_enabled = value;
		*(bool *)&result = value;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_hud_enable_tutorials_signature = { _hs_type_boolean, 0, hs_hud_enable_tutorials, NULL, 1, { _hs_type_boolean } };

// @retail 0x2aa6a0
void __stdcall hs_hud_enable_messages(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool value = *(bool *)&arguments[0];
		((s_hud_script_flags *)g_hud_visibility_flags)->messages_enabled = value;
		*(bool *)&result = value;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_hud_enable_messages_signature = { _hs_type_boolean, 0, hs_hud_enable_messages, NULL, 1, { _hs_type_boolean } };

/* [628, 629] Enabling the tutorial highlight starts the timer once.
   The restart command only works while the highlight is on. */
// @retail 0x2aa700
void __stdcall hs_hud_set_tutorial_highlight(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		bool value = *(bool *)&arguments[0];
		s_hud_state_view *hud = (s_hud_state_view *)g_hud_state;
		if (value && !hud->tutorial_highlight_enabled)
			hud->highlight_start_time = g_game_time_globals->game_time;
		hud->tutorial_highlight_enabled = value;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_tutorial_highlight_signature = { _hs_type_void, 0, hs_hud_set_tutorial_highlight, NULL, 1, { _hs_type_boolean } };

// @retail 0x2aa770
void __stdcall hs_hud_restart_tutorial_highlight(short function_index, long thread_index, bool initialize)
{
	s_hud_state_view *hud = (s_hud_state_view *)g_hud_state;
	if (hud->tutorial_highlight_enabled)
		hud->highlight_start_time = g_game_time_globals->game_time;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_hud_highlight_restart_signature = { _hs_type_void, 0, hs_hud_restart_tutorial_highlight, NULL, 0 };

/* [630-632] Selecting hint text, using that text in place of
   the usual hint and allowing hints are independent settings. */
// @retail 0x2aa7a0
void __stdcall hs_hud_override_hint(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		((s_player_hint_script_view *)g_player_request_globals)->override_enabled = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_hint_override_signature = { _hs_type_void, 0, hs_hud_override_hint, NULL, 1, { _hs_type_boolean } };

// @retail 0x2aa7f0
void __stdcall hs_hud_set_hint_text(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		((s_player_hint_script_view *)g_player_request_globals)->override_text_id = arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_hint_text_signature = { _hs_type_void, 0, hs_hud_set_hint_text, NULL, 1, { _hs_type_string_id } };

// @retail 0x2aa840
void __stdcall hs_hud_enable_hints(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		((s_player_hint_script_view *)g_player_request_globals)->hints_enabled = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_enable_hints_signature = { _hs_type_void, 0, hs_hud_enable_hints, NULL, 1, { _hs_type_boolean } };

inline void point_timer_set_point(real x, real y, real z)
{
	s_game_speed *state = g_camera_effects_globals;
	state->point.x = x;
	state->point.y = y;
	state->point.z = z;
}

/* [633-635] The light or camouflage button hint and the crouch hint go to all local players.
   The priority version of the button hint replaces any active hint. */
// @retail 0x2aa890
void __stdcall hs_hud_request_toggle_hint(short function_index, long thread_index, bool initialize)
{
	player_hint_request_toggle_button();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_hud_toggle_hint_signature = { _hs_type_void, 0, hs_hud_request_toggle_hint, NULL, 0 };

// @retail 0x2aa8b0
void __stdcall hs_hud_request_crouch_hint(short function_index, long thread_index, bool initialize)
{
	player_hint_request_crouch();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_hud_crouch_hint_signature = { _hs_type_void, 0, hs_hud_request_crouch_hint, NULL, 0 };

// @retail 0x2aa8d0
void __stdcall hs_hud_prioritize_toggle_hint(short function_index, long thread_index, bool initialize)
{
	player_hint_prioritize_toggle_button();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_hud_priority_hint_signature = { _hs_type_void, 0, hs_hud_prioritize_toggle_hint, NULL, 0 };

void hud_nav_set_player_waypoint(long player_index, short type, short is_object, long object_index, real value);
void hud_nav_remove_player_waypoint(long player_index, short is_object, long object_index);

/* A unit without a controlling player gives NONE. */
long unit_get_player_index(long unit_index);

/* Waypoints for units appear on the controlling player's HUD. */
inline void unit_activate_nav_point(short type, long unit_index, short is_object, long object_index, real value)
{
	long player_index = unit_get_player_index(unit_index);
	if (player_index != NONE)
		hud_nav_set_player_waypoint(player_index, type, is_object, object_index, value);
}

inline void unit_deactivate_nav_point(long unit_index, short is_object, long object_index)
{
	long player_index = unit_get_player_index(unit_index);
	if (player_index != NONE)
		hud_nav_remove_player_waypoint(player_index, is_object, object_index);
}

/* [636-639] A player or team can mark a cutscene flag or an object. The last value sets the height.
   Each local player has four slots and a repeated target keeps its slot. */
// @retail 0x2aa8f0
void __stdcall hs_player_mark_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real value = *(real *)&arguments[3];
		short cutscene_flag_index = *(short *)&arguments[2];
		short type = *(short *)&arguments[0];
		long unit_index = arguments[1];
		long player_index = unit_get_player_index(unit_index);
		if (player_index != NONE)
			hud_nav_set_player_waypoint(player_index, type, false, cutscene_flag_index, value);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_player_mark_flag_signature = { _hs_type_void, 0, hs_player_mark_flag, NULL, 4, { _hs_type_navpoint, _hs_type_unit, _hs_type_cutscene_flag, _hs_type_real } };

// @retail 0x2aa970
void __stdcall hs_player_mark_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_activate_nav_point(*(short *)&arguments[0], arguments[1], true, arguments[2], *(real *)&arguments[3]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_player_mark_object_signature = { _hs_type_void, 0, hs_player_mark_object, NULL, 4, { _hs_type_navpoint, _hs_type_unit, _hs_type_object, _hs_type_real } };

// @retail 0x2aa9f0
void __stdcall hs_team_mark_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_set_team_waypoint(*(short *)&arguments[0], *(short *)&arguments[1], false, *(short *)&arguments[2], *(real *)&arguments[3]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_team_mark_flag_signature = { _hs_type_void, 0, hs_team_mark_flag, NULL, 4, { _hs_type_navpoint, _hs_type_team, _hs_type_cutscene_flag, _hs_type_real } };

// @retail 0x2aaa50
void __stdcall hs_team_mark_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_set_team_waypoint(*(short *)&arguments[0], *(short *)&arguments[1], true, arguments[2], *(real *)&arguments[3]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_team_mark_object_signature = { _hs_type_void, 0, hs_team_mark_object, NULL, 4, { _hs_type_navpoint, _hs_type_team, _hs_type_object, _hs_type_real } };

/* [640-643] Removing a waypoint requires the same target and target kind used to create it. */
// @retail 0x2aaab0
void __stdcall hs_player_unmark_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long unit_index = arguments[0];
		short cutscene_flag_index = *(short *)&arguments[1];
		long player_index = unit_get_player_index(unit_index);
		if (player_index != NONE)
			hud_nav_remove_player_waypoint(player_index, false, cutscene_flag_index);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_player_unmark_flag_signature = { _hs_type_void, 0, hs_player_unmark_flag, NULL, 2, { _hs_type_unit, _hs_type_cutscene_flag } };

// @retail 0x2aab10
void __stdcall hs_player_unmark_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		unit_deactivate_nav_point(arguments[0], true, arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_player_unmark_object_signature = { _hs_type_void, 0, hs_player_unmark_object, NULL, 2, { _hs_type_unit, _hs_type_object } };

// @retail 0x2aab70
void __stdcall hs_team_unmark_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_remove_team_waypoint(*(short *)&arguments[0], false, *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_team_unmark_flag_signature = { _hs_type_void, 0, hs_team_unmark_flag, NULL, 2, { _hs_type_team, _hs_type_cutscene_flag } };

// @retail 0x2aabc0
void __stdcall hs_team_unmark_object(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_remove_team_waypoint(*(short *)&arguments[0], true, arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_team_unmark_object_signature = { _hs_type_void, 0, hs_team_unmark_object, NULL, 2, { _hs_type_team, _hs_type_object } };

/* [651, 652] Camera shake has separate translation and rotation.
   The rotation arguments are yaw, pitch and roll in degrees. */
// @retail 0x2aac10
void __stdcall hs_camera_shake_set_translation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		point_timer_set_point(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_shake_translation_signature = { _hs_type_void, 0, hs_camera_shake_set_translation, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };

inline void point_timer_set_angles(real yaw, real pitch, real roll)
{
	g_camera_effects_globals->angles[0] = yaw * DEGREES_TO_RADIANS;
	g_camera_effects_globals->angles[1] = pitch * DEGREES_TO_RADIANS;
	g_camera_effects_globals->angles[2] = roll * DEGREES_TO_RADIANS;
}

// @retail 0x2aac70
void __stdcall hs_camera_shake_set_rotation(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		point_timer_set_angles(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_shake_rotation_signature = { _hs_type_void, 0, hs_camera_shake_set_rotation, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };

inline void rumble_set_shake_motors(real a, real b)
{
	g_rumble_state->shake_left_motor = a;
	g_rumble_state->shake_right_motor = b;
}

/* [653] The two values drive the left and right controller motors during camera shake. */
// @retail 0x2aace0
void __stdcall hs_camera_shake_set_rumble(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		rumble_set_shake_motors(*(real *)&arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_shake_rumble_signature = { _hs_type_void, 0, hs_camera_shake_set_rumble, NULL, 2, { _hs_type_real, _hs_type_real } };

inline void point_timer_set_value(long value, real seconds)
{
	g_camera_effects_globals->shake_strength = value;
	short ticks = (short)game_seconds_to_ticks_round(seconds);
	g_camera_effects_globals->is_fading_out = false;
	g_camera_effects_globals->is_shake_active = true;
	g_camera_effects_globals->remaining_fade_ticks = ticks;
	g_camera_effects_globals->fade_duration_ticks = ticks;
}

/* [654, 655] Starting a shake sets its strength and fade time.
   Both fades take seconds and run in game ticks. */
// @retail 0x2aad30
void __stdcall hs_camera_shake_fade_in(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		point_timer_set_value(arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_shake_start_signature = { _hs_type_void, 0, hs_camera_shake_fade_in, NULL, 2, { _hs_type_real, _hs_type_real } };

// @retail 0x2aadb0
void __stdcall hs_camera_shake_fade_out(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		short ticks = (short)game_seconds_to_ticks_round(*(real *)&arguments[0]);
		s_game_speed *state = g_camera_effects_globals;
		state->remaining_fade_ticks = ticks;
		state->fade_duration_ticks = ticks;
		state->flags |= FLAG(1);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_camera_shake_stop_signature = { _hs_type_void, 0, hs_camera_shake_fade_out, NULL, 1, { _hs_type_real } };

/* [664-666] Clearing the HUD affects all message queues. Tutorial messages
   require tutorials to be enabled. The timed message countdown includes the fade. */
// @retail 0x2aae20
void __stdcall hs_hud_clear_messages(short function_index, long thread_index, bool initialize)
{
	hud_messages_clear_all();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_hud_clear_messages_signature = { _hs_type_void, 0, hs_hud_clear_messages, NULL, 0 };

// @retail 0x2aae40
void __stdcall hs_hud_set_tutorial(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_set_tutorial_message(*(short *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_set_tutorial_signature = { _hs_type_void, 0, hs_hud_set_tutorial, NULL, 1, { _hs_type_hud_message } };

// @retail 0x2aae90
void __stdcall hs_hud_start_message(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_start_timed_message(*(short *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_start_message_signature = { _hs_type_void, 0, hs_hud_start_message, NULL, 1, { _hs_type_hud_message } };

/* [667, 668] Both times use minutes and seconds. Starting the countdown
   also enables and unpauses it. The secondary time is stored separately. */
// @retail 0x2aaee0
void __stdcall hs_hud_start_timer(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_timer_start(*(short *)&arguments[0], *(short *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_timer_start_signature = { _hs_type_void, 0, hs_hud_start_timer, NULL, 2, { _hs_type_short_integer, _hs_type_short_integer } };

// @retail 0x2aaf30
void __stdcall hs_hud_set_secondary_time(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		short minutes = *(short *)&arguments[0];
		short seconds = *(short *)&arguments[1];
		((s_hud_state_view *)g_hud_state)->timer.ticks139e = (short)((minutes * 60 + seconds) * g_game_time_globals->ticks_per_second);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_secondary_time_signature = { _hs_type_void, 0, hs_hud_set_secondary_time, NULL, 2, { _hs_type_short_integer, _hs_type_short_integer } };

__forceinline void hud_set_position(short x, short y, short corner)
{
	((s_hud_state_view *)g_hud_state)->timer.offset_x = x;
	((s_hud_state_view *)g_hud_state)->timer.offset_y = y;
	((s_hud_state_view *)g_hud_state)->timer.corner13a4 = PIN(corner, 0, 4);
}

/* [669] Positions the timer by horizontal and vertical offsets from a corner.
   The corner index is limited to 0 through 4. */
// @retail 0x2aaf90
void __stdcall hs_hud_position_timer(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_set_position(*(short *)&arguments[0], *(short *)&arguments[1], *(short *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_timer_position_signature = { _hs_type_void, 0, hs_hud_position_timer, NULL, 3, { _hs_type_short_integer, _hs_type_short_integer, _hs_type_hud_corner } };

/* [670, 671] Enabling the countdown and pausing it are independent. For a positive tick count,
   pausing subtracts elapsed ticks and resuming adds them back, keeping the original start time.
   Repeating the same request adjusts the count again if it is still positive. */
// @retail 0x2ab010
void __stdcall hs_hud_enable_timer(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		((s_hud_state_view *)g_hud_state)->timer.countdown_enabled = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_timer_enable_signature = { _hs_type_void, 0, hs_hud_enable_timer, NULL, 1, { _hs_type_boolean } };

// @retail 0x2ab060
void __stdcall hs_hud_pause_timer(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_timer_set_paused(*(bool *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_timer_pause_signature = { _hs_type_void, 0, hs_hud_pause_timer, NULL, 1, { _hs_type_boolean } };

/* The running timer can go below zero once the elapsed game ticks exceed the duration. */
static inline short hud_timer_ticks_left(const s_hud_timer_view *timer)
{
	return timer->ticks139c - (short)(g_game_time_globals->game_time - timer->time1398);
}

/* [672] A disabled countdown reports zero. The timer returns NONE
   unchanged and converts other results to ticks at 30 per second. */
// @retail 0x2ab0a0
void __stdcall hs_hud_timer_remaining(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hud_state_view *hud = (s_hud_state_view *)g_hud_state;
	short ticks = 0;
	if (hud->timer.countdown_enabled)
	{
		ticks = hud->timer.ticks139c;
		if (ticks != NONE && !hud->timer.is_paused)
			ticks = hud_timer_ticks_left(&hud->timer);
	}
	long script_ticks;
	if (ticks == NONE)
		script_ticks = NONE;
	else
	{
		long rounded = real_to_long((real)ticks * g_game_time_globals->rate * 30.0f);
		script_ticks = rounded;
	}
	*(short *)&result = (short)script_ticks;
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_hud_timer_remaining_signature = { _hs_type_short_integer, 0, hs_hud_timer_remaining, NULL, 0 };

/* [68] This evaluator serves 297 entries. It returns zero without
   evaluating arguments, even when the signature lists them. */
// @retail 0x2ab130
void __stdcall hs_evaluate_no_operation(short function_index, long thread_index, bool initialize)
{
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_no_operation_68_signature = { _hs_type_void, 0, hs_evaluate_no_operation, NULL, 0 };

/* [704] The effect has four color channels numbered 0 through 3. Other indices have no effect. */
// @retail 0x2ab140
void __stdcall hs_effect_set_channel_scale(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		short index = *(short *)&arguments[0];
		s_timed_effect_view *globals = (s_timed_effect_view *)g_timed_effect_globals;
		if (globals)
		{
			if (index >= 0 && index < 4)
				globals->channel_scales[index] = *(real *)&arguments[1];
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_channel_scale_signature = { _hs_type_void, 0, hs_effect_set_channel_scale, NULL, 2, { _hs_type_short_integer, _hs_type_real } };

/* [705] First use clears the current parameters. Later calls can reuse them by passing false. */
// @retail 0x2ab1a0
void __stdcall hs_effect_begin(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_timed_effect_view *globals = (s_timed_effect_view *)g_timed_effect_globals;
		if (globals)
		{
			if (*(bool *)&arguments[0] || !globals->is_initialized)
			{
				memset(globals->current_parameters, 0, sizeof(globals->current_parameters));
				globals->is_initialized = true;
			}
			globals->is_enabled = true;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_begin_signature = { _hs_type_void, 0, hs_effect_begin, NULL, 1, { _hs_type_boolean } };

/* [706] A focus distance separates near and far blur. Each layer takes an initial value,
   a target and a duration in seconds. A negative duration leaves that layer alone. */
// @retail 0x2ab210
void __stdcall hs_effect_start_depth_blur(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_start_depth_blur(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2], *(real *)&arguments[3], *(real *)&arguments[4], *(real *)&arguments[5], *(real *)&arguments[6]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_depth_blur_signature = { _hs_type_void, 0, hs_effect_start_depth_blur, NULL, 7, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };

inline void timed_effect_start_fade(real seconds, real value)
{
	s_timed_effect_view *globals = (s_timed_effect_view *)g_timed_effect_globals;
	if (globals)
	{
		globals->fade_start_pending = true;
		globals->fade_exponent = value;
		globals->fade_start_time = (real)g_frame_parameters.time;
		globals->fade_end_time = globals->fade_start_time + seconds;
	}
}

/* [707, 708] Fades the saved frame over the given seconds on the frame clock. The default exponent is 1. */
// @retail 0x2ab270
void __stdcall hs_effect_fade_saved_frame(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_start_fade(*(real *)&arguments[0], 1.0f);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_frame_fade_signature = { _hs_type_void, 0, hs_effect_fade_saved_frame, NULL, 1, { _hs_type_real } };

// @retail 0x2ab2f0
void __stdcall hs_effect_fade_with_exponent(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_start_fade(*(real *)&arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_fade_exponent_signature = { _hs_type_void, 0, hs_effect_fade_with_exponent, NULL, 2, { _hs_type_real, _hs_type_real } };

/* [709] Clears timed effects and marks the screen copy in render target 18 for release. */
// @retail 0x2ab370
void __stdcall hs_effect_reset(short function_index, long thread_index, bool initialize)
{
	s_timed_effect_view *globals = (s_timed_effect_view *)g_timed_effect_globals;
	if (globals)
	{
		memset(globals, 0, sizeof(*globals));
		if (g_render_targets[18].data && !g_render_targets[18].is_pending_release)
			g_render_targets[18].is_pending_release = true;
	}
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_effect_reset_signature = { _hs_type_void, 0, hs_effect_reset, NULL, 0 };

/* [710, 711] A clip distance of zero keeps the usual near or far limit. */
// @retail 0x2ab3b0
void __stdcall hs_effect_set_near_depth(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_timed_effect_view *globals = (s_timed_effect_view *)g_timed_effect_globals;
		if (globals)
			globals->near_clip_distance = *(real *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_near_depth_signature = { _hs_type_void, 0, hs_effect_set_near_depth, NULL, 1, { _hs_type_real } };

// @retail 0x2ab400
void __stdcall hs_effect_set_far_depth(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		s_timed_effect_view *globals = (s_timed_effect_view *)g_timed_effect_globals;
		if (globals)
			globals->far_clip_distance = *(real *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_far_depth_signature = { _hs_type_void, 0, hs_effect_set_far_depth, NULL, 1, { _hs_type_real } };

inline void timed_effect_start_blend(real a, real b, real seconds)
{
	s_timed_effect_view *globals = (s_timed_effect_view *)g_timed_effect_globals;
	if (globals)
	{
		globals->blend_requested = true;
		globals->blend_start_time = (real)g_frame_parameters.time;
		globals->initial_blend_value = a;
		globals->target_blend_value = b;
		globals->blend_end_time = (real)(seconds + g_frame_parameters.time);
	}
}

/* [712] Starts a blend between two values.
   The last argument gives the duration in seconds on the frame clock. */
// @retail 0x2ab450
void __stdcall hs_effect_start_blend(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_start_blend(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_start_blend_signature = { _hs_type_void, 0, hs_effect_start_blend, NULL, 3, { _hs_type_real, _hs_type_real, _hs_type_real } };

/* [713, 714] Selecting a bitmap enables it if the tag has type 2 and contains an image.
   A script can also enable the previously selected bitmap. */
// @retail 0x2ab4e0
void __stdcall hs_effect_set_bitmap(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_set_bitmap(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_set_bitmap_signature = { _hs_type_void, 0, hs_effect_set_bitmap, NULL, 1, { _hs_type_bitmap } };

// @retail 0x2ab520
void __stdcall hs_effect_enable_bitmap(short function_index, long thread_index, bool initialize)
{
	s_timed_effect_view *globals = (s_timed_effect_view *)g_timed_effect_globals;
	if (globals)
		globals->bitmap_enabled = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_effect_enable_bitmap_signature = { _hs_type_void, 0, hs_effect_enable_bitmap, NULL, 0 };

inline void timed_effect_set_colors(real red0, real green0, real blue0, real alpha0, real red1, real green1, real blue1, real alpha1)
{
	s_timed_effect_view *globals = (s_timed_effect_view *)g_timed_effect_globals;
	if (globals)
	{
		globals->custom_colors_enabled = true;
		globals->color1b8.red = red0;
		globals->color1b8.green = green0;
		globals->color1b8.blue = blue0;
		globals->color1b8.alpha = alpha0;
		globals->color1c8.red = red1;
		globals->color1c8.green = green1;
		globals->color1c8.blue = blue1;
		globals->color1c8.alpha = alpha1;
	}
}

/* [715, 716] The custom colors each take red, green, blue and alpha in that order.
   Disabling them keeps both colors stored. */
// @retail 0x2ab540
void __stdcall hs_effect_set_colors(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_set_colors(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2], *(real *)&arguments[3], *(real *)&arguments[4], *(real *)&arguments[5], *(real *)&arguments[6], *(real *)&arguments[7]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_set_colors_signature = { _hs_type_void, 0, hs_effect_set_colors, NULL, 8, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real } };

// @retail 0x2ab600
void __stdcall hs_effect_disable_colors(short function_index, long thread_index, bool initialize)
{
	s_timed_effect_view *globals = (s_timed_effect_view *)g_timed_effect_globals;
	if (globals)
		globals->custom_colors_enabled = false;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_effect_disable_colors_signature = { _hs_type_void, 0, hs_effect_disable_colors, NULL, 0 };

// @retail 0x2ab670
void __stdcall hs_set_paired_flags(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_hs_paired_flags_second = *(bool *)&arguments[1];
		g_hs_paired_flags_first = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_set_paired_flags_signature = { _hs_type_void, 0, hs_set_paired_flags, NULL, 2, { _hs_type_boolean, _hs_type_boolean } };

/* [27, 81, 300, 319, 323, 579, 719, 723, 781] These calls discard their
   inputs after evaluation, so argument expressions still take effect. */
// @retail 0x2ab6c0
void __stdcall hs_evaluate_discard_evaluated_inputs(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_discard_string_signature = { _hs_type_void, 0, hs_evaluate_discard_evaluated_inputs, NULL, 1, { _hs_type_string } };

/* [726, 727] Inverted look belongs to the first local player.
   Changing it requests a profile save. The query returns false without a controller. */
// @retail 0x2ab700
void __stdcall hs_player_invert_look(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		player_profile_set_invert_look(*(bool *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_player_invert_look_signature = { _hs_type_void, 0, hs_player_invert_look, NULL, 1, { _hs_type_boolean } };

// @retail 0x2ab740
void __stdcall hs_player_is_look_inverted(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	*(bool *)&result = player_control_is_look_inverted();
	hs_thread_return_value(thread_index, result);
}

extern s_hs_builtin_signature const g_hs_is_look_inverted_signature = { _hs_type_boolean, 0, hs_player_is_look_inverted, NULL, 0 };

/* [729] The player slot selects a saved campaign level. The result defaults to level 1. */
// @retail 0x2ab760
void __stdcall hs_player_selected_level(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_thread_return_value(thread_index, player_slot_get_selected_level(*(short *)&arguments[0]));
}

extern s_hs_builtin_signature const g_hs_player_selected_level_signature = { _hs_type_long_integer, 0, hs_player_selected_level, NULL, 1, { _hs_type_short_integer } };

/* [750-752] The five objectives use states 0 for hidden, 1 for visible and 2 for complete.
   Revealing or completing objectives includes the supplied index. Only indices 0 through 4 are valid. */
// @retail 0x2ab7a0
void __stdcall hs_objectives_reset(short function_index, long thread_index, bool initialize)
{
	memset(g_mission_objective_states, 0, 5 * sizeof(long));
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_objectives_reset_signature = { _hs_type_void, 0, hs_objectives_reset, NULL, 0 };

void mission_objectives_reveal_through(long index);

// @retail 0x2ab7d0
void __stdcall hs_objectives_reveal_through(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		mission_objectives_reveal_through(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objectives_reveal_through_signature = { _hs_type_void, 0, hs_objectives_reveal_through, NULL, 1, { _hs_type_long_integer } };

// @retail 0x2ab810
void __stdcall hs_objectives_complete_through(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long last = arguments[0];
		if (PIN(last, 0, 4) == last)
		{
			for (long i = 0; i <= last; i++)
				g_mission_objective_states[i] = 2;
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_objectives_complete_through_signature = { _hs_type_void, 0, hs_objectives_complete_through, NULL, 1, { _hs_type_long_integer } };

/* [753] A true argument suppresses controller feedback while leaving input available. */
// @retail 0x2ab880
void __stdcall hs_disable_controller_rumble(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		((s_input_globals_view *)&g_input_globals)->feedback_suppressed = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_disable_controller_rumble_signature = { _hs_type_void, 0, hs_disable_controller_rumble, NULL, 1, { _hs_type_boolean } };

bool attract_mode_movie_path(char *path, char const *name);
void bink_playback_open_movie(char const *name, dword flags);

/* [779] Plays the credits movie if the game can find its path. */
// @retail 0x2ab8c0
void __stdcall hs_movie_play_credits(short function_index, long thread_index, bool initialize)
{
	char path[256];

	path[0] = 0;
	if (attract_mode_movie_path(path, "credits"))
		bink_playback_open_movie(path, 0x40c);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_movie_play_credits_signature = { _hs_type_void, 0, hs_movie_play_credits, NULL, 0 };

/* [780] Returns the time left in the movie in ticks at 30 per second, or zero without an open movie. */
// @retail 0x2ab910
void __stdcall hs_movie_ticks_remaining(short function_index, long thread_index, bool initialize)
{
	hs_thread_return_value(thread_index, bink_playback_ticks_remaining());
}

extern s_hs_builtin_signature const g_hs_movie_ticks_remaining_signature = { _hs_type_long_integer, 0, hs_movie_ticks_remaining, NULL, 0 };

/* Stops a named interpolator without losing its current value and returns its index or NONE. */
inline long interpolator_stop(long name)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	if (state)
		state->active = false;
	return index;
}

long object_list_from_children(long object_index, long definition_index);

/* [836] Lists descendants of the supplied object, excluding the object itself.
   A definition of NONE accepts all descendants. */
// @retail 0x2ab980
void __stdcall hs_object_list_children(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, object_list_from_children(arguments[0], arguments[1]));
	}
}

extern s_hs_builtin_signature const g_hs_object_list_children_signature = { _hs_type_object_list, 0, hs_object_list_children, NULL, 2, { _hs_type_object, _hs_type_object_definition } };

/* Setting a value also activates the interpolator. A missing name gives NONE. */
inline long interpolator_set(long name, real value)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	if (state)
	{
		state->value = value;
		state->active = true;
	}
	return index;
}

/* [847, 848] Moves a named interpolator toward a target over the given seconds.
   The eased version follows a cosine curve. Both return the index or NONE. */
// @retail 0x2ab9c0
void __stdcall hs_interpolator_start(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, interpolator_start(arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]));
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_start_signature = { _hs_type_long_integer, 0, hs_interpolator_start, NULL, 3, { _hs_type_string_id, _hs_type_real, _hs_type_real } };

// @retail 0x2aba10
void __stdcall hs_interpolator_start_eased(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, scenario_ramp_start_eased(arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]));
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_start_eased_signature = { _hs_type_long_integer, 0, hs_interpolator_start_eased, NULL, 3, { _hs_type_string_id, _hs_type_real, _hs_type_real } };

/* [849, 850] Resuming shifts both endpoint times by the pause
   length so the interpolation continues where it stopped. */
// @retail 0x2aba60
void __stdcall hs_interpolator_stop(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, interpolator_stop(arguments[0]));
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_stop_signature = { _hs_type_long_integer, 0, hs_interpolator_stop, NULL, 1, { _hs_type_string_id } };

// @retail 0x2abac0
void __stdcall hs_interpolator_resume(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hs_thread_return_value(thread_index, interpolator_resume(arguments[0]));
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_resume_signature = { _hs_type_long_integer, 0, hs_interpolator_resume, NULL, 1, { _hs_type_string_id } };

/* [851, 852] Both tests always return false.
   A successful lookup still remembers the name for the next toggle. */
// @retail 0x2abb00
void __stdcall hs_interpolator_is_defined(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = interpolator_exists(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_is_defined_signature = { _hs_type_boolean, 0, hs_interpolator_is_defined, NULL, 1, { _hs_type_string_id } };
extern s_hs_builtin_signature const g_hs_interpolator_is_defined_alias = { _hs_type_boolean, 0, hs_interpolator_is_defined, NULL, 1, { _hs_type_string_id } };

/* [853] Sets the current value immediately and returns the interpolator index or NONE. */
// @retail 0x2abb50
void __stdcall hs_interpolator_set_value(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long first_argument = arguments[0];
		hs_thread_return_value(thread_index, interpolator_set(first_argument, *(real *)&arguments[1]));
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_set_value_signature = { _hs_type_long_integer, 0, hs_interpolator_set_value, NULL, 2, { _hs_type_string_id, _hs_type_real } };

real scenario_ramp_current_value(long name, bool flag);

/* [854-856] For the current, starting or target value, passing true
   applies the interpolator's function. A missing name gives zero. */
// @retail 0x2abbc0
void __stdcall hs_interpolator_current_value(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(real *)&result = scenario_ramp_current_value(arguments[0], *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_current_value_signature = { _hs_type_real, 0, hs_interpolator_current_value, NULL, 2, { _hs_type_string_id, _hs_type_boolean } };

real __stdcall scenario_ramp_evaluate(long index, real value);
inline real scenario_ramp_initial_output(long name, bool flag)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	real value = 0.0f;
	if (state)
	{
		value = state->start_value;
		if (flag)
			value = scenario_ramp_evaluate(index, value);
	}
	return value;
}

// @retail 0x2abc10
void __stdcall hs_interpolator_start_value(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long first_argument = arguments[0];
		*(real *)&result = scenario_ramp_initial_output(first_argument, *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_start_value_signature = { _hs_type_real, 0, hs_interpolator_start_value, NULL, 2, { _hs_type_string_id, _hs_type_boolean } };

inline real interpolator_get_target_value(long name, bool flag)
{
	long index = NONE;
	s_interpolator_state *state = interpolator_get(name, &index);
	real value = 0.0f;
	if (state)
	{
		value = state->target_value;
		if (flag)
			value = scenario_ramp_evaluate(index, value);
	}
	return value;
}

// @retail 0x2abca0
void __stdcall hs_interpolator_target_value(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long first_argument = arguments[0];
		*(real *)&result = interpolator_get_target_value(first_argument, *(bool *)&arguments[1]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_target_value_signature = { _hs_type_real, 0, hs_interpolator_target_value, NULL, 2, { _hs_type_string_id, _hs_type_boolean } };

/* [857, 858] Accumulated input and progress are separate. Progress measures
   elapsed time as a fraction of the duration and includes easing when enabled. */
// @retail 0x2abd30
void __stdcall hs_interpolator_accumulated_input(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_return_real(thread_index, scenario_ramp_accumulated_input(arguments[0]));
}

extern s_hs_builtin_signature const g_hs_interpolator_accumulated_input_signature = { _hs_type_real, 0, hs_interpolator_accumulated_input, NULL, 1, { _hs_type_string_id } };

real scenario_ramp_progress(long name);

// @retail 0x2abd80
void __stdcall hs_interpolator_progress(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(real *)&result = scenario_ramp_progress(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_progress_signature = { _hs_type_real, 0, hs_interpolator_progress, NULL, 1, { _hs_type_string_id } };

/* [859, 860] Start and end times use game time in seconds. A missing interpolator gives zero. */
// @retail 0x2abdd0
void __stdcall hs_interpolator_start_time(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_return_real(thread_index, scenario_ramp_start_time(arguments[0]));
}

extern s_hs_builtin_signature const g_hs_interpolator_start_time_signature = { _hs_type_real, 0, hs_interpolator_start_time, NULL, 1, { _hs_type_string_id } };

// @retail 0x2abe20
void __stdcall hs_interpolator_end_time(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
		hs_return_real(thread_index, interpolator_get_end_time(arguments[0]));
}

extern s_hs_builtin_signature const g_hs_interpolator_end_time_signature = { _hs_type_real, 0, hs_interpolator_end_time, NULL, 1, { _hs_type_string_id } };

inline real interpolator_convert_value(long name, real value_in, bool flag)
{
	long index = NONE;
	real value = 0.0f;
	s_interpolator_state *state = interpolator_get(name, &index);
	if (state)
	{
		value = value_in;
		if (flag)
			value = scenario_ramp_evaluate(index, value);
	}
	return value;
}

/* [861] Passes the supplied value through the named function only if requested.
   A missing name gives zero either way. */
// @retail 0x2abe70
void __stdcall hs_interpolator_convert_value(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long first_argument = arguments[0];
		*(real *)&result = interpolator_convert_value(first_argument, *(real *)&arguments[1], *(bool *)&arguments[2]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_convert_value_signature = { _hs_type_real, 0, hs_interpolator_convert_value, NULL, 3, { _hs_type_string_id, _hs_type_real, _hs_type_boolean } };

real scenario_ramp_value_at_fraction(long name, real value, bool flag);

/* [862-864] Samples the ramp at a fraction of its duration, an absolute game time or a delay from
   its current time. Times are in seconds. A true final argument applies the function to the sample. */
// @retail 0x2abf00
void __stdcall hs_interpolator_at_fraction(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(real *)&result = scenario_ramp_value_at_fraction(arguments[0], *(real *)&arguments[1], *(bool *)&arguments[2]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_at_fraction_signature = { _hs_type_real, 0, hs_interpolator_at_fraction, NULL, 3, { _hs_type_string_id, _hs_type_real, _hs_type_boolean } };

real scenario_ramp_value_at_time(long name, real value, bool flag);

// @retail 0x2abf60
void __stdcall hs_interpolator_at_time(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(real *)&result = scenario_ramp_value_at_time(arguments[0], *(real *)&arguments[1], *(bool *)&arguments[2]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_at_time_signature = { _hs_type_real, 0, hs_interpolator_at_time, NULL, 3, { _hs_type_string_id, _hs_type_real, _hs_type_boolean } };

real scenario_ramp_value_after(long name, real value, bool flag);

// @retail 0x2abfc0
void __stdcall hs_interpolator_after_delay(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(real *)&result = scenario_ramp_value_after(arguments[0], *(real *)&arguments[1], *(bool *)&arguments[2]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_interpolator_after_delay_signature = { _hs_type_real, 0, hs_interpolator_after_delay, NULL, 3, { _hs_type_string_id, _hs_type_real, _hs_type_boolean } };

/* [865, 866] Resuming all interpolators shifts the times of only the ones that were stopped. */
// @retail 0x2ac020
void __stdcall hs_interpolators_stop_all(short function_index, long thread_index, bool initialize)
{
	scenario_ramps_stop_all();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_interpolators_stop_all_signature = { _hs_type_void, 0, hs_interpolators_stop_all, NULL, 0 };

// @retail 0x2ac040
void __stdcall hs_interpolators_resume_all(short function_index, long thread_index, bool initialize)
{
	scenario_ramps_resume_all();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_interpolators_resume_all_signature = { _hs_type_void, 0, hs_interpolators_resume_all, NULL, 0 };

/* [867] Moves the last interpolator looked up to 1 if its value
   is below 0.5, or to 0 otherwise. The change takes two seconds. */
// @retail 0x2ac060
void __stdcall hs_interpolator_toggle_last(short function_index, long thread_index, bool initialize)
{
	scenario_ramps_toggle_last_used();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_interpolator_toggle_last_signature = { _hs_type_void, 0, hs_interpolator_toggle_last, NULL, 0 };

/* [869-871] Fade times are in seconds, with a minimum of 0.0001.
   The strength command takes the duration first and the target strength second. */
// @retail 0x2ac080
void __stdcall hs_weather_fade_in(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		weather_start_fade_in(*(real *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_weather_fade_in_signature = { _hs_type_void, 0, hs_weather_fade_in, NULL, 1, { _hs_type_real } };

// @retail 0x2ac0c0
void __stdcall hs_weather_fade_out(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		weather_start_fade_out(*(real *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_weather_fade_out_signature = { _hs_type_void, 0, hs_weather_fade_out, NULL, 1, { _hs_type_real } };

// @retail 0x2ac100
void __stdcall hs_weather_set_strength(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		weather_set_fade_target(*(real *)&arguments[0], *(real *)&arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_weather_set_strength_signature = { _hs_type_void, 0, hs_weather_set_strength, NULL, 2, { _hs_type_real, _hs_type_real } };

/* [873] Attaches a new weapon at the supplied object and weapon markers.
   The first local player with a living unit supplies the preferred weapon type. */
// @retail 0x2ac150
void __stdcall hs_object_attach_player_weapon(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_attach_player_weapon(arguments[0], arguments[1], arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_attach_player_weapon_signature = { _hs_type_void, 0, hs_object_attach_player_weapon, NULL, 3, { _hs_type_object, _hs_type_string_id, _hs_type_string_id } };

void object_children_reattach(long object_index, long a, long b, long c);

/* [874] Moves children from the first marker's node to
   the second marker, using the third marker on each child. */
// @retail 0x2ac1a0
void __stdcall hs_object_reattach_children(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		object_children_reattach(arguments[0], arguments[1], arguments[2], arguments[3]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_object_reattach_children_signature = { _hs_type_void, 0, hs_object_reattach_children, NULL, 4, { _hs_type_object, _hs_type_string_id, _hs_type_string_id, _hs_type_string_id } };

/* [875] Controls ground spray from vehicles with a driver. */
// @retail 0x2ac1f0
void __stdcall hs_vehicle_enable_spray(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_vehicle_ground_spray_enabled = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_vehicle_enable_spray_signature = { _hs_type_void, 0, hs_vehicle_enable_spray, NULL, 1, { _hs_type_boolean } };

void hud_message_show_once(long value);

/* [876, 877] Showing a message once also enables its campaign modifier.
   The query accepts indices 0 through 14 and returns false outside the campaign. */
// @retail 0x2ac230
void __stdcall hs_hud_show_message_once(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		hud_message_show_once(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_hud_message_once_signature = { _hs_type_void, 0, hs_hud_show_message_once, NULL, 1, { _hs_type_long_integer } };

// @retail 0x2ac270
void __stdcall hs_hud_has_shown_message(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		*(bool *)&result = function_2ac270_get(arguments[0]);
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_hud_message_shown_signature = { _hs_type_boolean, 0, hs_hud_has_shown_message, NULL, 1, { _hs_type_long_integer } };

struct s_sound_driver_volumes;
void sound_driver_set_volumes(s_sound_driver_volumes const *volumes);

inline void looping_sound_set_volumes(real a, real b, real c, real d, long e, real f)
{
	s_looping_sound_globals *globals = g_object_looping_sound_globals;

	globals->gains[0] = a;
	globals->gains[1] = b;
	globals->gains[2] = c;
	globals->gains[3] = d;
	globals->filter_frequency = e;
	globals->filter_gain = f;
	sound_driver_set_volumes((s_sound_driver_volumes const *)globals->gains);
}

/* [878] The sound driver limits each of the four gains to the range 0 to 1.
   The last two arguments set the filter cutoff and gain. */
// @retail 0x2ac2f0
void __stdcall hs_sound_set_global_volumes(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_set_volumes(*(real *)&arguments[0], *(real *)&arguments[1], *(real *)&arguments[2], *(real *)&arguments[3], arguments[4], *(real *)&arguments[5]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_set_volumes_signature = { _hs_type_void, 0, hs_sound_set_global_volumes, NULL, 6, { _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_real, _hs_type_long_integer, _hs_type_real } };

/* [879] Reloading the sound effects stops voice processing if it is running. */
// @retail 0x2ac380
void __stdcall hs_sound_reload_effects(short function_index, long thread_index, bool initialize)
{
	sound_effects_reload_image();
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_sound_reload_effects_signature = { _hs_type_void, 0, hs_sound_reload_effects, NULL, 0 };

/* [880] Stage 4 allows a checkpoint to be saved during a cutscene. */
// @retail 0x2ac3a0
void __stdcall hs_checkpoint_request_during_cutscene(short function_index, long thread_index, bool initialize)
{
	sequence_start_stage(4);
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_checkpoint_request_signature = { _hs_type_void, 0, hs_checkpoint_request_during_cutscene, NULL, 0 };

/* [881] Requests a revert check for the cutscene. */
// @retail 0x2ac3e0
void __stdcall hs_cutscene_require_revert_check(short function_index, long thread_index, bool initialize)
{
	((s_hs_cutscene_state *)g_cutscene_globals)->requires_revert_check = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_revert_check_signature = { _hs_type_void, 0, hs_cutscene_require_revert_check, NULL, 0 };

/* [882] Controls whether looping sounds can be heard during cutscenes. */
// @retail 0x2ac400
void __stdcall hs_sound_allow_cutscene_loops(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_object_looping_sound_globals->allows_cutscene_loops = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_cutscene_loops_signature = { _hs_type_void, 0, hs_sound_allow_cutscene_loops, NULL, 1, { _hs_type_boolean } };

/* [883] Limits the screen gamma setting to the range 0 to 5. */
// @retail 0x2ac450
void __stdcall hs_screen_set_gamma(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		real value = *(real *)&arguments[0];
		value = PIN(value, 0.0f, 5.0f);
		((s_timed_effect_view *)g_timed_effect_globals)->screen_gamma = value;
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_screen_set_gamma_signature = { _hs_type_void, 0, hs_screen_set_gamma, NULL, 1, { _hs_type_real } };

void structure_bsp_request_resources(short bsp_index, long index, bool sections);

void render_model_request_resources(long render_model_index, long value);

/* [884] A section index of NONE requests every section of the model.
   The request also covers bitmaps used by the model's shaders. */
// @retail 0x2ac4b0
void __stdcall hs_model_request_resources(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		render_model_request_resources(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_model_request_resources_signature = { _hs_type_void, 0, hs_model_request_resources, NULL, 2, { _hs_type_render_model, _hs_type_long_integer } };

/* [885, 886] These apply to the loaded structure only. The resource request selects a cluster or,
   with the flag set, an instance definition. The color request selects a cluster. */
// @retail 0x2ac500
void __stdcall hs_structure_request_resources(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		structure_bsp_request_resources(*(short *)&arguments[0], arguments[1], *(bool *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_structure_request_resources_signature = { _hs_type_void, 0, hs_structure_request_resources, NULL, 3, { _hs_type_structure_bsp, _hs_type_long_integer, _hs_type_boolean } };

void lightmap_request_vertex_colors(short bsp_index, long cluster_index);

// @retail 0x2ac550
void __stdcall hs_lightmap_request_vertex_colors(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		lightmap_request_vertex_colors(*(short *)&arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_lightmap_vertex_colors_signature = { _hs_type_void, 0, hs_lightmap_request_vertex_colors, NULL, 2, { _hs_type_structure_bsp, _hs_type_long_integer } };

/* The bitmap tag stores its images in an array of 0x74-byte entries. */
struct s_bitmap_data;

struct s_bitmap_group_view
{
	byte unknown00[0x44];
	long bitmap_count;
	byte *bitmaps;
};

bool texture_cache_bitmap_request(s_bitmap_data *bitmap);

/* [887] Requests one image from the tag. The caller must supply a valid image index. */
// @retail 0x2ac5a0
void __stdcall hs_bitmap_request_image(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long bitmap_index = arguments[0];
		if (bitmap_index != NONE)
		{
			s_bitmap_group_view *group = (s_bitmap_group_view *)g_tag_instances[bitmap_index & 0xffff].bytes;
			texture_cache_bitmap_request((s_bitmap_data *)(group->bitmaps + arguments[1] * 0x74));
		}
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bitmap_request_image_signature = { _hs_type_void, 0, hs_bitmap_request_image, NULL, 2, { _hs_type_bitmap, _hs_type_long_integer } };

/* [888] This query always returns 55. */
// @retail 0x2ac600
void __stdcall function_2ac600(short function_index, long thread_index, bool initialize)
{
	hs_thread_return_value(thread_index, 0x37);
}

extern s_hs_builtin_signature const g_hs_command_888_signature = { _hs_type_long_integer, 0, function_2ac600, NULL, 0 };

/* [889, 890] Bloom overrides apply during cutscenes. The next bloom pass in
   a cutscene handles a reset request by clearing and disabling the overrides. */
// @retail 0x2ac620
void __stdcall hs_bloom_enable_overrides(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->is_enabled = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_enable_overrides_signature = { _hs_type_void, 0, hs_bloom_enable_overrides, NULL, 1, { _hs_type_boolean } };

// @retail 0x2ac660
void __stdcall hs_bloom_request_reset(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->reset_requested = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_request_reset_signature = { _hs_type_void, 0, hs_bloom_request_reset, NULL, 1, { _hs_type_boolean } };

/* [891-895] A value of -1 removes the override for that setting. The renderer limits
   the pass count to nonnegative values and the other four settings to the range 0 to 1. */
// @retail 0x2ac6b0
void __stdcall hs_bloom_set_passes(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->blur_pass_count = *(real *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_passes_signature = { _hs_type_void, 0, hs_bloom_set_passes, NULL, 1, { _hs_type_real } };

// @retail 0x2ac700
void __stdcall hs_bloom_set_distortion(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->distortion = *(real *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_distortion_signature = { _hs_type_void, 0, hs_bloom_set_distortion, NULL, 1, { _hs_type_real } };

// @retail 0x2ac750
void __stdcall hs_bloom_set_strength(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->strength = *(real *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_strength_signature = { _hs_type_void, 0, hs_bloom_set_strength, NULL, 1, { _hs_type_real } };

// @retail 0x2ac7a0
void __stdcall hs_bloom_set_falloff(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->falloff = *(real *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_falloff_signature = { _hs_type_void, 0, hs_bloom_set_falloff, NULL, 1, { _hs_type_real } };

// @retail 0x2ac7f0
void __stdcall hs_bloom_set_scale(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->blur_scale = *(real *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_scale_signature = { _hs_type_void, 0, hs_bloom_set_scale, NULL, 1, { _hs_type_real } };

/* [896, 897] Source blending reduces bloom in bright areas.
   Discarding the destination makes the result replace the view. */
// @retail 0x2ac840
void __stdcall hs_bloom_set_blending(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->source_blending_enabled = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_blending_signature = { _hs_type_void, 0, hs_bloom_set_blending, NULL, 1, { _hs_type_boolean } };

// @retail 0x2ac890
void __stdcall hs_bloom_set_preserve(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->discards_destination = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_preserve_signature = { _hs_type_void, 0, hs_bloom_set_preserve, NULL, 1, { _hs_type_boolean } };

/* [898] The bloom reset clears flag1a. The bloom pass does not read it. */
// @retail 0x2ac8e0
void __stdcall hs_bloom_set_unused_flag(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->flag1a = *(bool *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_unused_flag_signature = { _hs_type_void, 0, hs_bloom_set_unused_flag, NULL, 1, { _hs_type_boolean } };

/* [899, 900] The glow mask scale and blur offset default to 1 and 0.4. A value of -1 keeps the default. */
// @retail 0x2ac930
void __stdcall hs_bloom_set_alpha(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->composite_alpha = *(real *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_alpha_signature = { _hs_type_void, 0, hs_bloom_set_alpha, NULL, 1, { _hs_type_real } };

// @retail 0x2ac980
void __stdcall hs_bloom_set_offset(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		g_bloom_overrides->blur_offset = *(real *)&arguments[0];
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bloom_set_offset_signature = { _hs_type_void, 0, hs_bloom_set_offset, NULL, 1, { _hs_type_real } };

/* [901] Requests a three-frame wait for geometry and textures. Multiplayer skips the wait. */
// @retail 0x2ac9d0
void __stdcall hs_resources_request_wait(short function_index, long thread_index, bool initialize)
{
	g_resource_loading_full_wait_requested = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_resources_request_wait_signature = { _hs_type_void, 0, hs_resources_request_wait, NULL, 0 };

/* [902] Suppresses the sound environment refresh for one update. The update then clears the flag. */
// @retail 0x2ac9f0
void __stdcall hs_sound_skip_environment_refresh(short function_index, long thread_index, bool initialize)
{
	g_object_looping_sound_globals->skip_environment_refresh = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_sound_skip_refresh_signature = { _hs_type_void, 0, hs_sound_skip_environment_refresh, NULL, 0 };

/* [906, 907] These switches control object shadows during cutscenes.
   Outside a cutscene the shadow test always passes. */
// @retail 0x2aca10
void __stdcall hs_cutscene_disable_object_shadows(short function_index, long thread_index, bool initialize)
{
	g_cutscene_object_shadows_enabled = false;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_disable_shadows_signature = { _hs_type_void, 0, hs_cutscene_disable_object_shadows, NULL, 0 };

// @retail 0x2aca30
void __stdcall hs_cutscene_enable_object_shadows(short function_index, long thread_index, bool initialize)
{
	g_cutscene_object_shadows_enabled = true;
	hs_thread_return_value(thread_index, 0);
}

extern s_hs_builtin_signature const g_hs_cutscene_enable_shadows_signature = { _hs_type_void, 0, hs_cutscene_enable_object_shadows, NULL, 0 };

/* [45] Only units belonging to local players receive the scripted hit. */
// @retail 0x2a12b0
void __stdcall hs_players_damage_local(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		damage_local_player_units(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_local_player_damage_signature = { _hs_type_void, 0, hs_players_damage_local, NULL, 1, { _hs_type_damage } };

bool unit_has_weapon_definition(long unit_index, long definition_index);

/* [242] Searches all four weapon slots for the definition,
   including weapons the unit is carrying in reserve. */
// @retail 0x2a4380
void __stdcall hs_unit_has_weapon_in_inventory(short function_index, long thread_index, bool initialize)
{
	long result = 0;
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long definition_index = arguments[1];
		long unit_index = arguments[0];
		bool has_weapon = false;
		if (unit_index != NONE && definition_index != NONE)
			has_weapon = unit_has_weapon_definition(unit_index, definition_index);
		*(bool *)&result = has_weapon;
		hs_thread_return_value(thread_index, result);
	}
}

extern s_hs_builtin_signature const g_hs_unit_has_weapon_signature = { _hs_type_boolean, 0, hs_unit_has_weapon_in_inventory, NULL, 2, { _hs_type_unit, _hs_type_object_definition } };

void main_ask_to_change_bsp(short field_0_3);

/* [508, 509] Accepts a numeric index or a structure reference.
   Selecting the current structure cancels a pending switch. */
// @retail 0x2a9580
void __stdcall hs_structure_request_switch(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		main_ask_to_change_bsp(*(short *)&arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_bsp_switch_index_signature = { _hs_type_void, 0, hs_structure_request_switch, NULL, 1, { _hs_type_short_integer } };
extern s_hs_builtin_signature const g_hs_bsp_switch_reference_signature = { _hs_type_void, 0, hs_structure_request_switch, NULL, 1, { _hs_type_structure_bsp } };

void looping_sound_definition_request_first_chunks(long definition_index);

/* [605] Requests the first sound chunk for every track in the loop. */
// @retail 0x2aa0b0
void __stdcall hs_looping_sound_preload(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		looping_sound_definition_request_first_chunks(arguments[0]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_looping_sound_preload_signature = { _hs_type_void, 0, hs_looping_sound_preload, NULL, 1, { _hs_type_looping_sound } };

void timed_effect_value_start(long index, real value, real duration);

/* [717] The index selects one of 32 timed values.
   Zero seconds sets both endpoints to the new value immediately. */
// @retail 0x2ab620
void __stdcall hs_effect_animate_value(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		timed_effect_value_start(arguments[0], *(real *)&arguments[1], *(real *)&arguments[2]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_effect_animate_value_signature = { _hs_type_void, 0, hs_effect_animate_value, NULL, 3, { _hs_type_long_integer, _hs_type_real, _hs_type_real } };

void sound_driver_set_mixbin_headroom(long mixbin, long headroom);

/* [782] Valid output channels run from 0 through 31. Headroom is limited to 0 through 7. */
// @retail 0x2ab930
void __stdcall hs_sound_set_mixbin_headroom(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_driver_set_mixbin_headroom(arguments[0], arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_mixbin_headroom_signature = { _hs_type_void, 0, hs_sound_set_mixbin_headroom, NULL, 2, { _hs_type_long_integer, _hs_type_long_integer } };

/* [908] Looks up the named animation if the graph is present and discards the result. */
// @retail 0x2aca50
void __stdcall hs_animation_lookup(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		long graph_index = arguments[0];
		if (graph_index != NONE)
			((s_graph_tag *)g_tag_instances[graph_index & 0xffff].bytes)->animation_by_name(arguments[1]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_animation_lookup_signature = { _hs_type_void, 0, hs_animation_lookup, NULL, 2, { _hs_type_animation_graph, _hs_type_string_id } };

void sound_play_multiple(long tag_index, long object_index, real scale, long count);

/* [596] Starts the requested number of sounds on the object, or without a position if the object is NONE. */
// @retail 0x2a9db0
void __stdcall hs_sound_play_multiple(short function_index, long thread_index, bool initialize)
{
	s_hs_builtin_signature *definition = hs_lookup_script_function(function_index);
	long *arguments = hs_evaluate_frame_collect_parameters(thread_index, definition->parameter_count, definition->parameter_types, initialize);
	if (arguments)
	{
		sound_play_multiple(arguments[0], arguments[1], *(real *)&arguments[2], arguments[3]);
		hs_thread_return_value(thread_index, 0);
	}
}

extern s_hs_builtin_signature const g_hs_sound_play_multiple_signature = { _hs_type_void, 0, hs_sound_play_multiple, NULL, 4, { _hs_type_sound, _hs_type_object, _hs_type_real, _hs_type_long_integer } };
