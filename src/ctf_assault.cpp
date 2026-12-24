// @flags /O2 /arch:SSE /Gr
/* The game engine of Capture the Flag and of Assault, which is the same game with bombs that are carried to
   the goals of the others. It creates the flags and bombs, follows them while they are carried, dropped,
   planted and returned, scores, tells the clients about it and draws the markers and the rings of the bomb
   sites. */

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

#include "view_context_storage.h"

/* The state of the flags or bombs. The markers belong to the bases of the map, which
   game_engine_find_team_designator gives to the teams: a is the marker where an item starts, b and c are
   those of the two goals, and bounds has the sizes of the goals. The rest belongs to the items, 0 to 7 for
   the teams and 8 for the neutral one: d is the seconds until a lying item goes home or a planted bomb
   explodes, times the ticks left of the current second, e the ticks that a bomb was charged (-1 for none),
   carriers the players who planted the bombs and objects the best scorers. */
s_slot_table *g_ctf_objective_table;

/* the two colors (alpha, then red, green and blue) of the markers drawn by
   ctf_build_goal_marker */
color4f g_hud_marker_style_colors[2] =
{
	{ 1.0f, 0.4588235318660736f, 0.729411780834198f, 1.0f },
	{ 1.0f, 0.8078431487083435f, 0.5607843399047852f, 0.8705882430076599f },
};

/* the object fields that this file reads, of items and of units */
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

/* The options of the engine in g_current_game_options. mode is 4 on a client. engine_type is 9 in Assault. In
   the objective flags bit 1 allows extra time, and bit 5 lets a dropped bomb keep its charge. return_time is
   the time of a dropped item in seconds. team_mode is 0 when each team has an item, 1 when only one team
   defends, 2 for one neutral item. scale_a is the arming time of a bomb and scale_b its fuse, in seconds. */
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

/* Marks parts of the game's state as changed, so that the clients get them: 0x20 the defending team, 0x80 the
   timers, 0x100 the charge of the bombs, 0x200 the flags of the slots, 0x400 the players who planted the
   bombs. */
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

struct s_marker_update;

/* what c_game_engine_markers::v3 is asked, see there */
struct s_ctf_query
{
	byte unknown00[0xc];
	dword flags;
};

/* The engine. Its messages are events of type 3 in Capture the Flag and 10 in Assault, with the subtypes 0 a
   player joined, 1 item taken, 2 dropped, 3 returned by a player, 4 returned by itself, 5 score, 6 the
   defending team, 7 return refused, 13 score refused, and 12 (in Assault 16) someone near an item that lay
   alone for a while. In Assault 13 is a planted bomb, 14 the start of the arming and 15 an armed bomb. */
c_game_engine_markers g_ctf_assault_engine;
/* the engine pointer that is copied into g_game_engine_table at start-up */
c_game_engine *g_game_engine_ctf_assault = &g_ctf_assault_engine;

/* The state as it is sent to a client: a holds the timers in seconds, b the charge of the bombs and c the
   flags of the slots. */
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

// Tells whether a base can be used on this map: it needs a place for an item or a goal.
// @retail 0x2420a0
bool c_game_engine_markers::v26(long index)
{
	long none = NONE;

	if (g_ctf_objective_table->a[index] == none && g_ctf_objective_table->b[index] == none)
		return false;
	return true;
}

// Gives the status message for a player who carries the flag (0xb) or the bomb (0x13), or -1. flag lets a
// message of the general rules take its place.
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

// Returns the part of the arming time that a bomb was charged, from 0 to 1. An armed bomb gives 1.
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

// Copies the parts of the state that flags asks for into a client's update, and leaves in flags the parts
// that were different. The bits 0 to 4 belong to the general rules; for the others see ctf_globals_changed.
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

/* true when a marker with these flags is used in the current team mode: bit 0 is for an item for each team, 1
   for a single defending team, 2 for a neutral item */
#define MARKER_APPLIES(flags, options) \
	(((flags) & 1) && (options)->team_mode != 1 && (options)->team_mode != 2 || \
	 ((flags) & 2) && (options)->team_mode == 1 || \
	 ((flags) & 4) && (options)->team_mode == 2)

// Finds the markers of a team designator that the rules use: with team_only the place where its item starts,
// else its goals. Returns the first and stores another one in second.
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

PRIVATE __forceinline void ctf_marker_get_position(s_marker_entry const *entries, long marker_index, point3f *result);

// Computes the size of the two goals of a base from the markers around them: the radius (x, at least 0.5) and
// how far they reach down (y) and up (z), with 0.1 and 0.9 units added.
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

/* The color of a goal marker for the player of the view: the second one for the player types 1 and 3. */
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

/* the same as marker_color, inlined */
PRIVATE __forceinline s_color_bits *ctf_get_marker_color()
{
    s_color_bits *color = (s_color_bits *)((byte *)g_hud_marker_style_colors + 4);
    if (g_render_view_storage.view_context.local_user != NONE)
    {
        long player_index = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];
        if (player_index != NONE)
        {
            s_player_view *player = (s_player_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
            if (player->type == 1 || player->type == 3)
                color = (s_color_bits *)((byte *)(g_hud_marker_style_colors + 1) + 4);
        }
    }
    return color;
}

// Builds the HUD marker of a goal.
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

// Adds the icon of a flag or bomb to a marker, in the color given as point. The icon is filled by the part of
// the return time, or of the fuse of a planted bomb, that is left.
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

#include "collision_instance_markers.h"

// @retail 0x244930 deleting c_marker_collection

// Builds the marker of an instance of geometry in the caller's memory. value is the instance.
// @retail 0x244bb0
c_marker_collection::c_marker_object *c_marker_collection::create(dword value, void *memory)
{
	return new (memory) c_marker_object(value, level_section);
}

/* a sphere of the list below */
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

/* a cylinder of the list below, along an axis from its position */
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

/* spheres and cylinders for collision tests, up to 256 of each */
struct s_line_list
{
	short sphere_count;
	short cylinder_count;
	byte unknown04[4];
	s_line_a lines_a[0x100];
	s_line_b lines_b[0x100];
};

PRIVATE inline void collision_set_capsule_point(point3f *point, real position_x, real position_y, real position_z)
{
	point->x = position_x;
	point->y = position_y;
	point->z = position_z;
}

// Adds an upright capsule to the list. position is the center of its upper sphere, and the lower one is
// height below it. Without a height the capsule is a single sphere. What does not fit in the list is left
// out.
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

/* the teams of the bases and the list of flags and bombs in the multiplayer globals */
struct s_ctf_team_view
{
	byte unknown00[0x10];
	short slot_teams[9];
	byte unknown22[0xc18 - 0x22];
	long team_count;
	s_team_entry teams[1];
};

/* the object placement data of object_placement_set_defaults/object_new_from_placement */
struct s_object_placement
{
	byte unknown00[0x1c];
	point3f position;
	byte unknown28[0xc4 - 0x28];
};

/* the iterator of player_iterator_next_with_unit */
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

/* copies of game_engine_is_team_game and game_engine_team_has_players, to match the original's code */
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
long ctf_find_nearby_goal(s_ctf_goal_query query, long team);
void ctf_warn_action_blocked(long player_index, bool flag);
void ctf_update_overtime_eligibility();
void ctf_announce_defending_team(long player_index);
void ctf_set_defending_team(long team);
void ctf_apply_team_color(long object_index);
bool ctf_slot_is_active(long slot);
bool ctf_has_eligible_player_nearby(long object_index, long *player_index);
bool assault_is_in_arming_zone(long team, long unit_index);
bool ctf_validate_objective_state();

// Returns the number of the game type: 1 for Capture the Flag, 9 for Assault.
// @retail 0x240140
long c_game_engine_markers::v22()
{
	return ctf_options()->engine_type == 9 ? 9 : 1;
}

// Sets up the state for a map: finds the places and goals of all bases, and clears the rest.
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

// Creates the items of a new game, except on a client. With a single defending team it chooses that team
// first.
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

// Welcomes a player who joined, and tells the player which team defends.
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

// Returns the speed factor of a player. The options give a carrier 0.75, 1 or 1.25.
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

// Returns the player that ctf_slot_select_top_scorer chose for an item, or -1.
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

// Gives a player who killed a carrier the statistic and the medal for it.
// @retail 0x240ee0
void c_game_engine_markers::v0(long killer, long victim, bool suicide, long)
{
	if (killer != NONE && victim != NONE && !suicide && player_find_unit_item_of_type(victim, 1) != NONE)
	{
		long absolute_index = killer & 0xffff;
		s_player_view const *killer_player = ctf_player_get(killer);

		if (ctf_options()->engine_type == 9)
		{
			long team = killer_player->team;
			game_results_add_statistic(absolute_index, team, 0x14, 1);
			game_results_add_medal(absolute_index, 0x16, 1);
		}
		else
		{
			long team = killer_player->team;
			game_results_add_statistic(absolute_index, team, 0x10, 1);
			game_results_add_medal(absolute_index, 0x13, 1);
		}
	}
}

// Chooses the message for the death of a carrier: 0x27 for a flag, 0x28 for a bomb, -1 for any other death.
// @retail 0x240f90
long c_game_engine_markers::v1(long killer, long victim, bool suicide)
{
	long result = NONE;

	if (killer != result && victim != result && !suicide && player_find_unit_item_of_type(victim, 1) != result)
		result = ctf_options()->engine_type == 9 ? 0x28 : 0x27;

	return result;
}

// Colors an item that was added to the list of flags and bombs.
// @retail 0x240fe0
void c_game_engine_markers::v43(long object_index)
{
	ctf_apply_team_color(object_index);
}

// A unit took a flag or bomb: marks it as away from home, stops its timer and sends the message. The player
// gets the statistic, and for a flag the medal, only if the item was at home.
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

/* the team that an event names: none for the neutral slot 8 */
PRIVATE __forceinline short ctf_drop_event_team(short slot)
{
	short team = NONE;
	if (slot != 8)
		team = slot;
	return team;
}

// A unit dropped a flag or bomb: starts the return timer if the item is away from home, and sends the message
// unless the drop is a part of a return. A bomb loses its charge if the options do not keep it.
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

// Adjusts the ticks left of a round. In its last five seconds the round gets at least five more seconds,
// again and again, while an item is in play and the options allow it. a makes the extra time run.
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

// Returns the team that gets the first base: the one that defends, or the next team that plays if bit 3 of
// the scenario's flags is set.
// @retail 0x2413c0
long c_game_engine_markers::v48()
{
	if (g_scenario->flags & 8)
		return game_engine_next_playing_team(NONE);

	return g_ctf_objective_table->defending_team;
}

// Tells whether something with conditions is valid for a player. Its flags ask for the item of the player's
// team, or of the only defending team, to be away from home (1 and 4) or at home (2 and 8). 1 and 2 are for
// Capture the Flag, 4 and 8 for Assault, but the original tests 1 and 4 in both games. The local away is true
// at home.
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

/* the fields of the multiplayer globals that ctf_engine_running reads */
struct s_ctf_engine_state
{
	byte unknown00[0x6c];
	short round_state;
	byte unknown6e[0xc04 - 0x6e];
	long requested_round_state;
	byte unknownc08[0xc14 - 0xc08];
	long engine_index;
};

/* a copy of game_engine_is_round_active, inlined to match the original's code */
static inline bool ctf_engine_running()
{
	s_ctf_engine_state *g = (s_ctf_engine_state *)g_multiplayer_match_state;
	bool result = false;

	if (g_game_engine_table[g->engine_index] && g->round_state == 1 && (g_current_game_options->mode == 4 || g->requested_round_state == 1))
		result = true;

	return result;
}

// Tells whether a player may pick up an item: not the flag of the player's own team, not the bomb of another
// team, and not a planted bomb. Nothing may be picked up while no round runs.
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

// The state of the round changes to value. When a round begins (1), the next team defends.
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

// Tells whether the rules give a carrier a bonus: 1 camouflage, 2 more damage, 3 less damage taken. The
// general rules decide for the others.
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

// Returns the marker where the item of a team, or the neutral one (8), starts, or -1.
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

// Creates a flag or bomb, by the game type, at a point and returns its object index.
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

// Clears a slot, creates its item at home and adds it to the list of flags and bombs. The point is copied by
// parts to match the original's code.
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
		point3f const *marker_point = marker_position(marker_index);
		long y_bits = ((long const *)marker_point)[1];
		((long *)&point)[0] = ((long const *)marker_point)[0];
		((long *)&point)[1] = y_bits;
		((long *)&point)[2] = ((long const *)marker_point)[2];
		long object_index = ctf_create_objective(&point);

		if (object_index != NONE)
			game_engine_register_objective(object_index, slot);
	}
}

// Deletes items whose slot is not in play or taken already, and creates missing ones. True if all was in
// order.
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

		/* The slot is read again after the call to match the original's code. */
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

// Finds the team whose goal a planted bomb lies at, within 0.3 units, or returns -1.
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

// Brings a flag or bomb back to its place and clears its timer and flags. A planted bomb explodes first,
// unless skips_detonation is set or the game is ending, and its planter scores if it lies at a goal. Any
// other bomb shows the effect of a return.
// @retail 0x242660
void ctf_return_objective_home(long object_index, bool skips_detonation)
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

			if (!skips_detonation && (g_ctf_objective_table->flags[slot] & 2))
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
				vector3f up = *g_real_math_up3d;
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
				markers[3].forward.i = 0.0f - up.i;
				markers[3].forward.j = 0.0f - up.j;
				markers[3].forward.k = 0.0f - up.k;
				markers[4].forward = up;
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
		/* This call is not inlined, to match the original's code. */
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

/* Finds a goal within one unit where the team can score: one of its own for a flag; for a bomb one of another
   team, or of the only defending team. The copy by parts and the volatile read match the original's code. */
PRIVATE __forceinline long ctf_search_team_goals(s_slot_table *g, s_ctf_goal_query const &query, long team)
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
						point3f const *marker_point = marker_position(marker_index);
						((long *)&marker)[0] = ((long const *)marker_point)[0];
						long z_bits = ((long const *)marker_point)[2];
						((long *)&marker)[1] = ((long const *)marker_point)[1];
						((long *)&marker)[2] = z_bits;

						g = g_ctf_objective_table;
						point3f const *point = *(point3f const *const volatile *)&query.carrier_position;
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
long ctf_find_nearby_goal(s_ctf_goal_query query, long team)
{
	return ctf_search_team_goals(g_ctf_objective_table, query, team);
}

// Tells a player that a score (flag true) or a return was refused, at most once in four seconds.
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

// Notes whether the round may get extra time: the options allow it, and an item is carried, has a player who
// can take it nearby, or is a planted bomb. The local away is true for an item at home.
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

// Tells one player, or everyone for -1, which team defends, if only one does.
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

// Makes a team the defender: gives the teams new bases, creates the items anew and clears the extra time. A
// client only notes the team.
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

// Puts the items in order when this machine takes over the game from another.
// @retail 0x243380
void c_game_engine_markers::v10()
{
	ctf_validate_objective_state();
}

// Fills a client's update with the state at the start of a game.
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

// Gives a flag or bomb the color of its team.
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

// Tells whether a slot has an item under the rules: with one defending team that team's flag, but the bombs
// of all others; with a neutral item only slot 8; else one for each team with players.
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

/* the same as ctf_drop_event_team */
PRIVATE __forceinline short ctf_get_objective_team(short slot)
{
	return slot == 8 ? NONE : slot;
}

// Tells whether a living player who could take the item is near it: an enemy for a flag, a player of its own
// team for a bomb, anyone for a neutral item. Stores the player's index if asked to.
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

/* Copies the position of a marker and returns the distance to it along x. Written this way to match the
   original's code. */
PRIVATE __forceinline real assault_get_site_x_offset(long marker_index, s_palette_source_globals const *scenario, point3f *result, real origin_x)
{
	point3f const *marker_point = &scenario->marker_entries[marker_index].position;
	long x_bits = ((long const volatile *)marker_point)[0];
	((long *)result)[0] = x_bits;
	real x_offset = origin_x - result->x;
	((long *)result)[1] = ((long const volatile *)marker_point)[1];
	((long *)result)[2] = ((long const volatile *)marker_point)[2];
	return x_offset;
}

// Tells whether a unit is inside a goal of another team that has players, by the sizes that
// ctf_compute_goal_bounds found. There the unit's bomb can be armed.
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

/* Copies the position of a marker, in this order to match the original's code. */
PRIVATE __forceinline void ctf_get_home_position(long marker_index, s_palette_source_globals const *scenario, point3f *result)
{
	point3f const *marker_point = &scenario->marker_entries[marker_index].position;
	long const *point_bits = (long const *)marker_point;
	long z_bits = point_bits[2];
	long y_bits = point_bits[1];
	long x_bits = point_bits[0];
	((long *)result)[0] = x_bits;
	((long *)result)[1] = y_bits;
	((long *)result)[2] = z_bits;
}

// Puts the list of items in order and marks an item as away from home if it is carried or lies more than 0.2
// units from its place. True if nothing changed.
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

/* the score of a player: 0x1c bytes each, from +0x304 of the multiplayer globals */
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

PRIVATE __forceinline long ctf_engine_player_points(long player_index, s_mp_globals const *globals)
{
	long points = 0;
	if (g_game_engine_table[globals->engine_index])
	{
		s_ctf_player_score const *scores = (s_ctf_player_score const *)((byte const *)globals + 0x304);
		if (scores)
			points = scores[player_index & 0xffff].score;
	}
	return points;
}

// Stores for an item the player of its team with the highest score, or of all players for a neutral item.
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
void new_hud_flash_warning_icon(long user_index, long icon_index, long flash_count, long cancelled_icon);
void ctf_return_objective_home(long object_index, bool skips_detonation);

/* the start of an object, with the bit that tells that it is entered in the clusters */
struct s_ctf_object_placement_view
{
	dword field_0;
	dword field_4 : 8;
	dword is_in_clusters : 1;
	dword field_d : 23;
};

/* the next of the four local users after start_slot (-1 for the first) who has a player, or -1 */
PRIVATE __forceinline long players_next_occupied_local_slot(long start_slot)
{
	long result = NONE;
	if (start_slot == NONE)
		start_slot = 0;
	else
		start_slot++;
	for (long user_index = start_slot; user_index < 4; user_index++)
	{
		if (g_local_player_assignments->entries[user_index] != NONE)
		{
			result = user_index;
			break;
		}
	}
	return result;
}

// Updates one flag or bomb each tick. Records who holds it, and sends a message when a player comes near
// after it lay alone for more than four seconds. The timer counts seconds; it waits while such a player is
// near, except for an armed bomb. At its end, or below the map, the item goes home, and a planted bomb
// explodes. The icons of the HUD warn the local players of the item's team that a flag is carried or lies
// away from home, and those at whose goal a bomb is planted.
// @retail 0x240820
void __stdcall ctf_objective_update(long object_index)
{
	s_slot_object *object = slot_object_get(object_index);
	dword return_seconds = *(dword const *)((byte const *)ctf_options() + 0x230);
	long slot_index = object->slot;
	s_event event;

	if (slot_index == NONE)
		return;
	s_team_entry *entry = game_engine_find_team_entry((short)slot_index);
	if (return_seconds <= 5)
		return_seconds = 5;

	if (ctf_options()->mode != 4 && slot_index >= 0 && slot_index < 9 && entry)
	{
		bool is_carried = entry->lc != NONE;
		bool is_at_home = !(g_ctf_objective_table->flags[slot_index] & 1);
		bool has_player_nearby = false;
		long game_type = ctf_options()->engine_type;
		bool is_armed = game_type == 9 && (g_ctf_objective_table->flags[slot_index] & 8) != 0;
		long nearby_player_index = NONE;

		if (is_carried)
		{
			game_results_record_objective_holder(entry->lc, (game_type == 9) + 1, entry->team);
		}
		if ((is_carried || is_at_home) && g_ctf_objective_table->d[slot_index] != NONE)
		{
			g_ctf_objective_table->d[slot_index] = NONE;
			game_engine_globals_mark_changed(0x80);
		}

		if (!(ctf_options()->engine_type == 9 && is_at_home) && ctf_has_eligible_player_nearby(object_index, &nearby_player_index))
		{
			if (!(g_ctf_objective_table->flags[slot_index] & 4) && ((short *)g_ctf_objective_table->unattended_ticks)[slot_index] > 4 * g_game_time_globals->ticks_per_second)
			{
				game_engine_event_initialize(ctf_options()->engine_type == 9 ? 10 : 3, ctf_options()->engine_type == 9 ? 0x10 : 0xc, &event);
				event.effect_team = ctf_get_objective_team((short)slot_index);
				game_engine_event_set_cause_player(nearby_player_index, &event);
				game_engine_event_send(&event);
			}
			g_ctf_objective_table->flags[slot_index] |= 4;
			has_player_nearby = true;
			((short *)g_ctf_objective_table->unattended_ticks)[slot_index] = 0;
		}
		else
		{
			if (!is_at_home && !is_carried)
				((short *)g_ctf_objective_table->unattended_ticks)[slot_index]++;
			else
				((short *)g_ctf_objective_table->unattended_ticks)[slot_index] = 0;
			g_ctf_objective_table->flags[slot_index] &= ~4;
		}
		game_engine_globals_mark_changed(0x200);

		short seconds_left = g_ctf_objective_table->d[slot_index];
		if (seconds_left != NONE && ((ctf_options()->engine_type == 9 && is_armed) || !has_player_nearby))
		{
			long ticks_left = g_ctf_objective_table->times[slot_index] - 1;
			s_game_time_globals *time_globals = g_game_time_globals;
			if (ticks_left < 0)
				ticks_left = 0;
			else if (ticks_left > time_globals->ticks_per_second)
				ticks_left = time_globals->ticks_per_second;
			g_ctf_objective_table->times[slot_index] = (short)ticks_left;
			if ((short)ticks_left == 0)
			{
				g_ctf_objective_table->d[slot_index] = (short)(seconds_left - 1 < 0 ? 0 : ((dword)(seconds_left - 1) > return_seconds ? return_seconds : seconds_left - 1));
				game_engine_globals_mark_changed(0x80);

				if (g_ctf_objective_table->d[slot_index] == 0)
				{
					if (!is_carried && TEST_FIELD_BIT(((s_ctf_object_placement_view const *)object)->is_in_clusters))
					{
						if (!(ctf_options()->engine_type == 9 && (g_ctf_objective_table->flags[slot_index] & 2)) && (g_ctf_objective_table->flags[slot_index] & 1))
						{
							game_engine_event_initialize(ctf_options()->engine_type == 9 ? 10 : 3, 4, &event);
							event.effect_team = ctf_get_objective_team((short)slot_index);
							game_engine_event_send(&event);
						}
						ctf_return_objective_home(object_index, false);
					}
					else
					{
						g_ctf_objective_table->times[slot_index] = time_globals->ticks_per_second;
					}
				}
				else
				{
					g_ctf_objective_table->times[slot_index] = time_globals->ticks_per_second;
				}
			}
		}

		if (item_is_below_kill_plane(object_index))
		{
			game_engine_event_initialize(ctf_options()->engine_type == 9 ? 10 : 3, 4, &event);
			event.effect_team = ctf_get_objective_team((short)slot_index);
			game_engine_event_send(&event);
			ctf_return_objective_home(object_index, false);
		}
		ctf_slot_select_top_scorer(object_index);
	}

	if (slot_index != NONE)
	{
		if (ctf_options()->engine_type != 9)
		{
			bool is_held = entry->lc != NONE;
			bool is_dropped = !is_held && (g_ctf_objective_table->flags[slot_index] & 1);
			for (long user_index = players_first_active_local_player(); user_index != NONE; user_index = players_next_occupied_local_slot(user_index))
			{
				long player_index = user_index == NONE ? NONE : g_local_player_assignments->entries[user_index];
				if (player_index != NONE && ctf_player_get(player_index)->team == slot_index)
				{
					if (is_held)
						new_hud_flash_warning_icon(user_index, 6, 1, 5);
					if (is_dropped)
						new_hud_flash_warning_icon(user_index, 5, 1, 6);
				}
			}
		}
		else if (g_ctf_objective_table->flags[slot_index] & 2)
		{
			long target_team = assault_get_bomb_target_team(object_index);
			if (target_team != NONE)
			{
				for (long target_user_index = players_first_active_local_player(); target_user_index != NONE; target_user_index = players_next_active_local_player(target_user_index))
				{
					long target_player_index = target_user_index == NONE ? NONE : g_local_player_assignments->entries[target_user_index];
					if (target_player_index != NONE && ctf_player_get(target_player_index)->team == target_team)
						new_hud_flash_warning_icon(target_user_index, 8, 1, NONE);
				}
			}
		}
	}
}

// Updates the game each tick. Puts the items in order, updates them and notes whether extra time is due. The
// round ends without a winner if the only defending team has no players left. On a client only the warnings
// on the HUD are updated.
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

// Tells whether a player rides in the same vehicle as a teammate who carries the flag or bomb.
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

// Gives a player a point for a captured flag or a bomb that exploded at the goal of team, and announces it.
// The statistic counts only if the point did.
// @retail 0x242e00
void ctf_award_objective_point(long player_index, long team)
{
	if (game_engine_add_player_score(1, player_index))
	{
		long statistic = ctf_options()->engine_type == 9 ? 0x12 : 0xe;
		long absolute_index = player_index & 0xffff;
		long player_team = ctf_player_get(player_index)->team;
		game_results_add_statistic(absolute_index, player_team, statistic, 1);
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

// Builds the HUD marker over a flag or bomb, with its icon, in the color given as point.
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

/* copies of datum_get_absolute and index_to_datum_index (record_pool.cpp), inlined to match the original's
   code */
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

/* the player index for a position in the player table, or -1 if that place is free */
static inline long ctf_player_index_from_absolute(long absolute_index)
{
	s_record_pool *players = g_player_records;
	byte *datum = ctf_datum_get_absolute(players, absolute_index);
	long result = NONE;

	if (datum)
		result = ctf_index_to_datum_index(players, absolute_index);

	return result;
}

// Takes over on a client the parts of the state that flags names, see ctf_globals_changed. False if the
// general rules could not use theirs.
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

// Puts a bomb on a goal marker, notes the player who planted it, starts the fuse (10 seconds if the options
// have none) and announces it. The bomb then belongs to nobody.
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

/* Draws the ring around a goal for one pass of its material: 32 points, eight in each quadrant, at the radius
   of the goal. A base below 0 means the second goal of the base -1 - base_index. */
// @retail 0x244470
void __stdcall assault_draw_site_ring(long tag_index, long unused, long group, long variant,
	long pass, long base_index, void *context)
{
	s_marker_entry *entry;
	point3f center;
	real radius;
	if (base_index >= 0)
	{
		entry = &g_scenario->marker_entries[g_ctf_objective_table->b[base_index]];
		center = entry->position;
		radius = g_ctf_objective_table->bounds[0][base_index].x;
	}
	else
	{
		long index = -1 - base_index;

		entry = &g_scenario->marker_entries[g_ctf_objective_table->c[index]];
		center = entry->position;
		radius = g_ctf_objective_table->bounds[1][index].x;
	}
	point2f vertices[32];
	for (long step = 0; step < 8; ++step)
	{
		real angle = (real)step * 0.19634954631328583f;
		real sine = (real)sin(angle);
		real cosine = (real)cos(angle);
		point2f *first = &vertices[step];
		point2f *second = &vertices[step + 8];
		point2f *third = &vertices[step + 16];
		point2f *fourth = &vertices[step + 24];
		first->x = center.x + sine * radius;
		first->y = center.y + cosine * radius;
		second->x = center.x + cosine * radius;
		second->y = center.y - sine * radius;
		third->x = center.x - sine * radius;
		third->y = center.y - cosine * radius;
		fourth->x = center.x - cosine * radius;
		fourth->y = center.y + sine * radius;
	}
	real side_x = vertices[1].x - vertices[0].x;
	real side_y = vertices[1].y - vertices[0].y;
	hill_ring_draw(tag_index, group, variant, pass, context, vertices, 32, &center,
		radius, (real)sqrt(side_x * side_x + side_y * side_y) * 32.f, g_color_rgb_white, 0.4f);
}

// Draws the transparent layers of a bomb site ring when its turn in the render queue comes.
// @retail 0x244610
void __stdcall assault_on_site_ring_draw(void *submission)
{
	material_draw_transparent_layers(submission, render_queue_fill_surface_record, assault_draw_site_ring);
}

// Puts the ring of a bomb site at a position into the render queue. base_index is as in
// assault_draw_site_ring.
// @retail 0x244630
void assault_queue_site_ring(long base_index, point3f const *position)
{
	byte *multiplayer_globals = (byte *)g_tag_instances[g_globals_tag->index & 0xffff].data;
	byte *globals_block = *(byte **)(multiplayer_globals + 0xc);
	byte *constants = *(byte **)(globals_block + 0x534);
	render_queue_add_surface(0, *(long *)(constants + 0xc4), NONE, 640.f,
		(t_record_fill)render_queue_fill_surface_record, (dword)assault_draw_site_ring, assault_on_site_ring_draw, (void *)base_index, position);
}

/* Copies the position of a marker, in this order to match the original's code. */
PRIVATE __forceinline void ctf_marker_get_position(s_marker_entry const *entries, long marker_index, point3f *result)
{
    point3f const *marker_point = &entries[marker_index].position;
    long y_bits = ((long const *)marker_point)[1];
    ((long *)result)[0] = ((long const *)marker_point)[0];
    ((long *)result)[1] = y_bits;
    ((long *)result)[2] = ((long const *)marker_point)[2];
}

// Draws the rings around the goals of the other teams in Assault, for a player whose team has a bomb or when
// the bomb is neutral.
// @retail 0x2417a0
void c_game_engine_markers::v35(long player_index)
{
	point3f position;
	if (ctf_options()->engine_type == 9)
	{
		s_player_view *player = ctf_player_get(player_index);
		if (ctf_options()->team_mode != 2)
		{
			if ((byte)player->team == 0xff)
				return;
			s_team_entry *entry = game_engine_find_team_entry(player->team);
			if (!entry || entry->object_index == NONE)
				return;
		}
		for (long base_index = 0; base_index < 9; ++base_index)
		{
			short base_team = ((s_ctf_team_view *)g_multiplayer_match_state)->slot_teams[base_index];
			if (base_team != NONE && base_team != player->team && game_engine_team_has_players(base_team))
			{
				short marker_index = g_ctf_objective_table->b[base_index];
				if (marker_index != NONE)
				{
					ctf_marker_get_position(g_scenario->marker_entries, marker_index, &position);
					assault_queue_site_ring(base_index, &position);
				}
				marker_index = g_ctf_objective_table->c[base_index];
				if (marker_index != NONE)
				{
					ctf_marker_get_position(g_scenario->marker_entries, marker_index, &position);
					assault_queue_site_ring(-1 - base_index, &position);
				}
			}
		}
	}
}

#include "engine_peer.h"

/* asks the engine whether two teams are enemies */
PRIVATE inline bool ctf_team_is_enemy(short team, short other_team)
{
	c_engine_peer *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	return engine && engine->p27(team, other_team);
}

extern color3f *g_color_rgb_gray;
long player_get_index(long local_player_index);

// Draws the HUD markers for a local player. A carrier, and anyone who rides along, sees the goals where the
// item can score. The items have markers unless a teammate carries them. The flags of other teams and the
// bomb of the player's own team always have one; for the others the option at +0x23c decides:
//   own flag: 0 while it lies away from home, 1 always, 2 while it is away, 3 never
//   bomb of another team: 0 always, 1 while it lies away from home, 2 once it is armed
//   neutral item that nobody carries: 0 to 2 always, 3 never
//   neutral item that an enemy carries: 1 and 2 for a flag; 0, or 2 once it is armed, for a bomb
// Last come the markers of the teammates, with the item they carry.
// @retail 0x2419c0
void c_game_engine_markers::v36(long local_player_index)
{
	s_marker_list marker_list;
	s_marker_list item_marker_list;
	long player_index = player_get_index(local_player_index);
	s_player_view *own_player = ctf_player_get(player_index);
	bool carries_flag = false;
	bool shows_enemy_goals = false;
	bool shows_defending_goal = false;
	if (ctf_options()->engine_type == 9)
	{
		if (player_find_unit_item_of_type(player_index, 1) != NONE || ctf_is_riding_with_carrier(player_index))
		{
			if (ctf_options()->team_mode == 1)
				shows_defending_goal = true;
			else
				shows_enemy_goals = true;
		}
	}
	else if (player_find_unit_item_of_type(player_index, 1) != NONE || ctf_is_riding_with_carrier(player_index))
		carries_flag = true;
	if (ctf_options()->team_mode == 2)
	{
		s_team_entry *neutral_entry = game_engine_find_team_entry(8);
		if (neutral_entry)
		{
			bool neutral_is_at_home = !(bool)g_ctf_objective_table->flag_bits[8].is_away_from_home;
			bool neutral_is_carried = neutral_entry->lc != NONE;
			bool neutral_is_dropped = !neutral_is_at_home && !neutral_is_carried;
			bool neutral_carrier_is_friend = false;
			bool neutral_is_armed = false;
			s_color_bits neutral_color = *(s_color_bits *)g_color_rgb_gray;
			if (neutral_is_carried && ctf_player_get(neutral_entry->lc)->team == own_player->team)
				neutral_carrier_is_friend = true;
			if (ctf_options()->engine_type == 9 && g_ctf_objective_table->flag_bits[8].is_fully_charged)
				neutral_is_armed = true;
			bool shows_neutral = false;
			if (!neutral_is_carried || !neutral_carrier_is_friend)
			{
				if (ctf_options()->engine_type == 9)
				{
					if (neutral_is_at_home || neutral_is_dropped)
						shows_neutral = *(long *)((byte *)g_current_game_options + 0x23c) != 3;
					else if (neutral_is_carried && !neutral_carrier_is_friend)
					{
						switch (*(long *)((byte *)g_current_game_options + 0x23c))
						{
						case 0: shows_neutral = true; break;
						case 2: shows_neutral = neutral_is_armed; break;
						}
					}
				}
				else if (neutral_is_at_home || neutral_is_dropped)
					shows_neutral = *(long *)((byte *)g_current_game_options + 0x23c) != 3;
				else if (neutral_is_carried && !neutral_carrier_is_friend)
				{
					switch (*(long *)((byte *)g_current_game_options + 0x23c))
					{
					case 1: shows_neutral = true; break;
					case 2: shows_neutral = true; break;
					}
				}
			}
			if (shows_neutral)
			{
				neutral_entry = game_engine_find_team_entry(8);
				if (neutral_entry && (neutral_entry->lc == NONE || ctf_player_get(neutral_entry->lc)->team != own_player->team))
				{
					if (ctf_build_objective_marker(&marker_list, neutral_entry->object_index, (point3f *)&neutral_color))
						hud_marker_draw_list(&marker_list);
				}
			}
		}
	}
	for (long team_index = 0; team_index < 8; ++team_index)
	{
		if (ctf_team_is_active(team_index))
		{
			s_team_entry *entry = game_engine_find_team_entry((short)team_index);
			if ((team_index == own_player->team && carries_flag) || (team_index != own_player->team && shows_enemy_goals) || (team_index == g_ctf_objective_table->defending_team && shows_defending_goal))
			{
				long base_index = game_engine_find_team_designator(team_index);
				if (base_index != NONE)
				{
					for (long goal_index = 0; goal_index < 2; ++goal_index)
					{
						long marker_index = goal_index == 0 ? g_ctf_objective_table->b[base_index] : g_ctf_objective_table->c[base_index];
						if (marker_index != NONE)
						{
							point3f goal_position;
							ctf_marker_get_position(g_scenario->marker_entries, marker_index, &goal_position);
							if (ctf_build_goal_marker(&marker_list, &goal_position))
								hud_marker_draw_list(&marker_list);
						}
					}
				}
			}
			if (entry)
			{
				bool is_at_home = !(bool)g_ctf_objective_table->flag_bits[team_index].is_away_from_home;
				bool is_carried = entry->lc != NONE;
				bool is_dropped = !is_at_home && !is_carried;
				bool carrier_is_friend = false;
				bool is_armed = false;
				color3f team_color = team_get_color((short)team_index);
				s_color_bits team_color_bits = *(s_color_bits *)&team_color;
				if (is_carried && ctf_player_get(entry->lc)->team == own_player->team)
					carrier_is_friend = true;
				if (ctf_options()->engine_type == 9 && g_ctf_objective_table->flag_bits[team_index].is_fully_charged)
					is_armed = true;
				bool shows_item = false;
				if (!is_carried || !carrier_is_friend)
				{
					if (ctf_options()->engine_type == 9)
					{
						if (team_index == own_player->team)
							shows_item = true;
						else
						{
							switch (*(long *)((byte *)g_current_game_options + 0x23c))
							{
							case 0: shows_item = true; break;
							case 1: shows_item = is_dropped; break;
							case 2: shows_item = is_armed; break;
							}
						}
					}
					else if (team_index != own_player->team)
						shows_item = true;
					else
					{
						switch (*(long *)((byte *)g_current_game_options + 0x23c))
						{
						case 0: if (is_dropped) shows_item = true; break;
						case 1: shows_item = true; break;
						case 2: shows_item = !is_at_home; break;
						}
					}
				}
				if (shows_item)
				{
					if (ctf_build_objective_marker(&item_marker_list, entry->object_index, (point3f *)&team_color_bits))
						hud_marker_draw_list(&item_marker_list);
				}
			}
		}
	}
	if (player_index != NONE)
	{
		s_player_view *player = ctf_player_get(player_index);

		if (player->unit_index != NONE)
		{
			s_player_iterator iterator;
			iterator.data = g_player_records;
			iterator.absolute_index = NONE;
			iterator.index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				if (iterator.index != player_index)
				{
					if (!ctf_team_is_enemy(iterator.player->team, player->team))
					{
						if (player_marker_build(iterator.index, &marker_list))
						{
							long carried_item_index = player_find_unit_item_of_type(iterator.index, 1);
							if (carried_item_index != NONE)
							{
								long item_slot = slot_object_get(carried_item_index)->slot;
								if (item_slot != NONE)
								{
									s_color_bits item_color_bits;
									if (item_slot == 8)
										item_color_bits = *(s_color_bits *)g_color_rgb_gray;
									else
									{
										color3f item_color = team_get_color((short)item_slot);
										item_color_bits = *(s_color_bits *)&item_color;
									}
									ctf_marker_add_item_icon(&marker_list, carried_item_index, (point3f *)&item_color_bits);
								}
							}
							hud_marker_draw_list(&marker_list);
						}
					}
				}
			}
		}
	}
}
