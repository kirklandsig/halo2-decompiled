#include <math.h>
#include <new.h>
#include <string.h>
#include "base_definitions.h"
#include "x87_round.h"
#include "globals.h"
#include "vector_magnitudes.h"
#include "bit_vector.h"
#include "marker_search.h"
#include "havok_bsp_surface_keys.h"
#include "game_engine_markers.h"
#include "map_marker_lists.h"
#include "multiplayer_mode_classes.h"
#include "engine_peer.h"
#include "game_engine_events.h"
#include "engine_object_definition.h"

// @flags /O2 /arch:SSE /Gr
#include "view_context_storage.h"

/* ---- globals ---- */
s_slot_table *g_ctf_objective_table;

/* the two colors (alpha, then red, green and blue) of the markers drawn by
   ctf_build_goal_marker */
color4f g_hud_marker_style_colors[2] =
{
	{ 1.0f, 0.4588235318660736f, 0.729411780834198f, 1.0f },
	{ 1.0f, 0.8078431487083435f, 0.5607843399047852f, 0.8705882430076599f },
};

/* ---- views of other data ---- */
struct s_slot_object
{
	long definition_index;
	byte unknown04[0xaa - 0x04];
	byte object_type;
	byte unknownab[0xc2 - 0xab];
	short owner_team;
	long credited_player_index;
	long owner_object_index;
	byte unknowncc[0x13c - 0xcc];
	long player_index;
	byte unknown140[0x17e - 0x140];
	short slot;
	byte unknown180[0x1fc - 0x180];
	short s1fc;
	byte unknown1fe[0x212 - 0x1fe];
	char equipped_slot_index;
};

struct s_slot_object_header
{
	byte unknown00[8];
	s_slot_object *object;
};

struct s_player_view
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0x88 - 0x30];
	byte type;
	byte unknown89[0xc0 - 0x89];
	char team;
	byte unknownc1[0x21c - 0xc1];
};

/* the options of the engine (the game options, g_current_game_options) */
struct s_ctf_options
{
	byte unknown00[0xc];
	char mode;
	byte unknown0d[0x180 - 0xd];
	long engine_type;
	byte unknown184[0x22c - 0x184];
	union
	{
		dword flags;
		struct
		{
			dword bit0 : 1;
			dword bit1 : 1;
			dword bit2 : 1;
			dword bit3 : 1;
			dword bit4 : 1;
			dword bit5 : 1;
			dword carrier_resists_damage : 1;
			dword carrier_has_camouflage : 1;
			dword unknown : 24;
		} bits;
	} objective_flags;
	short return_time;
	short s232;
	long carrier_speed;
	long carrier_damage_mode;
	byte unknown23c[4];
	long team_mode;
	short scale_a;
	short scale_b;
	byte unknown248[0x1128 - 0x248];
	bool is_game_ending;
};

static inline s_ctf_options *ctf_options()
{
	return (s_ctf_options *)g_current_game_options;
}

static inline s_slot_object *slot_object_get(long object_index)
{
	return ((s_slot_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

static inline s_player_view *ctf_player_get(long player_index)
{
	return (s_player_view *)(g_player_records->data + (player_index & 0xffff) * sizeof(s_player_view));
}

void simulation_entity_mark_changed(long index, dword mask);
long game_time_clock_tick_count(void);

/* the engine's globals changed: tell the clients */
static inline void ctf_globals_changed(dword mask)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->globals_entity_index != NONE)
		simulation_entity_mark_changed(g_multiplayer_match_state->globals_entity_index, mask);
}

struct s_team_entry
{
	long object_index;
	short team;
	byte unknown06[2];
	long carrier_unit_index;
	long lc;
};

long player_find_unit_item_of_type(long, long);
bool player_iterator_next(long *iterator);
void game_results_add_statistic(long a, long c, long b, long delta);
void game_results_add_medal(long b, long a, long delta);
void game_results_record_flag_score(long player_index, long value14, long value10);
s_event *game_engine_event_initialize(long type, long subtype, s_event *event);
void game_engine_event_set_cause_player(long player_index, s_event *event);
point3f *object_get_world_position(long object_index, point3f *result);
s_team_entry *game_engine_find_team_entry(short team);
bool game_engine_team_has_players(long team);
long game_engine_next_playing_team(long team);
bool game_engine_is_round_active();
short weapon_get_special_kind(long object_index);
long unit_inventory_weapon_index(long object_index, short index);

/* callees not decompiled yet (stubs in src/stubs/lane_o.cpp) */
short game_engine_find_team_designator(long team);
void __stdcall game_engine_globals_mark_changed(dword mask);
void __stdcall simulation_object_create_entities(long object_index);
struct s_effect_owner;
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *data);
void game_engine_register_objective(long object_index, short value);
void game_engine_unregister_objective(long object_index);
void __stdcall object_request_deletion(long a);
void game_engine_assign_team_designators();
void game_engine_delete_all_objectives();
color3f team_get_color(short team_index);
bool object_change_color_store(long object_index, long index, point3f const *point);
bool game_decides_own_outcomes();
bool game_is_distributed_client();
void player_weaken_camouflage(long player_index);
void game_engine_win_round(long team, bool a);

/* ---- the markers engine (its class, vtable 0x459d18, is in game_engine_markers.h) ---- */
struct s_marker_update;

struct s_ctf_query
{
	byte unknown00[0xc];
	dword flags;
};

/* Retail stores this engine object at 0x47f788. */
c_game_engine_markers g_ctf_assault_engine;
/* the engine pointer that start-up (0x378500) copies into g_game_engine_table */
c_game_engine *g_game_engine_ctf_assault = &g_ctf_assault_engine;

/* the copy of the slot table a client keeps */
struct s_marker_update
{
	byte unknown00[0x24];
	long defensive_team;
	long flag_swap_time;
	short a[9];
	short b[9];
	byte c[9];
	byte unknown59[3];
	s_long_triple triples[3];
	byte b80;
	byte unknown81[3];
};

// @retail 0x2420a0
bool c_game_engine_markers::v26(long index)
{
	long none = NONE;

	if (g_ctf_objective_table->a[index] == none && g_ctf_objective_table->b[index] == none)
		return false;
	return true;
}

// @retail 0x2420d0
long c_game_engine_markers::v7(long player_index, byte *flag)
{
	s_player_view *player = (s_player_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
	long result = NONE;

	*flag = 1;
	if (*((byte *)player + 0xc0) != 0xff)
	{
		if (player_find_unit_item_of_type(player_index, 1) != NONE)
			result = (g_current_game_options->engine_index == 9) * 8 + 0xb;
	}

	return result;
}

// Returns the fraction of the required arming time completed, or one for a fully armed bomb.
// @retail 0x242140
real assault_bomb_charge_fraction(long object_index)
{
	s_slot_object *object = ((s_slot_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	real result = 0.0f;
	long slot = object->slot;
	short scale = g_current_game_options->scale_a;
	real divisor = (real)(scale == 0 ? 1 : scale);

	if (slot != NONE)
	{
		if (g_ctf_objective_table->flags[slot] & 8)
		{
			result = 1.0f;
		}
		else
		{
			short count = g_ctf_objective_table->e[slot];
			long n = count > 0 ? count : 0;

			result = g_game_time_globals->rate / divisor * (real)n;
		}
	}

	return result;
}

long ctf_goal_get_team(long value);

// @retail 0x243400
void c_game_engine_markers::v15(dword *flags, long, long update_)
{
	s_marker_update *update = (s_marker_update *)update_;
	dword changed = 0;
	dword mask = *flags & 0x1f;
	s_slot_table *g;
	long i;

	if (mask)
		((c_engine_peer *)this)->p42(mask, (long *)&changed, update_);

	g = g_ctf_objective_table;
	if (*flags & 0x20)
	{
		long value = g->defending_team;

		if (update->defensive_team != value)
		{
			update->defensive_team = value;
			changed |= 0x20;
		}
	}

	if ((*flags >> 7) & 1)
	{
		for (i = 0; i < 9; i++)
		{
			short value = g->d[i];

			if (update->a[i] != value)
			{
				update->a[i] = value;
				changed |= 0x80;
			}
		}
	}

	if (*flags & 0x100)
	{
		for (i = 0; i < 9; i++)
		{
			short value = g->e[i];

			if (update->b[i] != value)
			{
				update->b[i] = value;
				changed |= 0x100;
			}
		}
	}

	if (*flags & 0x200)
	{
		for (i = 0; i < 9; i++)
		{
			byte value = g->flags[i];

			if (update->c[i] != value)
			{
				update->c[i] = value;
				changed |= 0x200;
			}
		}
	}

	if (*flags & 0x400)
	{
		i = 0;
		do
		{
			long a = g->triples[i].a == NONE ? NONE : g->triples[i].a & 0xffff;

			if (update->triples[i].a != a)
			{
				update->triples[i].a = a;
				changed |= 0x400;
			}
			long b = g->triples[i].b == NONE ? NONE : g->triples[i].b & 0xffff;
			if (update->triples[i].b != b)
			{
				update->triples[i].b = b;
				changed |= 0x400;
			}
			long c = g->triples[i].c == NONE ? NONE : g->triples[i].c & 0xffff;
			if (update->triples[i].c != c)
			{
				update->triples[i].c = c;
				changed |= 0x400;
			}
			i++;
		}
		while (i < 3);
	}

	*flags = changed;
}

/* true when a marker with these flags applies in the current team mode */
#define MARKER_APPLIES(flags, options) \
	(((flags) & 1) && (options)->team_mode != 1 && (options)->team_mode != 2 || \
	 ((flags) & 2) && (options)->team_mode == 1 || \
	 ((flags) & 4) && (options)->team_mode == 2)

// Finds up to two spawn or goal markers for a team designator and the selected game rules.
// @retail 0x243b10
long ctf_find_scenario_markers(long key_b, bool team_only, long *second)
{
	s_game_options_view *options = g_current_game_options;
	long results[8];
	long key_a;

	if (team_only)
		key_a = options->engine_index != 9 ? 0 : 2;
	else
		key_a = (options->engine_index == 9) * 2 + 1;

	long count = marker_find_matching(0, 0.0f, (short)key_a, (short)key_b, 0, 8, results, 0.0f);
	long result = NONE;
	long i = 0;

	if (count > 0)
	{
		do
		{
			long index = results[i];
			s_marker_entry *entry = g_scenario->marker_entries + index;

			if (MARKER_APPLIES(entry->flags, options))
			{
				if (result == NONE)
				{
					result = index;
				}
				else
				{
					if (second)
						*second = results[i];
					break;
				}
			}
			i++;
		}
		while (i < count);
	}

	return result;
}

PRIVATE __forceinline void ctf_marker_get_position(s_marker_entry const *arg_0, long arg_1, point3f *arg_2);

// Computes the radius and vertical limits of each goal from the surrounding scenario markers.
// @retail 0x243c00
void ctf_compute_goal_bounds(long slot)
{
	long k;

	for (k = 0; k < 2; k++)
	{
		long marker_index = k == 0 ? g_ctf_objective_table->b[slot] : g_ctf_objective_table->c[slot];

		if (marker_index != NONE)
		{
			long results[8];
			long key = (g_current_game_options->engine_index == 9) * 2 + 1;
			long count = marker_find_matching(0, 0.0f, (short)key, (short)slot, (short)(k + 1), 8, results, 0.0f);
			point3f point;
			ctf_marker_get_position(g_scenario->marker_entries, marker_index, &point);
			long j;

			if (k == 0)
			{
				g_ctf_objective_table->bounds[0][slot].x = 0.5f;
				g_ctf_objective_table->bounds[0][slot].y = 0.0f;
				g_ctf_objective_table->bounds[0][slot].z = 0.0f;
			}
			else
			{
				g_ctf_objective_table->bounds[1][slot].x = 0.5f;
				g_ctf_objective_table->bounds[1][slot].y = 0.0f;
				g_ctf_objective_table->bounds[1][slot].z = 0.0f;
			}

			for (j = 0; j < count; j++)
			{
				if (MARKER_APPLIES(g_scenario->marker_entries[results[j]].flags, g_current_game_options))
				{
					point3f other_point;
					ctf_marker_get_position(g_scenario->marker_entries, results[j], &other_point);
					vector2f delta;
					delta.i = point.x - other_point.x;
					delta.j = point.y - other_point.y;
					real distance_squared = delta.i * delta.i;
					distance_squared += delta.j * delta.j;
					real distance = (real)sqrt(distance_squared);

					if (k == 0)
					{
						g_ctf_objective_table->bounds[0][slot].x = distance > g_ctf_objective_table->bounds[0][slot].x ? distance : g_ctf_objective_table->bounds[0][slot].x;
						g_ctf_objective_table->bounds[0][slot].y = g_ctf_objective_table->bounds[0][slot].y > point.z - other_point.z ? g_ctf_objective_table->bounds[0][slot].y : point.z - other_point.z;
						g_ctf_objective_table->bounds[0][slot].z = g_ctf_objective_table->bounds[0][slot].z > other_point.z - point.z ? g_ctf_objective_table->bounds[0][slot].z : other_point.z - point.z;
					}
					else
					{
						g_ctf_objective_table->bounds[1][slot].x = distance > g_ctf_objective_table->bounds[1][slot].x ? distance : g_ctf_objective_table->bounds[1][slot].x;
						g_ctf_objective_table->bounds[1][slot].y = g_ctf_objective_table->bounds[1][slot].y > point.z - other_point.z ? g_ctf_objective_table->bounds[1][slot].y : point.z - other_point.z;
						g_ctf_objective_table->bounds[1][slot].z = g_ctf_objective_table->bounds[1][slot].z > other_point.z - point.z ? g_ctf_objective_table->bounds[1][slot].z : other_point.z - point.z;
					}
				}
			}

			if (k == 0)
			{
				g_ctf_objective_table->bounds[0][slot].y += 0.1f;
				g_ctf_objective_table->bounds[0][slot].z += 0.9f;
			}
			else
			{
				g_ctf_objective_table->bounds[1][slot].y += 0.1f;
				g_ctf_objective_table->bounds[1][slot].z += 0.9f;
			}
		}
	}
}

/* ---- the marker list ---- */
PRIVATE s_color_bits *marker_color()
{
	color4f *color = &g_hud_marker_style_colors[0];

	if (g_render_view_storage.view_context.local_user != NONE)
	{
		long player_index = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];

		if (player_index != NONE)
		{
			s_player_view *player = (s_player_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);

			if (player->type == 1 || player->type == 3)
				color = &g_hud_marker_style_colors[1];
		}
	}

	return (s_color_bits *)&color->red;
}

PRIVATE __forceinline s_color_bits *ctf_get_marker_color()
{
    s_color_bits *local_0 = (s_color_bits *)((byte *)g_hud_marker_style_colors + 4);
    if (g_render_view_storage.view_context.local_user != NONE)
    {
        long local_1 = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];
        if (local_1 != NONE)
        {
            s_player_view *local_2 = (s_player_view *)(g_player_records->data + (local_1 & 0xffff) * 0x21c);
            if (local_2->type == 1 || local_2->type == 3)
                local_0 = (s_color_bits *)((byte *)(g_hud_marker_style_colors + 1) + 4);
        }
    }
    return local_0;
}

// Builds a single HUD marker at a scoring position using the local player color scheme.
// @retail 0x243ed0
bool ctf_build_goal_marker(s_marker_list *list, point3f const *position)
{
	list->b0 = 1;
	list->b1 = 0;
	list->label_index = 1;
	list->position = *position;
	list->base_height = 0.0f;
	list->maximum_lift = 0.1f;
	list->screen_height_offset = 0.0f;
	list->ignored_object_index = NONE;
	list->primary_color = *ctf_get_marker_color();
	list->secondary_color = *ctf_get_marker_color();
	list->alpha = 1.0f;
	list->fill_fraction = 1.0f;
	list->count = 1;
	list->items[0].a = *ctf_get_marker_color();
	list->items[0].b = *ctf_get_marker_color();
	list->items[0].kind = 0;
	list->items[0].r = 1.0f;
	list->items[0].index = NONE;
	return true;
}

// Adds a flag or bomb icon with its color and remaining fraction of the return or fuse timer.
// @retail 0x2440a0
bool ctf_marker_add_item_icon(s_marker_list *list, long object_index, point3f const *point)
{
	s_slot_object *object = ((s_slot_object_header *)g_object_headers->data)[object_index & 0xffff].object;

	if (list->count < 2 && object->slot != NONE)
	{
		s_game_options_view *options = g_current_game_options;
		long divisor = options->divisor == 0 ? 1 : options->divisor;
		long scale = options->scale_b == 0 ? 5 : options->scale_b;
		long value = NONE;

		list->items[list->count].a = *(s_color_bits *)point;
		list->items[list->count].b = *(s_color_bits *)point;
		list->items[list->count].kind = (options->engine_index == 9) + 1;
		list->items[list->count].index = NONE;

		short slot = object->slot;
		if (slot >= 0 && slot < 9)
			value = g_ctf_objective_table->d[slot];

		if (options->engine_index == 9 && (g_ctf_objective_table->flags[slot] & 2))
			list->items[list->count].r = value == NONE ? 0.0f : (real)value / (real)scale;
		else
			list->items[list->count].r = value == NONE ? 0.0f : (real)value / (real)divisor;

		list->b0 = 1;
		list->count++;
	}

	return true;
}

/* ---- the object whose destructor is at 0x244930 ---- */
#include "collision_instance_markers.h"

// @retail 0x244930 deleting c_marker_collection

// @retail 0x244bb0
c_marker_collection::c_marker_object *c_marker_collection::create(dword value, void *memory)
{
	return new (memory) c_marker_object(value, level_section);
}

/* ---- the list of lines drawn by a marker ---- */
struct s_line_a
{
	long a;
	long b;
	long c;
	byte d;
	byte e;
	short f;
	point3f position;
	real radius;
};

struct s_line_b
{
	long a;
	long b;
	long c;
	byte d;
	byte e;
	short f;
	point3f position;
	real axis_x;
	real axis_y;
	real axis_z;
	real radius;
};

struct s_line_list
{
	short sphere_count;
	short cylinder_count;
	byte unknown04[4];
	s_line_a lines_a[0x100];
	s_line_b lines_b[0x100];
};

PRIVATE inline void collision_set_capsule_point(point3f *arg_0, real arg_1, real arg_2, real arg_3)
{
	arg_0->x = arg_1;
	arg_0->y = arg_2;
	arg_0->z = arg_3;
}

// Adds the top sphere and, for positive height, the bottom sphere and connecting cylinder to the list.
// @retail 0x244ca0
void collision_add_vertical_capsule(real height, real radius, s_line_list *list, long a, long b, long c, byte d, byte e, point3f const *position, short f)
{
	if (list->sphere_count < 0x100)
	{
		s_line_a *line = &list->lines_a[list->sphere_count++];

		line->a = a;
		line->b = b;
		line->d = d;
		line->e = e;
		line->c = c;
		line->f = f;
		line->position = *position;
		line->radius = radius;
	}

	if (height > 0.0f)
	{
		real z = position->z - height;

		if (list->sphere_count < 0x100)
		{
			s_line_a *line = &list->lines_a[list->sphere_count++];

			line->a = a;
			line->b = b;
			line->c = c;
			line->d = d;
			line->e = e;
			line->f = f;
			collision_set_capsule_point(&line->position, position->x, position->y, z);
			line->radius = radius;
		}

		if (list->cylinder_count < 0x100)
		{
			s_line_b *line = &list->lines_b[list->cylinder_count++];

			line->a = a;
			line->b = b;
			line->c = c;
			line->d = d;
			line->e = e;
			line->f = f;
			collision_set_capsule_point(&line->position, position->x, position->y, z);
			line->axis_x = 0.0f;
			line->axis_y = 0.0f;
			line->axis_z = height;
			line->radius = radius;
		}
	}
}

/* ---- the engine's handlers ---- */

/* the team table of the multiplayer globals */
struct s_ctf_team_view
{
	byte unknown00[0x10];
	short slot_teams[9];
	byte unknown22[0xc18 - 0x22];
	long team_count;
	s_team_entry teams[1];
};

/* the object placement data of 0xb7930/0xb7b40 */
struct s_object_placement
{
	byte unknown00[0x1c];
	point3f position;
	byte unknown28[0xc4 - 0x28];
};

/* the iterator over the players of 0x19f300 */
struct s_player_iterator
{
	s_player_view *player;
	s_record_pool *data;
	long index;
	long absolute_index;
};

bool player_iterator_next_with_unit(long *iterator);

static inline real distance_sq3f(point3f const *a, point3f const *b)
{
	vector3f v;

	vector3d_from_points3d(a, b, &v);
	return length_sq3f(&v);
}

/* copies of game_engine_is_team_game and game_engine_team_has_players, which retail inlines in
   ctf_find_nearby_goal */
static inline bool ctf_game_has_teams()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = g_current_game_options->variant_flags.bit0;

	return result;
}

static inline bool ctf_team_is_active(long team)
{
	bool result = false;

	if (ctf_game_has_teams() && team >= 0 && team < 8)
		result = (g_multiplayer_match_state->wc & (1 << team)) != 0;

	return result;
}

static inline point3f *marker_position(long marker_index)
{
	s_marker_entry *entry = &g_scenario->marker_entries[marker_index];
	return &entry->position;
}

long ctf_get_spawn_marker(long team);
long ctf_create_objective(point3f const *point);
void ctf_slot_spawn_objective(long slot);
bool ctf_reconcile_objective_slots();
long assault_get_bomb_target_team(long object_index);
struct s_ctf_goal_query { point3f const *carrier_position; };
long ctf_find_nearby_goal(s_ctf_goal_query arg_0, long team);
void ctf_warn_action_blocked(long player_index, bool flag);
void ctf_update_overtime_eligibility();
void ctf_announce_defending_team(long player_index);
void ctf_set_defending_team(long team);
void ctf_apply_team_color(long object_index);
bool ctf_slot_is_active(long slot);
bool ctf_has_eligible_player_nearby(long object_index, long *player_index);
bool assault_is_in_arming_zone(long team, long unit_index);
bool ctf_validate_objective_state();

// @retail 0x240140
long c_game_engine_markers::v22()
{
	return ctf_options()->engine_type == 9 ? 9 : 1;
}

// @retail 0x240160
bool c_game_engine_markers::v23()
{
	s_slot_table *table = (s_slot_table *)&g_multiplayer_match_state->stats;
	long i;

	memset(table, 0, sizeof(s_slot_table));
	g_ctf_objective_table = table;

	for (i = 0; i < 9; i++)
		table->c[i] = NONE;

	for (i = 0; i < 9; i++)
	{
		long second = NONE;

		table->a[i] = (short)ctf_find_scenario_markers(i, true, NULL);
		table->b[i] = (short)ctf_find_scenario_markers(i, false, &second);
		table->c[i] = (short)second;
		ctf_compute_goal_bounds(i);
	}

	table->neutral_spawn_marker_index = ctf_find_scenario_markers(NONE, true, NULL);
	table->initialized = true;

	for (i = 0; i < 9; i++)
		table->d[i] = NONE;

	for (i = 0; i < 9; i++)
		table->objects[i] = NONE;

	for (i = 0; i < 3; i++)
	{
		table->triples[i].a = NONE;
		table->triples[i].b = NONE;
		table->triples[i].c = NONE;
	}

	return true;
}

// @retail 0x240290
void c_game_engine_markers::v34()
{
	if (ctf_options()->mode != 4)
	{
		if (ctf_options()->team_mode == 1)
		{
			g_ctf_objective_table->defending_team = game_engine_next_playing_team(NONE);
			ctf_globals_changed(0x20);
		}

		for (long i = 0; i < 9; i++)
		{
			if (ctf_slot_is_active(i))
				ctf_slot_spawn_objective(i);
		}
	}
}

// @retail 0x240300
void c_game_engine_markers::v28(long player_index)
{
	s_player_view *player = ctf_player_get(player_index);

	if (ctf_options()->mode != 4 && *(volatile char const *)&player->team != NONE)
	{
		s_event event;

		game_engine_event_initialize_inline(&event, ctf_options()->engine_type == 9 ? 10 : 3, 0);
		event.a = player_index;
		game_engine_event_send_inline(&event);

		if (ctf_options()->team_mode == 1)
			ctf_announce_defending_team(player_index);
	}
}


// @retail 0x240e30
real c_game_engine_markers::v41(long player_index)
{
	real result = 1.0f;

	if (player_find_unit_item_of_type(player_index, 1) != NONE)
	{
		switch (ctf_options()->carrier_speed)
		{
		case 1:
			result = 1.0f;
			break;
		case 2:
			result = 1.25f;
			break;
		default:
			result = 0.75f;
			break;
		}
	}

	return result;
}

// @retail 0x240e80
long c_game_engine_markers::v42(long object_index)
{
	long result = NONE;
	s_slot_object *object = slot_object_get(object_index);

	if ((1 << object->object_type) & 4)
	{
		short slot = object->slot;

		if (slot >= 0 && slot < 9)
			result = g_ctf_objective_table->objects[slot];
	}

	return result;
}

// @retail 0x240ee0
void c_game_engine_markers::v0(long killer, long victim, bool suicide, long)
{
	if (killer != NONE && victim != NONE && !suicide && player_find_unit_item_of_type(victim, 1) != NONE)
	{
		long absolute_index = killer & 0xffff;
		s_player_view const *local_0 = ctf_player_get(killer);

		if (ctf_options()->engine_type == 9)
		{
			long team = local_0->team;
			game_results_add_statistic(absolute_index, team, 0x14, 1);
			game_results_add_medal(absolute_index, 0x16, 1);
		}
		else
		{
			long team = local_0->team;
			game_results_add_statistic(absolute_index, team, 0x10, 1);
			game_results_add_medal(absolute_index, 0x13, 1);
		}
	}
}

// @retail 0x240f90
long c_game_engine_markers::v1(long killer, long victim, bool suicide)
{
	long result = NONE;

	if (killer != result && victim != result && !suicide && player_find_unit_item_of_type(victim, 1) != result)
		result = ctf_options()->engine_type == 9 ? 0x28 : 0x27;

	return result;
}

// @retail 0x240fe0
void c_game_engine_markers::v43(long object_index)
{
	ctf_apply_team_color(object_index);
}

// @retail 0x240ff0
void c_game_engine_markers::v45(long object_index, long unit_index)
{
	if (ctf_options()->mode != 4)
	{
		if (weapon_get_special_kind(object_index) == 1)
		{
			s_record_pool *objects = g_object_headers;
			s_slot_object *unit = ((s_slot_object_header *)objects->data)[unit_index & 0xffff].object;
			long slot = ((s_slot_object_header *)objects->data)[object_index & 0xffff].object->slot;

			if (slot != NONE)
			{
				long player_index = unit->player_index;

				if (player_index != NONE)
				{
					long absolute_index = player_index & 0xffff;
					s_player_view *player = ctf_player_get(player_index);

					if (!g_ctf_objective_table->flag_bits[slot].is_away_from_home)
					{
						if (ctf_options()->engine_type != 9)
						{
							game_results_add_statistic(absolute_index, player->team, 0xf, 1);
							game_results_add_medal(absolute_index, 0x12, 1);
						}
						else
						{
							game_results_add_statistic(absolute_index, player->team, 0x15, 1);
						}
					}
				}

				byte_flags_set(&g_ctf_objective_table->flags[slot], 0, true);
				byte_flags_set(&g_ctf_objective_table->flags[slot], 1, false);
				game_engine_globals_mark_changed(0x200);

				if (slot >= 0 && slot < 9)
				{
					g_ctf_objective_table->d[slot] = NONE;
					g_ctf_objective_table->times[slot] = 0;
					game_engine_globals_mark_changed(0x80);
				}

				player_index = unit->player_index;
				if (player_index != NONE && slot >= 0 && slot < 9)
				{
					s_event event;

					game_engine_event_set_cause_player(player_index,
						game_engine_event_initialize(ctf_options()->engine_type == 9 ? 10 : 3, 1, &event));
					event.effect_team = (short)((short)slot == 8 ? NONE : (short)slot);
					game_engine_event_send(&event);
				}
			}
		}
	}
}

PRIVATE __forceinline short ctf_drop_event_team(short arg_0)
{
	short local_0 = NONE;
	if (arg_0 != 8)
		local_0 = arg_0;
	return local_0;
}

// @retail 0x2411b0
void c_game_engine_markers::v46(long object_index, long unit_index)
{
	if (ctf_options()->mode != 4)
	{
		s_slot_object *object = slot_object_get(object_index);

		if (weapon_get_special_kind(object_index) == 1)
		{
			long slot = object->slot;

			if (slot >= 0 && slot < 9)
			{
				s_slot_object *unit = slot_object_get(unit_index);
				s_slot_table *g = g_ctf_objective_table;
				long player_index;

				if (g->flags[slot] & 1)
				{
					g->d[slot] = ctf_options()->return_time;
					g->times[slot] = g_game_time_globals->ticks_per_second;
				}
				else
				{
					g->d[slot] = NONE;
					g->times[slot] = 0;
				}
				game_engine_globals_mark_changed(0x80);

				if (ctf_options()->engine_type == 9)
				{
					if (!(g->flags[slot] & 1))
						g->e[slot] = NONE;
					else if (!(ctf_options()->objective_flags.flags & 0x20))
						g->e[slot] = NONE;
					game_engine_globals_mark_changed(0x100);
				}

				player_index = unit->player_index;
				if (player_index != NONE && !(g->is_drop_event_suppressed & 1))
				{
					s_event event;

					game_engine_event_set_cause_player(player_index,
						game_engine_event_initialize(ctf_options()->engine_type == 9 ? 10 : 3, 2, &event));
					event.effect_team = (short)((short)slot == 8 ? NONE : (short)slot);
					game_engine_event_send(&event);
				}
			}
		}
	}
}

// @retail 0x241320
long c_game_engine_markers::v47(long ticks, bool a, bool b)
{
	if ((real)ticks * g_game_time_globals->rate <= 5.0f)
	{
		s_slot_table *g;

		switch (!a)
		{
		case false:
		{
			g = g_ctf_objective_table;
			if (b && (ctf_options()->objective_flags.flags & 2))
			{
				if (g->can_extend_round)
					g->overtime_ticks = real_to_long((real)g_game_time_globals->ticks_per_second * 5.0f);
				else
					g->overtime_ticks--;
			}
			else
			{
				g->overtime_ticks = 0;
			}
			break;
		}
		default:
			g = g_ctf_objective_table;
			break;
		}
		if (ticks <= g->overtime_ticks)
			ticks = g->overtime_ticks;
	}

	return ticks;
}

// @retail 0x2413c0
long c_game_engine_markers::v48()
{
	if (g_scenario->flags & 8)
		return game_engine_next_playing_team(NONE);

	return g_ctf_objective_table->defending_team;
}

// @retail 0x2413f0
bool c_game_engine_markers::v3(long player_index, long query_)
{
	s_ctf_query const *query = (s_ctf_query const *)query_;
	bool result = true;
	dword flags = query->flags;

	if ((flags & 1) || (flags & 2) && ctf_options()->engine_type != 9)
	{
		long team = ctf_options()->team_mode == 1 ? g_ctf_objective_table->defending_team : ctf_player_get(player_index)->team;

		if (game_engine_find_team_entry((short)team))
		{
			bool away = !g_ctf_objective_table->flag_bits[team].is_away_from_home;

			if ((flags & 1) && away || (flags & 2) && !away)
				result = false;
		}
	}
	else if ((flags & 4) || (flags & 8) && ctf_options()->engine_type == 9)
	{
		long team = ctf_options()->team_mode == 1 ? g_ctf_objective_table->defending_team : ctf_player_get(player_index)->team;

		if (game_engine_find_team_entry((short)team))
		{
			bool away = !g_ctf_objective_table->flag_bits[team].is_away_from_home;

			if ((flags & 4) && away || (flags & 8) && !away)
				result = false;
		}
	}

	return result;
}

/* a copy of game_engine_is_round_active, which retail inlines in v16 */
struct s_ctf_engine_state
{
	byte unknown00[0x6c];
	short round_state;
	byte unknown6e[0xc04 - 0x6e];
	long requested_round_state;
	byte unknownc08[0xc14 - 0xc08];
	long engine_index;
};

static inline bool ctf_engine_running()
{
	s_ctf_engine_state *g = (s_ctf_engine_state *)g_multiplayer_match_state;
	bool result = false;

	if (g_game_engine_table[g->engine_index] && g->round_state == 1 && (g_current_game_options->mode == 4 || g->requested_round_state == 1))
		result = true;

	return result;
}

// @retail 0x241520
bool c_game_engine_markers::v38(long player_index, long object_index)
{
	bool result = true;

	if (!ctf_engine_running())
		result = false;
	else if (player_index != NONE && object_index != NONE)
	{
		s_player_view *player = ctf_player_get(player_index);
		long slot = slot_object_get(object_index)->slot;

		if (weapon_get_special_kind(object_index) == 1 && slot != NONE)
		{
			if (ctf_options()->engine_type == 9 && (g_ctf_objective_table->flags[slot] & 2))
				result = false;
			else if (slot != 8 && (ctf_options()->engine_type != 9 && slot == player->team ||
					ctf_options()->engine_type == 9 && slot != player->team))
				result = false;
		}
	}

	return result;
}

// @retail 0x241fc0
void c_game_engine_markers::v6(long value)
{
	if (value == 1)
	{
		long team = g_ctf_objective_table->defending_team;
		long next = game_engine_next_playing_team(team);

		if (team != NONE && next == NONE)
			next = team;
		ctf_set_defending_team(next);
	}
}

// @retail 0x242000
bool c_game_engine_markers::v4(long value)
{
	bool result = false;

	if (!value)
		result = true;

	return result;
}

// @retail 0x242010
bool c_game_engine_markers::v5(long player_index, long type)
{
	bool result = false;

	if (player_find_unit_item_of_type(player_index, 1) != NONE)
	{
		if (type == 2)
			result = ctf_options()->carrier_damage_mode == 0;
		else if (type == 3)
			result = ctf_options()->objective_flags.bits.carrier_resists_damage;
		else if (type == 1)
			result = ctf_options()->objective_flags.bits.carrier_has_camouflage;
	}
	else
	{
		result = ((c_game_engine *)this)->c_game_engine::v5(player_index, type);
	}

	return result;
}

// Returns the home marker for the team designator or the neutral spawn marker for a shared objective.
// @retail 0x2421d0
long ctf_get_spawn_marker(long team)
{
	long result = NONE;

	if (team == 8)
	{
		result = g_ctf_objective_table->neutral_spawn_marker_index;
	}
	else if (team >= 0 && team < 8)
	{
		long slot = game_engine_find_team_designator(team);

		if (slot != NONE)
			result = g_ctf_objective_table->a[slot];
	}

	return result;
}

// Creates a flag or bomb at the supplied position according to the game type and returns its object index.
// @retail 0x242210
long ctf_create_objective(point3f const *point)
{
	s_object_placement data;
	long object_index;
	long definition_index;

	if (ctf_options()->engine_type == 9)
		definition_index = engine_object_definition(_engine_object_bomb);
	else
		definition_index = engine_object_definition(_engine_object_flag);

	object_placement_set_defaults(&data, definition_index, NONE, 0);
	data.position = *point;
	object_index = object_new_from_placement(&data);
	if (object_index != NONE)
		simulation_object_create_entities(object_index);

	return object_index;
}

// Clears the slot timers and flags, creates its item at home and adds it to the objective list.
// @retail 0x2422d0
void ctf_slot_spawn_objective(long slot)
{
	s_slot_table *g = g_ctf_objective_table;
	long marker_index;

	g->e[slot] = NONE;
	ctf_globals_changed(0x100);
	g->d[slot] = NONE;
	g->times[slot] = 0;
	ctf_globals_changed(0x80);
	g->flags[slot] = 0;
	ctf_globals_changed(0x200);

	marker_index = ctf_get_spawn_marker(slot);
	if (marker_index != NONE)
	{
		point3f point;
		point3f const *local_0 = marker_position(marker_index);
		long local_1 = ((long const *)local_0)[1];
		((long *)&point)[0] = ((long const *)local_0)[0];
		((long *)&point)[1] = local_1;
		((long *)&point)[2] = ((long const *)local_0)[2];
		long object_index = ctf_create_objective(&point);

		if (object_index != NONE)
			game_engine_register_objective(object_index, slot);
	}
}

// Removes extra objectives, creates missing ones and returns true if no changes were needed.
// @retail 0x2423f0
bool ctf_reconcile_objective_slots()
{
	long others[8];
	long slot_objects[9];
	bool result = true;
	long count = 0;
	long i;

	memset(slot_objects, NONE, sizeof(slot_objects));

	for (i = 0; i < ((s_ctf_team_view *)g_multiplayer_match_state)->team_count; i++)
	{
		long object_index = ((s_ctf_team_view *)g_multiplayer_match_state)->teams[i].object_index;
		s_slot_object *object = slot_object_get(object_index);
		long slot = object->slot;

		/* the table test reads the slot again after the call */
		if (!ctf_slot_is_active(slot))
			result = false;
		else if (slot_objects[object->slot] == NONE)
		{
			slot_objects[object->slot] = object_index;
			continue;
		}
		else
			result = false;
		others[count++] = object_index;
	}

	for (i = 0; i < count; i++)
	{
		game_engine_unregister_objective(others[i]);
		object_request_deletion(others[i]);
	}

	for (i = 0; i < 9; i++)
	{
		if (ctf_slot_is_active(i) && slot_objects[i] == NONE)
		{
			ctf_slot_spawn_objective(i);
			result = false;
		}
	}

	return result;
}

// Finds the active team whose goal marker is within range of the planted bomb, or returns -1.
// @retail 0x242510
long assault_get_bomb_target_team(long object_index)
{
	long result = NONE;
	long slot = slot_object_get(object_index)->slot;

	if (slot != NONE)
	{
		s_slot_table *g = g_ctf_objective_table;

		if (g->flags[slot] & 2)
		{
			point3f position;

			object_get_world_position(object_index, &position);
			for (long team = 0; team < 8; team++)
			{
				if (game_engine_team_has_players(team))
				{
					long team_slot = game_engine_find_team_designator(team);

					for (long k = 0; k < 2; k++)
					{
						if (team_slot != NONE)
						{
							long marker_index = k ? g->c[team_slot] : g->b[team_slot];

							if (marker_index != NONE)
							{
								point3f point = *marker_position(marker_index);

								if (distance_sq3f(&position, &point) < 0.09f)
								{
									result = team;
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

extern vector3f *g_real_math_down3d;

struct s_location
{
	long leaf_index;
	short cluster_index;
	short bsp_index;
};

struct s_damage_owner
{
	long field_0;
	long field_4;
	short field_8;
};

struct s_effect_owner;

struct s_effect_marker
{
	point3f position;
	vector3f forward;
	dword name;
};

struct s_damage_event
{
	long definition_index;
	dword flags;
	s_damage_owner owner;
	long field_14;
	long field_18;
	s_location location;
	point3f position;
	point3f origin;
	vector3f direction;
	byte field_48[0x54 - 0x48];
	real scale;
	byte field_58[0x7c - 0x58];
	short material_index;
	byte field_7e[0x84 - 0x7e];
	byte attack_category;
	byte field_85[3];
};

struct s_assault_bomb_effects
{
	byte field_0[0xe0];
	long detonation_effect_index;
	long field_e4;
	long detonation_damage_index;
	long field_ec;
	long return_effect_index;
};

void effect_new_at_markers(s_effect_owner const *owner, long marker_count, s_effect_marker *markers, long mode, long tag_index);
void simulation_event_send_weapon_effect(long index, long value, point3f const *position);
void damage_event_initialize(s_damage_event *data, long definition_index);
void object_get_owner(long object_index, s_damage_owner *owner);
s_location *object_get_root_location(long object_index, s_location *location);
long __stdcall damage_apply_in_radius(s_damage_event *data, long ignore_object_index);
void game_engine_return_objective(point3f const *point, long object_index);
byte *record_pool_lookup(s_record_pool *data, long datum_index);
void ctf_award_objective_point(long player_index, long team);

// Resolves a planted bomb explosion when applicable, clears the timers and moves the item home.
// @retail 0x242660
void ctf_return_objective_home(long object_index, bool arg_1)
{
	s_slot_object *object = slot_object_get(object_index);

	if (ctf_options()->engine_type == 9 && !ctf_options()->is_game_ending)
	{
		long slot = object->slot;
		s_assault_bomb_effects const *constants = (s_assault_bomb_effects const *)mp_globals_block()->constants;
		long damage_index = NONE;

		if (slot != NONE)
		{
			long effect_index;
			long value;

			if (!arg_1 && (g_ctf_objective_table->flags[slot] & 2))
			{
				long team = assault_get_bomb_target_team(object_index);
				long carrier = g_ctf_objective_table->carriers[slot];

				if (team != NONE && carrier != NONE && record_pool_lookup(g_player_records, carrier))
				{
					ctf_award_objective_point(carrier, team);
					g_ctf_objective_table->carriers[object->slot] = NONE;
					game_engine_globals_mark_changed(0x400);
				}
				effect_index = constants->detonation_effect_index;
				damage_index = constants->detonation_damage_index;
				value = 0;
			}
			else
			{
				effect_index = constants->return_effect_index;
				value = 1;
			}

			if (effect_index != NONE)
			{
				vector3f local_0 = *g_real_math_up3d;
				point3f position;
				s_effect_marker markers[5];
				s_damage_owner owner;

				object_get_world_position(object_index, &position);
				object_get_owner(object_index, &owner);
				markers[4].position = position;
				markers[3].position = position;
				markers[2].position = position;
				markers[1].position = position;
				markers[0].position = position;
				markers[0].forward = *g_real_math_up3d;
				markers[1].forward = *g_real_math_down3d;
				markers[2].forward = *g_real_math_up3d;
				markers[3].forward.i = 0.0f - local_0.i;
				markers[3].forward.j = 0.0f - local_0.j;
				markers[3].forward.k = 0.0f - local_0.k;
				markers[4].forward = local_0;
				markers[0].name = 0x700054c;
				markers[1].name = 0x70000c0;
				markers[2].name = 0x20000ca;
				markers[3].name = 0x8000550;
				markers[4].name = 0x400054f;
				effect_new_at_markers((s_effect_owner const *)&owner, 5, markers, 1, effect_index);
				simulation_event_send_weapon_effect(object_index, value, &position);
			}

			if (damage_index != NONE)
			{
				s_damage_event data;
				point3f position;

				data.material_index = NONE;
				object_get_world_position(object_index, &position);
				damage_event_initialize(&data, damage_index);
				object_get_owner(object_index, &data.owner);
				data.scale = 1.0f;
				object_get_root_location(object_index, &data.location);
				data.origin = position;
				data.position = position;
				data.direction = *g_real_math_up3d;
				data.attack_category = 0x19;
				damage_apply_in_radius(&data, NONE);
			}
		}
	}

	if (object->slot != NONE)
	{
		/* retail calls the marker lookup here */
#pragma inline_depth(0)
		long marker_index = ctf_get_spawn_marker(object->slot);
#pragma inline_depth()

		g_ctf_objective_table->d[object->slot] = NONE;
		g_ctf_objective_table->times[object->slot] = g_game_time_globals->ticks_per_second;
		ctf_globals_changed(0x80);
		if (ctf_options()->engine_type == 9)
		{
			g_ctf_objective_table->e[object->slot] = NONE;
			ctf_globals_changed(0x100);
		}
		if (marker_index != NONE)
		{
			point3f point;

			g_ctf_objective_table->flags[object->slot] &= ~1;
			g_ctf_objective_table->flags[object->slot] &= ~2;
			g_ctf_objective_table->flags[object->slot] &= ~8;
			ctf_globals_changed(0x200);
			g_ctf_objective_table->is_drop_event_suppressed |= 1;
			point = *marker_position(marker_index);
			game_engine_return_objective(&point, object_index);
			g_ctf_objective_table->is_drop_event_suppressed &= ~1;
		}
	}
}

PRIVATE __forceinline long ctf_search_team_goals(s_slot_table *g, s_ctf_goal_query const &arg_0, long team)
{
	long result = NONE;

	for (long i = 0; i < 8; i++)
	{
		if (ctf_team_is_active(i))
		{
			long slot = game_engine_find_team_designator(i);

			if (slot != NONE)
			{
				for (long k = 0; k < 2; k++)
				{
					long marker_index = k == 0 ? g->b[slot] : g->c[slot];
					bool valid;

					if (ctf_options()->team_mode == 1 && ctf_options()->engine_type == 9)
						valid = i != team && i == g->defending_team;
					else
						valid = ctf_options()->engine_type == 9 ? i != team : i == team;

					if (valid && marker_index != NONE)
					{
						point3f marker;
						point3f const *local_0 = marker_position(marker_index);
						((long *)&marker)[0] = ((long const *)local_0)[0];
						long local_1 = ((long const *)local_0)[2];
						((long *)&marker)[1] = ((long const *)local_0)[1];
						((long *)&marker)[2] = local_1;

						g = g_ctf_objective_table;
						point3f const *point = *(point3f const *const volatile *)&arg_0.carrier_position;
						if (distance_sq3f(point, &marker) < 1.0f)
						{
							result = marker_index;
							break;
						}
					}
				}
			}
		}
	}

	return result;
}

// Returns a nearby marker where the team can capture a flag or plant a bomb, or -1.
// @retail 0x242ef0
long ctf_find_nearby_goal(s_ctf_goal_query arg_0, long team)
{
	return ctf_search_team_goals(g_ctf_objective_table, arg_0, team);
}

// Reports a blocked capture or return at most once every four seconds per player.
// @retail 0x2430a0
void ctf_warn_action_blocked(long player_index, bool flag)
{
	long absolute_index = player_index & 0xffff;

	if (ctf_options()->mode != 4 && absolute_index >= 0 && absolute_index < 16)
	{
		if (game_time_clock_tick_count() > g_ctf_objective_table->player_times[absolute_index])
		{
			s_event event;
			long subtype = flag ? 13 : 7;

			__assume(ctf_options() != NULL);
			game_engine_event_initialize_inline(&event, ctf_options()->engine_type == 9 ? 10 : 3, subtype);
			event.cause_player_index = player_index;
			event.cause_team = event_player_get(player_index)->team;
			game_engine_event_send(&event);
			g_ctf_objective_table->player_times[absolute_index] = game_time_clock_tick_count() + real_to_long((real)g_game_time_globals->ticks_per_second * 4.0f);
		}
	}
}

// Marks the round for extra time if the rules permit it and a flag or bomb is still in play.
// @retail 0x2431a0
void ctf_update_overtime_eligibility()
{
	s_ctf_options *options = ctf_options();

	g_ctf_objective_table->can_extend_round = false;
	if (options->objective_flags.flags & 2)
	{
		for (long i = 0; i < 9; i++)
		{
			s_team_entry *entry = game_engine_find_team_entry((short)i);

			if (entry)
			{
				bool carried = entry->lc != NONE;
				s_slot_flags flags = g_ctf_objective_table->flag_bits[i];
				bool dropped = flags.has_eligible_player_nearby;
				bool away = !flags.is_away_from_home;
				bool armed = options->engine_type == 9 && flags.is_planted;

				if (carried || dropped || armed || away && ctf_has_eligible_player_nearby(entry->object_index, NULL))
				{
					g_ctf_objective_table->can_extend_round = true;
					return;
				}
			}
		}
	}
}

// Announces which team defends this round to one player or to everyone in the single objective mode.
// @retail 0x243250
void ctf_announce_defending_team(long player_index)
{
	if (ctf_options()->mode != 4 && ctf_options()->team_mode == 1)
	{
		s_event event;

		game_engine_event_initialize_inline(&event, ctf_options()->engine_type == 9 ? 10 : 3, 6);
		event.cause_team = g_ctf_objective_table->defending_team;
		event.a = player_index;
		game_engine_event_send_inline(&event);
	}
}


// Changes the defending team, reassigns bases, respawns objectives and clears the overtime counter.
// @retail 0x2432e0
void ctf_set_defending_team(long team)
{
	if (ctf_options()->mode != 4)
		game_engine_delete_all_objectives();

	g_ctf_objective_table->defending_team = team;
	ctf_globals_changed(0x20);

	if (ctf_options()->mode != 4)
	{
		game_engine_assign_team_designators();
		ctf_announce_defending_team(NONE);
		for (long i = 0; i < 9; i++)
		{
			if (ctf_slot_is_active(i))
				ctf_slot_spawn_objective(i);
		}
	}

	g_ctf_objective_table->overtime_ticks = 0;
}

// @retail 0x243380
void c_game_engine_markers::v10()
{
	ctf_validate_objective_state();
}

// @retail 0x243390
void c_game_engine_markers::v14(long, s_stats *update_)
{
	s_marker_update *update = (s_marker_update *)update_;

	memset(update, 0, sizeof(s_marker_update));
	((c_engine_peer *)this)->p41(update_);
	update->defensive_team = game_engine_next_playing_team(NONE);
	update->flag_swap_time = 0;
	memset(update->a, 0xff, sizeof(update->a));
	memset(update->triples, 0xff, sizeof(update->triples));
	update->b80 = 0;
}

// Sets the flag or bomb tint to the color of its team slot.
// @retail 0x243a20
void ctf_apply_team_color(long object_index)
{
	s_slot_object *object = slot_object_get(object_index);

	if (object->slot != NONE)
	{
		long team = object->slot;
		color3f color = team_get_color((short)team);

		object_change_color_store(object_index, 0, (point3f const *)&color);
	}
}

// Checks whether the current rules and active teams require an objective in the given slot.
// @retail 0x243a80
bool ctf_slot_is_active(long slot)
{
	bool result = false;

	if (slot >= 0 && slot < 8)
	{
		long team_mode = ctf_options()->team_mode;

		if (team_mode != 2 && game_engine_team_has_players(slot))
		{
			if (team_mode == 1)
			{
				if (ctf_options()->engine_type == 9)
					result = slot != g_ctf_objective_table->defending_team;
				else
					result = slot == g_ctf_objective_table->defending_team;
			}
			else
			{
				result = true;
			}
		}
	}
	else if (slot == 8)
	{
		result = ctf_options()->team_mode == 2;
	}

	return result;
}

PRIVATE __forceinline short ctf_get_objective_team(short arg_0)
{
	return arg_0 == 8 ? NONE : arg_0;
}

// Checks for a player of an eligible team within pickup range and optionally returns the player index.
// @retail 0x244300
bool ctf_has_eligible_player_nearby(long object_index, long *player_index)
{
	bool result = false;
	s_ctf_constants *constants = mp_globals_block()->constants;
	real radius_squared = constants->pickup_radius * constants->pickup_radius;
	long slot = slot_object_get(object_index)->slot;
	long team = ctf_get_objective_team((short)slot);
	point3f position;

	object_get_world_position(object_index, &position);
	if (slot != NONE)
	{
		s_player_iterator iterator;

		iterator.data = g_player_records;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next_with_unit((long *)&iterator))
		{
			s_player_view *player = iterator.player;
			long player_team = player->team;
			long unit_index = player->unit_index;

			if ((ctf_options()->engine_type != 9 && player_team != team) || (ctf_options()->engine_type == 9 && player_team == team) || ctf_options()->team_mode == 2)
			{
				point3f unit_position;
				vector3f delta;

				object_get_world_position(unit_index, &unit_position);
				vector3d_from_points3d(&unit_position, &position, &delta);
				if (length_sq3f(&delta) < radius_squared)
				{
					result = true;
					if (player_index)
						*player_index = iterator.index;
					break;
				}
			}
		}
	}

	return result;
}

PRIVATE __forceinline real assault_get_site_x_offset(long arg_0, s_palette_source_globals const *arg_1, point3f *arg_2, real arg_3)
{
	point3f const *local_0 = &arg_1->marker_entries[arg_0].position;
	long local_1 = ((long const volatile *)local_0)[0];
	((long *)arg_2)[0] = local_1;
	real local_2 = arg_3 - arg_2->x;
	((long *)arg_2)[1] = ((long const volatile *)local_0)[1];
	((long *)arg_2)[2] = ((long const volatile *)local_0)[2];
	return local_2;
}

// Checks whether the unit is within the radius and height limits of an active enemy goal.
// @retail 0x244680
bool assault_is_in_arming_zone(long team, long unit_index)
{
	short own_slot = game_engine_find_team_designator(team);
	bool result = false;
	point3f position;
	s_slot_table *g;

	object_get_world_position(unit_index, &position);
	g = g_ctf_objective_table;
	for (long i = 0; i < 9; i++)
	{
		short slot_team = ((s_ctf_team_view *)g_multiplayer_match_state)->slot_teams[i];

		if (i != own_slot && slot_team != NONE && game_engine_team_has_players(slot_team))
		{
			for (long k = 0; k < 2; k++)
			{
				long marker_index = k == 0 ? g->b[i] : g->c[i];

				if (marker_index != NONE)
				{
					point3f const *bounds = k == 0 ? &g->bounds[0][i] : &g->bounds[1][i];
					point3f marker;
					real dx = assault_get_site_x_offset(marker_index, g_scenario, &marker, position.x);
					real dy = position.y - marker.y;

					if (dx * dx + dy * dy < bounds->x * bounds->x &&
						bounds->z > position.z - marker.z &&
						bounds->y > marker.z - position.z)
					{
						result = true;
						break;
					}
				}
			}
		}
	}

	return result;
}

PRIVATE __forceinline void ctf_get_home_position(long arg_0, s_palette_source_globals const *arg_1, point3f *arg_2)
{
	point3f const *local_0 = &arg_1->marker_entries[arg_0].position;
	long const *local_1 = (long const *)local_0;
	long local_2 = local_1[2];
	long local_3 = local_1[1];
	long local_4 = local_1[0];
	((long *)arg_2)[0] = local_4;
	((long *)arg_2)[1] = local_3;
	((long *)arg_2)[2] = local_2;
}

// Repairs the objective list and marks items away if held or displaced, returning true if nothing changed.
// @retail 0x2447f0
bool ctf_validate_objective_state()
{
	bool result = ctf_reconcile_objective_slots();

	for (long i = 0; i < 9; i++)
	{
		s_team_entry *entry = game_engine_find_team_entry((short)i);

		if (entry && entry->object_index != NONE && !(g_ctf_objective_table->flags[i] & 1))
		{
			if (entry->carrier_unit_index == NONE)
			{
				long marker_index = ctf_get_spawn_marker(i);
				point3f position;
				point3f marker;

				if (marker_index == NONE)
					continue;
				object_get_world_position(entry->object_index, &position);
				ctf_get_home_position(marker_index, g_scenario, &marker);
				real delta_x = marker.x - position.x;
				real delta_y = marker.y - position.y;
				real delta_z = marker.z - position.z;
				real distance_squared = delta_z * delta_z + delta_y * delta_y + delta_x * delta_x;
				if (!(distance_squared > 0.2f * 0.2f))
					continue;
			}

			g_ctf_objective_table->flags[i] |= 1;
			ctf_globals_changed(0x200);
			result = false;
		}
	}

	return result;
}

/* the scores of the players (0x1c bytes each at +0x304 of the multiplayer
   globals) */
struct s_ctf_player_score
{
	byte unknown00[8];
	short score;
	byte unknown0a[0x1c - 0x0a];
};

static inline s_ctf_player_score *ctf_player_scores()
{
	s_ctf_player_score *result = NULL;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		result = (s_ctf_player_score *)((byte *)g_multiplayer_match_state + 0x304);

	return result;
}

long object_get_root(long object_index);
bool game_engine_add_player_score(long delta, long player_index);
void item_get_carried_position(long object_index, point3f *position);

PRIVATE __forceinline long ctf_engine_player_points(long arg_0, s_mp_globals const *arg_1)
{
	long local_0 = 0;
	if (g_game_engine_table[arg_1->engine_index])
	{
		s_ctf_player_score const *local_1 = (s_ctf_player_score const *)((byte const *)arg_1 + 0x304);
		if (local_1)
			local_0 = local_1[arg_0 & 0xffff].score;
	}
	return local_0;
}

// Stores the highest scoring player on the item team, considering every player for a neutral item.
// @retail 0x240740
void ctf_slot_select_top_scorer(long object_index)
{
	long slot = slot_object_get(object_index)->slot;
	long best_player_index = NONE;
	long best_score = 0x80000000;
	s_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator) != 0)
	{
		if (slot == 8 || iterator.player->team == slot)
		{
			long score = ctf_engine_player_points(iterator.index, g_multiplayer_match_state);
			if (score > best_score)
			{
				best_player_index = iterator.index;
				best_score = score;
			}
		}
	}

	if (slot >= 0 && slot < 9)
		g_ctf_objective_table->objects[slot] = best_player_index;
}

void game_results_record_objective_holder(long player_index, long value14, long value10);
bool item_is_below_kill_plane(long item_index);
long players_first_active_local_player(void);
long players_next_active_local_player(long index);
void new_hud_flash_warning_icon(long arg_0, long arg_1, long arg_2, long arg_3);
void ctf_return_objective_home(long object_index, bool arg_1);

struct s_ctf_object_placement_view
{
	dword field_0;
	dword field_4 : 8;
	dword is_in_clusters : 1;
	dword field_d : 23;
};

PRIVATE __forceinline long players_next_occupied_local_slot(long arg_0)
{
	long local_0 = NONE;
	if (arg_0 == NONE)
		arg_0 = 0;
	else
		arg_0++;
	for (long local_1 = arg_0; local_1 < 4; local_1++)
	{
		if (g_local_player_assignments->entries[local_1] != NONE)
		{
			local_0 = local_1;
			break;
		}
	}
	return local_0;
}

// Tracks the holder, checks for nearby players, advances the return or fuse timer and alerts local players.
// @retail 0x240820
void __stdcall ctf_objective_update(long arg_0)
{
	s_slot_object *local_0 = slot_object_get(arg_0);
	dword local_1 = *(dword const *)((byte const *)ctf_options() + 0x230);
	long local_2 = local_0->slot;
	s_event local_3;

	if (local_2 == NONE)
		return;
	s_team_entry *local_4 = game_engine_find_team_entry((short)local_2);
	if (local_1 <= 5)
		local_1 = 5;

	if (ctf_options()->mode != 4 && local_2 >= 0 && local_2 < 9 && local_4)
	{
		bool local_8 = local_4->lc != NONE;
		bool local_9 = !(g_ctf_objective_table->flags[local_2] & 1);
		bool local_7 = false;
		long local_20 = ctf_options()->engine_type;
		bool local_6 = local_20 == 9 && (g_ctf_objective_table->flags[local_2] & 8) != 0;
		long local_10 = NONE;

		if (local_8)
		{
			game_results_record_objective_holder(local_4->lc, (local_20 == 9) + 1, local_4->team);
		}
		if ((local_8 || local_9) && g_ctf_objective_table->d[local_2] != NONE)
		{
			g_ctf_objective_table->d[local_2] = NONE;
			game_engine_globals_mark_changed(0x80);
		}

		if (!(ctf_options()->engine_type == 9 && local_9) && ctf_has_eligible_player_nearby(arg_0, &local_10))
		{
			if (!(g_ctf_objective_table->flags[local_2] & 4) && ((short *)g_ctf_objective_table->unattended_ticks)[local_2] > 4 * g_game_time_globals->ticks_per_second)
			{
				game_engine_event_initialize(ctf_options()->engine_type == 9 ? 10 : 3, ctf_options()->engine_type == 9 ? 0x10 : 0xc, &local_3);
				local_3.effect_team = ctf_get_objective_team((short)local_2);
				game_engine_event_set_cause_player(local_10, &local_3);
				game_engine_event_send(&local_3);
			}
			g_ctf_objective_table->flags[local_2] |= 4;
			local_7 = true;
			((short *)g_ctf_objective_table->unattended_ticks)[local_2] = 0;
		}
		else
		{
			if (!local_9 && !local_8)
				((short *)g_ctf_objective_table->unattended_ticks)[local_2]++;
			else
				((short *)g_ctf_objective_table->unattended_ticks)[local_2] = 0;
			g_ctf_objective_table->flags[local_2] &= ~4;
		}
		game_engine_globals_mark_changed(0x200);

		short local_11 = g_ctf_objective_table->d[local_2];
		if (local_11 != NONE && ((ctf_options()->engine_type == 9 && local_6) || !local_7))
		{
			long local_12 = g_ctf_objective_table->times[local_2] - 1;
			s_game_time_globals *local_23 = g_game_time_globals;
			if (local_12 < 0)
				local_12 = 0;
			else if (local_12 > local_23->ticks_per_second)
				local_12 = local_23->ticks_per_second;
			g_ctf_objective_table->times[local_2] = (short)local_12;
			if ((short)local_12 == 0)
			{
				g_ctf_objective_table->d[local_2] = (short)(local_11 - 1 < 0 ? 0 : ((dword)(local_11 - 1) > local_1 ? local_1 : local_11 - 1));
				game_engine_globals_mark_changed(0x80);

				if (g_ctf_objective_table->d[local_2] == 0)
				{
					if (!local_8 && TEST_FIELD_BIT(((s_ctf_object_placement_view const *)local_0)->is_in_clusters))
					{
						if (!(ctf_options()->engine_type == 9 && (g_ctf_objective_table->flags[local_2] & 2)) && (g_ctf_objective_table->flags[local_2] & 1))
						{
							game_engine_event_initialize(ctf_options()->engine_type == 9 ? 10 : 3, 4, &local_3);
							local_3.effect_team = ctf_get_objective_team((short)local_2);
							game_engine_event_send(&local_3);
						}
						ctf_return_objective_home(arg_0, false);
					}
					else
					{
						g_ctf_objective_table->times[local_2] = local_23->ticks_per_second;
					}
				}
				else
				{
					g_ctf_objective_table->times[local_2] = local_23->ticks_per_second;
				}
			}
		}

		if (item_is_below_kill_plane(arg_0))
		{
			game_engine_event_initialize(ctf_options()->engine_type == 9 ? 10 : 3, 4, &local_3);
			local_3.effect_team = ctf_get_objective_team((short)local_2);
			game_engine_event_send(&local_3);
			ctf_return_objective_home(arg_0, false);
		}
		ctf_slot_select_top_scorer(arg_0);
	}

	if (local_2 != NONE)
	{
		if (ctf_options()->engine_type != 9)
		{
			bool local_14 = local_4->lc != NONE;
			bool local_24 = !local_14 && (g_ctf_objective_table->flags[local_2] & 1);
			for (long local_15 = players_first_active_local_player(); local_15 != NONE; local_15 = players_next_occupied_local_slot(local_15))
			{
				long local_16 = local_15 == NONE ? NONE : g_local_player_assignments->entries[local_15];
				if (local_16 != NONE && ctf_player_get(local_16)->team == local_2)
				{
					if (local_14)
						new_hud_flash_warning_icon(local_15, 6, 1, 5);
					if (local_24)
						new_hud_flash_warning_icon(local_15, 5, 1, 6);
				}
			}
		}
		else if (g_ctf_objective_table->flags[local_2] & 2)
		{
			long local_17 = assault_get_bomb_target_team(arg_0);
			if (local_17 != NONE)
			{
				for (long local_18 = players_first_active_local_player(); local_18 != NONE; local_18 = players_next_active_local_player(local_18))
				{
					long local_19 = local_18 == NONE ? NONE : g_local_player_assignments->entries[local_18];
					if (local_19 != NONE && ctf_player_get(local_19)->team == local_17)
						new_hud_flash_warning_icon(local_18, 8, 1, NONE);
				}
			}
		}
	}
}


// @retail 0x240d70
void c_game_engine_markers::v40()
{
	s_ctf_engine_state *state = (s_ctf_engine_state *)g_multiplayer_match_state;
	if (g_game_engine_table[state->engine_index] && state->round_state == 1)
	{
		long const &first_mode = (long)ctf_options()->mode;
		if (first_mode == 4 || state->requested_round_state == 1)
		{
			long const &mode = (long)ctf_options()->mode;
			if (mode != 4)
				ctf_validate_objective_state();
			for (long i = 0; i < 9; i++)
			{
				s_team_entry *entry = game_engine_find_team_entry((short)i);

				if (entry)
					ctf_objective_update(entry->object_index);
			}
			if (ctf_options()->mode != 4)
			{
				ctf_update_overtime_eligibility();
				if (ctf_options()->mode != 4 && ctf_options()->team_mode == 1)
				{
					long team = g_ctf_objective_table->defending_team;

					if (team >= 0 && team < 8 && !game_engine_team_has_players(team))
						game_engine_win_round(NONE, false);
				}
			}
		}
	}
}

// Checks whether a teammate carrying the flag or bomb shares the vehicle with the player.
// @retail 0x241900
bool ctf_is_riding_with_carrier(long player_index)
{
	s_player_view *player = ctf_player_get(player_index);
	long unit_index = player->unit_index;
	bool result = false;

	if (unit_index != NONE)
	{
		long vehicle_index = object_get_root(unit_index);

		if (vehicle_index != unit_index)
		{
			s_player_iterator iterator;

			iterator.data = g_player_records;
			iterator.absolute_index = NONE;
			iterator.index = NONE;
			while (player_iterator_next_with_unit((long *)&iterator))
			{
				if (iterator.index != player_index &&
					iterator.player->team == player->team &&
					player_find_unit_item_of_type(iterator.index, 1) != NONE &&
					iterator.player->unit_index != NONE &&
					object_get_root(iterator.player->unit_index) == vehicle_index)
				{
					result = true;
				}
			}
		}
	}

	return result;
}

#pragma inline_depth(1)
// Awards the player a point, records the capture or detonation and announces the score.
// @retail 0x242e00
void ctf_award_objective_point(long player_index, long team)
{
	if (game_engine_add_player_score(1, player_index))
	{
		long local_0 = ctf_options()->engine_type == 9 ? 0x12 : 0xe;
		long local_1 = player_index & 0xffff;
		long local_2 = ctf_player_get(player_index)->team;
		game_results_add_statistic(local_1, local_2, local_0, 1);
	}

	{
		s_event event;

		game_engine_event_initialize_inline(&event, ctf_options()->engine_type == 9 ? 10 : 3, 5);
		event.cause_player_index = player_index;
		event.cause_team = event_player_get(player_index)->team;
		event.effect_team = team;
		game_engine_event_send_inline(&event);
	}
}
#pragma inline_depth(255)


// Builds a HUD marker at the flag or bomb and adds the item icon and timer.
// @retail 0x244240
bool ctf_build_objective_marker(s_marker_list *list, long object_index, point3f const *point)
{
	list->b0 = 1;
	list->b1 = 0;
	list->label_index = 1;
	item_get_carried_position(object_index, &list->position);
	if (ctf_options()->engine_type == 9)
	{
		list->base_height = 0.1f;
		list->maximum_lift = 0.1f;
	}
	else
	{
		list->base_height = 0.8f;
		list->maximum_lift = 0.1f;
	}
	list->screen_height_offset = 0.0f;
	list->ignored_object_index = object_index;
	list->primary_color = *(s_color_bits const *)point;
	list->secondary_color = *(s_color_bits const *)point;
	list->alpha = 1.0f;
	list->fill_fraction = 1.0f;
	list->count = 0;
	ctf_marker_add_item_icon(list, object_index, point);
	return true;
}

/* the player index of an absolute index (NONE when that player is free) */
/* copies of datum_get_absolute and index_to_datum_index (record_pool.cpp),
   which retail inlines here */
static inline byte *ctf_datum_get_absolute(s_record_pool *data, long index)
{
	byte *result = 0;

	if (index != NONE && index >= 0 && index < data->high_water_index)
	{
		byte *datum = data->data + data->size * index;

		if (*(short *)datum != 0)
			result = datum;
	}

	return result;
}

static inline long ctf_index_to_datum_index(s_record_pool *data, long index)
{
	long result = NONE;

	if (index != NONE)
		result = (*(short *)(data->data + data->size * index) << 16) | index;

	return result;
}

static inline long ctf_player_index_from_absolute(long absolute_index)
{
	s_record_pool *players = g_player_records;
	byte *datum = ctf_datum_get_absolute(players, absolute_index);
	long result = NONE;

	if (datum)
		result = ctf_index_to_datum_index(players, absolute_index);

	return result;
}

// @retail 0x2437a0
bool c_game_engine_markers::v16(dword flags, long, long update_)
{
	s_marker_update *update = (s_marker_update *)update_;
	bool result = true;
	dword mask = flags & 0x1f;
	s_slot_table *g;
	long i;

	if (mask)
		result = ((c_engine_peer *)this)->p43(mask, update_) != 0;

	g = g_ctf_objective_table;
	if ((flags & 0x20) && g->defending_team != update->defensive_team)
	{
		ctf_set_defending_team(update->defensive_team);
		g = g_ctf_objective_table;
	}

	if (flags & 0x80)
	{
		for (i = 0; i < 9; i++)
			g->d[i] = update->a[i];
	}

	if (flags & 0x100)
	{
		for (i = 0; i < 9; i++)
			g->e[i] = update->b[i];
	}

	if (flags & 0x200)
	{
		for (i = 0; i < 9; i++)
			g->flags[i] = update->c[i];
	}

	if (flags & 0x400)
	{
		for (i = 0; i < 3; i++)
		{
			g->triples[i].a = ctf_player_index_from_absolute(update->triples[i].a);
			g->triples[i].b = ctf_player_index_from_absolute(update->triples[i].b);
			g->triples[i].c = ctf_player_index_from_absolute(update->triples[i].c);
		}
	}

	return result;
}
void game_engine_return_objective(point3f const *point, long object_index);

// Places the bomb on the goal marker, records the planter, starts the fuse and announces the plant.
// @retail 0x242ba0
void assault_plant_bomb(long marker_index, long object_index, long player_index)
{
	long slot = slot_object_get(object_index)->slot;

	if (slot != NONE)
	{
		long marker_team = ctf_goal_get_team(marker_index);

		if (ctf_options()->engine_type == 9)
		{
			long absolute_index = player_index & 0xffff;

			game_results_add_statistic(absolute_index, ctf_player_get(player_index)->team, 0x13, 1);
			game_results_add_medal(absolute_index, 0x15, 1);
		}

		if (marker_index != NONE)
		{
			point3f point;
			s_slot_table *g;
			s_slot_object *object;

			ctf_marker_get_position(g_scenario->marker_entries, marker_index, &point);
			g_ctf_objective_table->is_drop_event_suppressed |= 1;
			game_engine_return_objective(&point, object_index);
			g = g_ctf_objective_table;
			g->is_drop_event_suppressed &= ~1;
			g->carriers[slot] = player_index;
			ctf_globals_changed(0x400);
			g->d[slot] = ctf_options()->scale_b;
			if (!g->d[slot])
				g->d[slot] = 10;
			g->times[slot] = g_game_time_globals->ticks_per_second;
			ctf_globals_changed(0x80);
			g->flags[slot] |= 2;
			ctf_globals_changed(0x200);

			{
				s_event event;

				game_engine_event_initialize_inline(&event, 10, 13);
				event.cause_player_index = player_index;
				event.cause_team = event_player_get(player_index)->team;
				event.effect_team = marker_team;
				game_engine_event_send_inline(&event);
			}

			object = slot_object_get(object_index);
			object->owner_object_index = NONE;
			object->credited_player_index = NONE;
			object->owner_team = NONE;
		}
	}
}

#include "flexible_surface_calls.h"

void hill_ring_draw(long tag, long group, long variant, long pass, void *context,
	point2f const *vertices, long count, point3f const *center, real radius,
	real perimeter, point3f const *color, real height);
struct s_sort_record;
typedef bool (__stdcall *t_record_fill)(long, void *, long, long, long, void *, s_sort_record *);
void render_queue_add_surface(short group, long tag, long kind, real distance, t_record_fill fill,
	dword value, void (__stdcall *callback)(void *), void *context, point3f const *position);

/* draws the circle of a slot's marker (a negative slot names the second set): 32 points around the
   marker's position at the slot's radius, eight per quadrant */
// @retail 0x244470
void __stdcall assault_draw_site_ring(long arg_0, long arg_1, long arg_2, long arg_3,
	long arg_4, long arg_5, void *arg_6)
{
	s_marker_entry *entry;
	point3f local_3;
	real local_2;
	if (arg_5 >= 0)
	{
		entry = &g_scenario->marker_entries[g_ctf_objective_table->b[arg_5]];
		local_3 = entry->position;
		local_2 = g_ctf_objective_table->bounds[0][arg_5].x;
	}
	else
	{
		long index = -1 - arg_5;

		entry = &g_scenario->marker_entries[g_ctf_objective_table->c[index]];
		local_3 = entry->position;
		local_2 = g_ctf_objective_table->bounds[1][index].x;
	}
	point2f local_4[32];
	for (long local_5 = 0; local_5 < 8; ++local_5)
	{
		real local_6 = (real)local_5 * 0.19634954631328583f;
		real sine = (real)sin(local_6);
		real cosine = (real)cos(local_6);
		point2f *first = &local_4[local_5];
		point2f *second = &local_4[local_5 + 8];
		point2f *third = &local_4[local_5 + 16];
		point2f *fourth = &local_4[local_5 + 24];
		first->x = local_3.x + sine * local_2;
		first->y = local_3.y + cosine * local_2;
		second->x = local_3.x + cosine * local_2;
		second->y = local_3.y - sine * local_2;
		third->x = local_3.x - sine * local_2;
		third->y = local_3.y - cosine * local_2;
		fourth->x = local_3.x - cosine * local_2;
		fourth->y = local_3.y + sine * local_2;
	}
	real local_9 = local_4[1].x - local_4[0].x;
	real local_10 = local_4[1].y - local_4[0].y;
	hill_ring_draw(arg_0, arg_2, arg_3, arg_4, arg_6, local_4, 32, &local_3,
		local_2, (real)sqrt(local_9 * local_9 + local_10 * local_10) * 32.f, g_color_rgb_white, 0.4f);
}

// Draws the transparent material layers of the bomb site ring when the render queue requests them.
// @retail 0x244610
void __stdcall assault_on_site_ring_draw(void *arg_0)
{
	material_draw_transparent_layers(arg_0, render_queue_fill_surface_record, assault_draw_site_ring);
}

// Queues the bomb site ring material and drawing callbacks at the given marker position.
// @retail 0x244630
void assault_queue_site_ring(long arg_1, point3f const *arg_0)
{
	byte *local_0 = (byte *)g_tag_instances[g_globals_tag->index & 0xffff].data;
	byte *local_1 = *(byte **)(local_0 + 0xc);
	byte *local_2 = *(byte **)(local_1 + 0x534);
	render_queue_add_surface(0, *(long *)(local_2 + 0xc4), NONE, 640.f,
		(t_record_fill)render_queue_fill_surface_record, (dword)assault_draw_site_ring, assault_on_site_ring_draw, (void *)arg_1, arg_0);
}

PRIVATE __forceinline void ctf_marker_get_position(s_marker_entry const *arg_0, long arg_1, point3f *arg_2)
{
    point3f const *local_1 = &arg_0[arg_1].position;
    long local_0 = ((long const *)local_1)[1];
    ((long *)arg_2)[0] = ((long const *)local_1)[0];
    ((long *)arg_2)[1] = local_0;
    ((long *)arg_2)[2] = ((long const *)local_1)[2];
}

// @retail 0x2417a0
void c_game_engine_markers::v35(long arg_0)
{
	point3f local_5;
	if (ctf_options()->engine_type == 9)
	{
		s_player_view *local_0 = ctf_player_get(arg_0);
		if (ctf_options()->team_mode != 2)
		{
			if ((byte)local_0->team == 0xff)
				return;
			s_team_entry *local_1 = game_engine_find_team_entry(local_0->team);
			if (!local_1 || local_1->object_index == NONE)
				return;
		}
		for (long local_2 = 0; local_2 < 9; ++local_2)
		{
			short local_3 = ((s_ctf_team_view *)g_multiplayer_match_state)->slot_teams[local_2];
			if (local_3 != NONE && local_3 != local_0->team && game_engine_team_has_players(local_3))
			{
				short local_4 = g_ctf_objective_table->b[local_2];
				if (local_4 != NONE)
				{
					ctf_marker_get_position(g_scenario->marker_entries, local_4, &local_5);
					assault_queue_site_ring(local_2, &local_5);
				}
				local_4 = g_ctf_objective_table->c[local_2];
				if (local_4 != NONE)
				{
					ctf_marker_get_position(g_scenario->marker_entries, local_4, &local_5);
					assault_queue_site_ring(-1 - local_2, &local_5);
				}
			}
		}
	}
}

#include "engine_peer.h"

PRIVATE inline bool ctf_team_is_enemy(short arg_0, short arg_1)
{
	c_engine_peer *local_0 = g_game_engine_table[g_multiplayer_match_state->engine_index];
	return local_0 && local_0->p27(arg_0, arg_1);
}
extern color3f *g_color_rgb_gray;
long player_get_index(long local_player_index);

// @retail 0x2419c0
void c_game_engine_markers::v36(long arg_0)
{
	s_marker_list local_14;
	s_marker_list local_31;
	long local_0 = player_get_index(arg_0);
	s_player_view *local_1 = ctf_player_get(local_0);
	bool local_2 = false;
	bool local_4 = false;
	bool local_3 = false;
	if (ctf_options()->engine_type == 9)
	{
		if (player_find_unit_item_of_type(local_0, 1) != NONE || ctf_is_riding_with_carrier(local_0))
		{
			if (ctf_options()->team_mode == 1)
				local_3 = true;
			else
				local_4 = true;
		}
	}
	else if (player_find_unit_item_of_type(local_0, 1) != NONE || ctf_is_riding_with_carrier(local_0))
		local_2 = true;
	if (ctf_options()->team_mode == 2)
	{
		s_team_entry *local_5 = game_engine_find_team_entry(8);
		if (local_5)
		{
			bool local_6 = !(bool)g_ctf_objective_table->flag_bits[8].is_away_from_home;
			bool local_7 = local_5->lc != NONE;
			bool local_8 = !local_6 && !local_7;
			bool local_10 = false;
			bool local_11 = false;
			s_color_bits local_9 = *(s_color_bits *)g_color_rgb_gray;
			if (local_7 && ctf_player_get(local_5->lc)->team == local_1->team)
				local_10 = true;
			if (ctf_options()->engine_type == 9 && g_ctf_objective_table->flag_bits[8].is_fully_charged)
				local_11 = true;
			bool local_12 = false;
			if (!local_7 || !local_10)
			{
				if (ctf_options()->engine_type == 9)
				{
					if (local_6 || local_8)
						local_12 = *(long *)((byte *)g_current_game_options + 0x23c) != 3;
					else if (local_7 && !local_10)
					{
						switch (*(long *)((byte *)g_current_game_options + 0x23c))
						{
						case 0: local_12 = true; break;
						case 2: local_12 = local_11; break;
						}
					}
				}
				else if (local_6 || local_8)
					local_12 = *(long *)((byte *)g_current_game_options + 0x23c) != 3;
				else if (local_7 && !local_10)
				{
					switch (*(long *)((byte *)g_current_game_options + 0x23c))
					{
					case 1: local_12 = true; break;
					case 2: local_12 = true; break;
					}
				}
			}
			if (local_12)
			{
				local_5 = game_engine_find_team_entry(8);
				if (local_5 && (local_5->lc == NONE || ctf_player_get(local_5->lc)->team != local_1->team))
				{
					if (ctf_build_objective_marker(&local_14, local_5->object_index, (point3f *)&local_9))
						hud_marker_draw_list(&local_14);
				}
			}
		}
	}
	for (long local_15 = 0; local_15 < 8; ++local_15)
	{
		if (ctf_team_is_active(local_15))
		{
			s_team_entry *local_16 = game_engine_find_team_entry((short)local_15);
			if ((local_15 == local_1->team && local_2) || (local_15 != local_1->team && local_4) || (local_15 == g_ctf_objective_table->defending_team && local_3))
			{
				long local_17 = game_engine_find_team_designator(local_15);
				if (local_17 != NONE)
				{
					for (long local_18 = 0; local_18 < 2; ++local_18)
					{
						long local_19 = local_18 == 0 ? g_ctf_objective_table->b[local_17] : g_ctf_objective_table->c[local_17];
						if (local_19 != NONE)
						{
							point3f local_20;
							ctf_marker_get_position(g_scenario->marker_entries, local_19, &local_20);
							if (ctf_build_goal_marker(&local_14, &local_20))
								hud_marker_draw_list(&local_14);
						}
					}
				}
			}
			if (local_16)
			{
				bool local_22 = !(bool)g_ctf_objective_table->flag_bits[local_15].is_away_from_home;
				bool local_23 = local_16->lc != NONE;
				bool local_24 = !local_22 && !local_23;
				bool local_25 = false;
				bool local_26 = false;
				color3f local_27 = team_get_color((short)local_15);
				s_color_bits local_28 = *(s_color_bits *)&local_27;
				if (local_23 && ctf_player_get(local_16->lc)->team == local_1->team)
					local_25 = true;
				if (ctf_options()->engine_type == 9 && g_ctf_objective_table->flag_bits[local_15].is_fully_charged)
					local_26 = true;
				bool local_29 = false;
				if (!local_23 || !local_25)
				{
					if (ctf_options()->engine_type == 9)
					{
						if (local_15 == local_1->team)
							local_29 = true;
						else
						{
							switch (*(long *)((byte *)g_current_game_options + 0x23c))
							{
							case 0: local_29 = true; break;
							case 1: local_29 = local_24; break;
							case 2: local_29 = local_26; break;
							}
						}
					}
					else if (local_15 != local_1->team)
						local_29 = true;
					else
					{
						switch (*(long *)((byte *)g_current_game_options + 0x23c))
						{
						case 0: if (local_24) local_29 = true; break;
						case 1: local_29 = true; break;
						case 2: local_29 = !local_22; break;
						}
					}
				}
				if (local_29)
				{
					if (ctf_build_objective_marker(&local_31, local_16->object_index, (point3f *)&local_28))
						hud_marker_draw_list(&local_31);
				}
			}
		}
	}
	if (local_0 != NONE)
	{
		s_player_view *player = ctf_player_get(local_0);

		if (player->unit_index != NONE)
		{
			s_player_iterator local_32;
			local_32.data = g_player_records;
			local_32.absolute_index = NONE;
			local_32.index = NONE;
			while (player_iterator_next((long *)&local_32))
			{
				if (local_32.index != local_0)
				{
					if (!ctf_team_is_enemy(local_32.player->team, player->team))
					{
						if (player_marker_build(local_32.index, &local_14))
						{
							long local_35 = player_find_unit_item_of_type(local_32.index, 1);
							if (local_35 != NONE)
							{
								long local_36 = slot_object_get(local_35)->slot;
								if (local_36 != NONE)
								{
									s_color_bits local_38;
									if (local_36 == 8)
										local_38 = *(s_color_bits *)g_color_rgb_gray;
									else
									{
										color3f local_37 = team_get_color((short)local_36);
										local_38 = *(s_color_bits *)&local_37;
									}
									ctf_marker_add_item_icon(&local_14, local_35, (point3f *)&local_38);
								}
							}
							hud_marker_draw_list(&local_14);
						}
					}
				}
			}
		}
	}
}
