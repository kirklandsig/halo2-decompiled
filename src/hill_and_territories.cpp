#include <string.h>
#include <math.h>
#include <wchar.h>
#include "base_definitions.h"
#include "globals.h"
#include "marker_search.h"
#include "engine_peer.h"
#include "hill_and_territories.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_events.h"
#include "engine_object_definition.h"
#include "map_marker_lists.h"
#include "data_array.h"
#include "player_team_colors.h"

// @flags /O2 /arch:SSE /Gr
#include "view_context_storage.h"

/* ---- local views ---- */

/* a player (g_player_records elements, 0x21c bytes) */
struct s_hill_player_unit_view
{
	byte unknown00[0x2c];
	long object_index;
	byte unknown30[0x1b8 - 0x30];
	short inside_ticks;
	byte unknown1ba[0x21c - 0x1ba];
};

/* the engine state (g_hill_game_state): four points are set to a default */
struct s_hill_state
{
	byte unknown00[0x1a0];
	long hill_index;
	long l1a4;
	short occupant_mask;
	byte unknown1aa[2];
	point3f p1ac;
	point3f p1b8;
	point3f p1c4;
	point3f p1d0;
};

/* the engine state in the multiplayer globals (g_territories_game_state, 0x118 bytes at
   g_multiplayer_match_state + 0xfc) */
struct s_territories_state
{
	real radii[8];
	real depths_below_center[8];
	real heights_above_center[8];
	union
	{
		word marker_indices[8];
		long l60[4];
	};
	long holder_indices[8];
	/* each player's progress taking a territory: the time spent inside it
	   or outside, the territory left and the one inside (a), and the
	   progress shown (b) */
	struct
	{
		short time_inside;
		short time_outside;
		byte previous;
		byte a;
		byte b;
		byte unknown7;
	} player_progress[16];
	word neutralization_ticks;
	word capture_ticks;
	word territory_count;
	byte unknown116[2];
};

struct s_hill_spline
{
	long indices[24];
	long count;
};

/* the settings an engine update copies, as the peer sees them */
struct s_hill_state_update
{
	byte unknown00[0x24];
	short hill_index;
	short occupant_mask;
};

/* the settings an engine update copies, as the territories' peer sees them */
struct s_territories_state_update
{
	byte unknown00[0x24];
	long holders[8];
	byte a[16];
	byte b[16];
};

struct s_stats_a
{
	long l[10];
};

struct s_stats_b
{
	long l[9];
	long b[8];
	long unknown44[8];
};

s_hill_state *g_hill_game_state;
s_territories_state *g_territories_game_state;
/* white's rgb (g_color_rgb_white, to 0x4409e4): the colour constants at g_color_opaque_white are in globals.cpp
   */
point3f *g_color_rgb_white = (point3f *)&g_color_opaque_white.red;

/* callees */

#define MAX(a, b) (((a) > (b)) ? (a) : (b))
#define MIN(a, b) (((a) < (b)) ? (a) : (b))

/* ---- the engine classes at 0x45c8f0 and 0x45c9c0 ---- */

bool game_engine_is_team_game();
void game_results_add_player_counter(long player_index, bool by_team, long counter, long delta);
void localized_text_copy(long tag_index, long string_handle, word *buffer);
int unicode_string_vsnprintf(word *buffer, long maximum_count, const word *format, ...);

class c_territories_game_engine : public c_game_engine
{
public:
	virtual long v22() { return 8; }
	virtual long v9() { return 4; }
	virtual void v2(long, long);
	virtual bool v5(long, long);
	virtual bool v23();
	virtual bool v25();
	virtual void v28(long);
	virtual void v32(long);
	virtual void v34();
	virtual void v36(long);
	virtual bool v38(long, long);
	virtual void v40();
	virtual void v43(long);
	virtual void v14(long, s_stats *);
	virtual void v15(dword *, long, long);
	virtual bool v16(dword, long, long);
	virtual long v20(long, long, long, long, long);
};

// Retail stores this engine object at g_territories_engine.
c_territories_game_engine g_territories_engine;
/* the engine pointer that start-up (0x378500) copies into g_game_engine_table */
c_game_engine *g_territories_mode_engine = &g_territories_engine;

// Sets all four color values in the hill state to white.
// @retail 0x2bd960
void hill_reset_colors()
{
	s_hill_state *state = g_hill_game_state;

	state->p1ac = *g_color_rgb_white;
	state->p1b8 = *g_color_rgb_white;
	state->p1c4 = *g_color_rgb_white;
	state->p1d0 = *g_color_rgb_white;
}

// @retail 0x2bd9d0
bool c_hill_game_engine::v5(long a, long b)
{
	s_hill_player_unit_view *player = (s_hill_player_unit_view *)(g_player_records->data + (a & 0xffff) * 0x21c);
	bool result = false;

	if (player->inside_ticks > 0)
	{
		if (b == 2)
			result = g_current_game_options->flags22c_bits.grants_combat_trait;
		else if (b == 3)
			result = g_current_game_options->flags22c_bits.bit3;
		else if (b == 1)
			result = g_current_game_options->flags22c_bits.bit4;
	}
	else
		result = c_game_engine::v5(a, b);
	return result;
}

// @retail 0x2bda60
void c_hill_game_engine::v0(long player_index, long other_player_index, bool flag, long)
{
	if (((s_hill_player_unit_view *)(g_player_records->data + (other_player_index & 0xffff) * 0x21c))->inside_ticks > 0 &&
		!flag && player_index != NONE && player_index != other_player_index)
	{
		game_results_add_player_counter(player_index, game_engine_is_team_game(), 0x1c, 1);
	}
	if (player_index != NONE && !flag && player_index != other_player_index &&
		((s_hill_player_unit_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c))->inside_ticks > 0)
	{
		game_results_add_player_counter(player_index, game_engine_is_team_game(), 0x1b, 1);
	}
}
// @retail 0x2bdb40
void c_hill_game_engine::v14(long, s_stats *stats_)
{
	s_stats_a *stats = (s_stats_a *)stats_;

	memset(stats, 0, sizeof(s_stats_a));
	((c_engine_peer *)this)->p41((s_stats *)stats);
}

// @retail 0x2bdb80
void c_hill_game_engine::v15(dword *value, long, long settings_)
{
	s_hill_state_update *settings = (s_hill_state_update *)settings_;
	long result = 0;
	dword m = *value & 0x1f;

	if (m)
		((c_engine_peer *)this)->p42(m, &result, (long)settings);
	s_hill_state *state = g_hill_game_state;
	if (*value & 0x20)
	{
		if (settings->hill_index != state->hill_index)
		{
			settings->hill_index = (short)state->hill_index;
			result |= 0x20;
		}
	}
	if (*value & 0x40)
	{
		if (settings->occupant_mask != state->occupant_mask)
		{
			settings->occupant_mask = state->occupant_mask;
			result |= 0x40;
		}
	}
	*value = result;
}


// @retail 0x2bdc00
bool c_hill_game_engine::v16(dword a, long, long settings_)
{
	s_hill_state_update *settings = (s_hill_state_update *)settings_;
	dword m = a & 0x1f;
	bool result = true;

	if (m)
		result = ((c_engine_peer *)this)->p43(m, (long)settings) != 0;
	s_hill_state *state = g_hill_game_state;
	if (a & 0x20)
	{
		long index = settings->hill_index;

		if (state->hill_index != index)
		{
			state->hill_index = index;
			((s_hill_polygon *)state)->hill_set(index);
		}
	}
	if (a & 0x40)
	{
		if (state->occupant_mask != settings->occupant_mask)
		{
			state->occupant_mask = settings->occupant_mask;
		}
	}
	return result;
}

// Copies the scenario marker positions in the order specified by the hill spline.
// @retail 0x2bdd20
void hill_spline_get_positions(s_hill_spline *spline, point3f *points)
{
	for (long i = 0; i < spline->count; i++, points++)
	{
		s_palette_source_globals *globals = g_scenario;
		s_marker_entry *entry = &globals->marker_entries[spline->indices[i]];

		if (points)
			*points = entry->position;
	}
}

// the four control points of segment n of a closed spline: the segment's two
// points and the midpoints with their outer neighbours
// @retail 0x2bdd70
void hill_spline_get_controls(s_hill_spline *spline, point3f *points, long n, point3f *out)
{
	long i = n * 2;
	long previous = i - 1;
	long following = i + 1;
	long next = i + 2;

	if (previous < 0)
		previous += spline->count;
	if (next >= spline->count)
		next -= spline->count;

	point3f &first_output = out[0];
	point3f *a = &points[previous];
	point3f *b = &points[i];
	point3f *c = &points[following];
	point3f *d = &points[next];
	first_output.x = b->x + a->x;
	first_output.y = b->y + a->y;
	first_output.z = b->z + a->z;
	first_output.x *= 0.5f;
	first_output.y *= 0.5f;
	first_output.z *= 0.5f;
	out[1] = *b;
	out[2] = *c;
	point3f &last_output = out[3];
	last_output.x = d->x + c->x;
	last_output.y = d->y + c->y;
	last_output.z = d->z + c->z;
	last_output.x *= 0.5f;
	last_output.y *= 0.5f;
	last_output.z *= 0.5f;
}

/* the point at fraction t on the cubic Bezier segment through four control points */
// The parameters are listed as time, control points and output point so that the caller's
// arguments are written in the order retail evaluates them.
// @retail 0x2bde90
void hill_spline_evaluate_cubic(real t, point3f *points, point3f *out)
{
	real t3 = t * t * t;
	real t2 = t * t;
	real t1 = t;
	real m[4][4] =
	{
		{ -1.0f, 3.0f, -3.0f, 1.0f },
		{ 3.0f, -6.0f, 3.0f, 0.0f },
		{ -3.0f, 3.0f, 0.0f, 0.0f },
		{ 1.0f, 0.0f, 0.0f, 0.0f }
	};
	real r[4];
	long i = 0;

	do
	{
		r[i] = m[i][0] * t3 + m[i][1] * t2 + m[i][2] * t1 + m[i][3];
		i++;
	}
	while (i < 4);

	*out = *g_real_math_origin3d;
	out->x = points[0].x * r[0] + points[1].x * r[1] + points[2].x * r[2] + points[3].x * r[3];
	out->y = points[0].y * r[0] + points[1].y * r[1] + points[2].y * r[2] + points[3].y * r[3];
	out->z = points[0].z * r[0] + points[1].z * r[1] + points[2].z * r[2] + points[3].z * r[3];
}

/* ---- the hill's shape ---- */

/* builds the hill's polygon on the spline through its markers, and its
   center, radius, perimeter and height range (the height range also covers
   the hill's other markers) */

// @retail 0x2be050
void hill_build_polygon(s_hill_polygon *hill, long index)
{
	long half;
	long vertex;
	long marker_ids[8];
	point3f control[4];
	point3f point;
	point3f points[16];
	long i;
	long count;

	half = hill->count / 2;
	vertex = 0;
	hill_spline_get_positions((s_hill_spline *)hill, points);
	for (i = 0; i < half; i++)
	{
		long steps = hill->steps[i];

		hill_spline_get_controls((s_hill_spline *)hill, points, i, control);
		for (long j = 0; j < steps; j++)
		{
			hill_spline_evaluate_cubic((real)j / (real)steps, control, &point);
			hill->vertices[vertex].x = point.x;
			hill->vertices[vertex].y = point.y;
			vertex++;
		}
	}
	hill->perimeter = 0.0f;
	for (i = 0; i < 32; i++)
	{
		long previous = (i != 0) ? i - 1 : 31;
		real dx = hill->vertices[previous].x - hill->vertices[i].x;
		real dy = hill->vertices[previous].y - hill->vertices[i].y;

		hill->perimeter += (real)sqrt(dy * dy + dx * dx);
	}
	count = hill->count;
	*(point3f *)&hill->center_x = *g_real_math_origin3d;
	if (count > 0)
	{
		for (i = 0; i != count; i++)
		{
			hill->center_x = points[i].x + hill->center_x;
			hill->center_y = points[i].y + hill->center_y;
			hill->center_z = points[i].z + hill->center_z;
		}
	}
	real scale = 1.0f / (real)count;
	point3f *center = (point3f *)&hill->center_x;
	center->x = center->x * scale;
	center->y = center->y * scale;
	center->z = center->z * scale;
	hill->radius = 0.0f;
	if (count > 0)
	{
		for (i = 0; i != count; i++)
		{
			point3f const *radius_point = &points[i];
			real dx = radius_point->x - center->x;
			real dy = radius_point->y - center->y;
			real distance_squared = dy * dy + dx * dx;

			hill->radius = hill->radius > distance_squared ? hill->radius : distance_squared;
		}
	}
	hill->radius = (real)sqrt(hill->radius);
	hill->z_min = hill->center_z;
	hill->z_max = hill->center_z;
	count = hill->count;
	if (count > 0)
	{
		for (i = 0; i != count; i++)
		{
			if (hill->z_min > points[i].z)
			{
				hill->z_min = points[i].z;
			}
			if (!(hill->z_max > points[i].z))
			{
				hill->z_max = points[i].z;
			}
		}
	}
	count = marker_find_matching(0, 0.0f, (short)(index + 11), NONE, 1, 8, marker_ids, 0.0f);
	i = 0;
	if (count > 0)
	{
		do
		{
			long marker_id = marker_ids[i];
			point3f position = g_scenario->marker_entries[marker_id].position;

			hill->z_min = hill->z_min > position.z ? position.z : hill->z_min;
			hill->z_max = hill->z_max > position.z ? hill->z_max : position.z;
			i++;
		}
		while (i < count);
	}
	hill->z_min -= 0.1f;
	hill->z_max += 0.8f;
}

/* sets up the hill of the index: its markers, the vertices each spline
   segment gets (32 in all), and its polygon */
// The hill is the function's own object: as the object pointer it is the first value the compiler tracks, so after
// the step loop retail reloads it ahead of the index (as a plain first parameter the index was reloaded first).
// @retail 0x2bdc70
void s_hill_polygon::hill_set(long index)
{
	if (index != NONE)
	{
		long count = marker_find_matching(0, 0.0f, (short)(index + 11), NONE, 0, 16, ids, 0.0f);

		if (count >= 4)
		{
			long half;

			count -= count & 1;
			this->count = count;
			half = count / 2;
			for (long i = 0; i < half; i++)
			{
				steps[i] = (i + 1) * 32 / half - i * 32 / half;
			}
		}
		if (this->count >= 4 && !(this->count & 1))
		{
			hill_build_polygon(this, index);
		}
	}
	else
	{
		this->count = 0;
	}
}

/* ---- the hill's color ---- */

/* a player, as the hill's color reads it */
struct s_hill_scoring_player
{
	byte unknown00[0x88];
	byte type;
	byte unknown89[0xc0 - 0x89];
	char team;
	byte unknownc1[0x1b8 - 0xc1];
	short time_inside;
	byte unknown1ba[0x21c - 0x1ba];
};

struct s_hill_scoring_iterator
{
	s_hill_scoring_player *player;
	s_record_pool *data;
	long index;
	long absolute_index;
};

bool player_iterator_next_with_unit(long *iterator);
extern color3f *g_color_rgb_gray;
color3f team_get_color(short team_index);

static inline s_hill_scoring_player *player_get_2be(long index)
{
	return (s_hill_scoring_player *)(g_player_records->data + (index & 0xffff) * 0x21c);
}

/* whether the game is played in teams */
static inline bool game_is_team_game_2be()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		result = TEST_FIELD_BIT(g_current_game_options->variant_flags.bit0);
	}
	return result;
}

/* the local player's marker color */
static __forceinline void local_marker_color_2be(s_color_bits *color)
{
	s_color_bits *marker = (s_color_bits *)&g_hud_marker_style_colors[0].red;

	if (g_render_view_storage.view_context.local_user != NONE)
	{
		long local_player_index = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];

		if (local_player_index != NONE)
		{
			s_hill_scoring_player *player = (s_hill_scoring_player *)(g_player_records->data + (local_player_index & 0xffff) * 0x21c);

			if (player->type == 1 || player->type == 3)
			{
				marker = (s_color_bits *)&g_hud_marker_style_colors[1].red;
			}
		}
	}
	*color = *marker;
}

/* the hill's color as the player sees it: neutral when nobody, or both the
   player's team and another, stand on it; else the color of the team on it */
// @retail 0x2be3b0
void hill_color(long player_index, s_color_bits *color)
{
	if (player_index != NONE)
	{
		s_hill_scoring_player *player = player_get_2be(player_index);
		bool friendly = false;
		bool enemy = false;
		long occupant = NONE;
		s_hill_scoring_iterator iterator;

		iterator.data = g_player_records;
		iterator.absolute_index = NONE;
		iterator.index = NONE;
		while (player_iterator_next_with_unit((long *)&iterator))
		{
			if ((1 << (byte)iterator.index) & (word)g_hill_game_state->occupant_mask)
			{
				if (iterator.player->team == player->team)
				{
					occupant = iterator.index;
					friendly = true;
				}
				else
				{
					occupant = iterator.index;
					enemy = true;
				}
			}
		}
		if (friendly)
		{
			if (enemy)
			{
				*color = *(s_color_bits *)g_color_rgb_gray;
				return;
			}
		}
		else if (!enemy)
		{
			*color = *(s_color_bits *)g_color_rgb_gray;
			return;
		}
		if (game_is_team_game_2be())
		{
			color3f team_color;
			long team = player_get_2be(occupant)->team;

			team_color = team_get_color(team);
			*color = *(s_color_bits *)&team_color;
		}
		else
		{
			local_marker_color_2be(color);
		}
	}
	else
	{
		local_marker_color_2be(color);
	}
}

/* a player's unit, as the hill's marker reads it */
struct s_hill_marker_player
{
	byte unknown00[0x2c];
	long unit_index;
	byte unknown30[0x21c - 0x30];
};

/* the hill's marker for the local player: in the hill's color, faded by how
   far the player stands outside it */
// @retail 0x2be6d0
void hill_marker(long local_player, s_hill_polygon *hill)
{
	if (hill->count >= 4 && !(hill->count & 1))
	{
		real fade = 1.0f;
		long player_index;
		s_color_bits color;
		s_marker_list list;

		if (local_player != NONE)
		{
			player_index = g_local_player_assignments->entries[local_player];
			if (player_index != NONE)
			{
				s_hill_marker_player *player = (s_hill_marker_player *)(g_player_records->data + (player_index & 0xffff) * 0x21c);

				if (player->unit_index != NONE)
				{
					point3f position;
					real dx;
					real dy;
					real distance;

					object_get_world_position(player->unit_index, &position);
					dx = hill->center_x - position.x;
					dy = hill->center_y - position.y;
					distance = dx * dx;
					distance += dy * dy;
					distance = (real)sqrt(distance) / hill->radius - 1.0f;
					if (0.0f > distance)
					{
						fade = 0.0f;
					}
					else if (distance > 1.0f)
					{
						fade = 1.0f;
					}
					else
					{
						fade = distance;
					}
				}
			}
		}
		player_index = NONE;
		if (local_player != NONE)
		{
			player_index = g_local_player_assignments->entries[local_player];
		}
		hill_color(player_index, &color);
		list.b0 = 1;
		list.b1 = 0;
		list.label_index = 1;
		list.position = *(point3f *)&hill->center_x;
		list.base_height = 0.0f;
		list.maximum_lift = 0.1f;
		list.screen_height_offset = 0.0f;
		list.ignored_object_index = NONE;
		list.primary_color = color;
		list.secondary_color = color;
		list.alpha = fade;
		list.fill_fraction = 1.0f;
		list.count = 1;
		list.items[0].kind = 6;
		list.items[0].a = color;
		list.items[0].b = color;
		list.items[0].r = 1.0f;
		list.items[0].index = NONE;
		hud_marker_draw_list(&list);
	}
}

// Checks the height, radius and polygon boundary to determine whether the player is inside the hill.
// @retail 0x2be880
bool hill_has_player_in_bounds(long player_index, s_hill_polygon *polygon)
{
	bool result = false;

	if (player_index != NONE && polygon->count >= 4 && !(polygon->count & 1))
	{
		s_hill_player_unit_view *player = (s_hill_player_unit_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);

		if (player->object_index != NONE)
		{
			point3f position;

			object_get_world_position(player->object_index, &position);
			if (position.z >= polygon->z_min && polygon->z_max >= position.z)
			{
				real dx = polygon->center_x - position.x;
				real dy = polygon->center_y - position.y;

				real radius_squared = polygon->radius * polygon->radius;
				real center_distance_squared = dx * dx;
				center_distance_squared += dy * dy;
				if (center_distance_squared < radius_squared)
				{
					long crossings = 0;

					for (long i = 0; i < 32; i++)
					{
						long j = (i != 0) ? i - 1 : 31;
						real d = (polygon->vertices[i].y - polygon->vertices[j].y) * -100.0f;

						if (fabs(d) > 1e-4f)
						{
							real a = polygon->vertices[j].y - position.y;
							real t = a * 100.0f;
							real inv = 1.0f / d;
							t *= inv;
							real s =((polygon->vertices[i].x - polygon->vertices[j].x) * a - (polygon->vertices[i].y - polygon->vertices[j].y) * (polygon->vertices[j].x - position.x)) * inv;

							if (t >= 0.0f && t < 1.0f && s >= 0.0f && s < 1.0f)
								crossings++;
						}
					}
					result = crossings & 1;
				}
			}
		}
	}
	return result;
}

// @retail 0x2bf310
bool c_territories_game_engine::v23()
{
	s_territories_state *state = (s_territories_state *)((byte *)g_multiplayer_match_state + 0xfc);

	memset(state, 0, 0x118);
	for (long i = 0; i < 8; ++i)
		state->marker_indices[i] = (word)NONE;
	for (long j = 0; j < 8; j++)
		state->holder_indices[j] = NONE;
	g_territories_game_state = state;

	short raw_n = g_current_game_options->territory_neutralization_time;
    long n = raw_n < 1 ? 1 : raw_n;
	state->neutralization_ticks = g_game_time_globals->ticks_per_second * n;

	short raw_m = g_current_game_options->mode_setting;
    long m = raw_m < 1 ? 1 : raw_m;
	state->capture_ticks = m * g_game_time_globals->ticks_per_second;
	state->territory_count = g_current_game_options->territory_count;
	return true;
}

struct s_team_entry;
s_team_entry *game_engine_find_team_entry(short team);
void game_engine_unregister_objective(long object_index);
void __stdcall object_request_deletion(long a);
void simulation_entity_mark_changed(long index, dword mask);

/* a team's entry, as the territories read it */
struct s_territory_objective_entry
{
	long item_index;
};

/* the players' unit, as the territories read it */
struct s_territory_player_view
{
	byte unknown00[0x2c];
	long unit_index;
};

/* a player iterator: the current player before the iterator (0x19f240) */
struct s_territory_player_iterator
{
	s_territory_player_view *player;
	s_record_pool *data;
	long index;
	long absolute_index;
};

bool player_iterator_next(long *iterator);

/* marks the parts of the engine's globals in the mask changed */
static inline void game_engine_globals_changed_mask_2bf(dword mask)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->globals_entity_index != NONE)
	{
		simulation_entity_mark_changed(g_multiplayer_match_state->globals_entity_index, mask);
	}
}

/* marks the engine's globals changed */
static inline void game_engine_globals_changed_2bf()
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->globals_entity_index != NONE)
	{
		simulation_entity_mark_changed(g_multiplayer_match_state->globals_entity_index, 0x20);
	}
}

/* drops the team's item at the territory */
static inline void territory_drop_team_item_2bf(long team)
{
	s_territory_objective_entry *entry = (s_territory_objective_entry *)game_engine_find_team_entry((short)team);

	if (entry)
	{
		long item_index = entry->item_index;

		if (item_index != NONE)
		{
			game_engine_unregister_objective(item_index);
			object_request_deletion(item_index);
		}
	}
}

/* releases every territory that is held */
// @retail 0x2bf3d0
bool c_territories_game_engine::v25()
{
	for (long i = 0; i < (short)g_territories_game_state->territory_count; i++)
	{
		s_territories_state *state = g_territories_game_state;

		if ((short)state->marker_indices[i] != NONE && state->holder_indices[i] != NONE)
		{
			state->holder_indices[i] = NONE;
			game_engine_globals_changed_2bf();
			territory_drop_team_item_2bf(i);
		}
	}
	return true;
}

/* releases the territories the team holds */
// @retail 0x2bf4e0
void c_territories_game_engine::v32(long team)
{
	if (g_current_game_options->mode != 4)
	{
		for (long i = 0; i < (short)g_territories_game_state->territory_count; i++)
		{
			s_territories_state *state = g_territories_game_state;

			if ((short)state->marker_indices[i] != NONE && state->holder_indices[i] == team && state->holder_indices[i] != NONE)
			{
				state->holder_indices[i] = NONE;
				game_engine_globals_changed_2bf();
				territory_drop_team_item_2bf(i);
			}
		}
	}
}

/* a point in the list below, with the values it is shown with */
struct s_territory_spawn_influence
{
	point3f position;
	real values[5];
};

/* a list of points to show (0x1004 bytes) */
struct s_territory_spawn_influence_list
{
	long count;
	s_territory_spawn_influence items[0x80];
};

/* the values the points get (game_engine_shared_rules.cpp) */
extern dword g_spawn_influence_definitions[0x29];

/* adds a point to the list, unless it is full */
static __forceinline void point_list_add_2bf(s_territory_spawn_influence_list *list, point3f position, real a, real b, real c, real d, real e)
{
	if (list->count < 0x80)
	{
		s_territory_spawn_influence *item = &list->items[list->count++];

		item->position = position;
		item->values[0] = a;
		item->values[1] = b;
		item->values[2] = c;
		item->values[3] = d;
		item->values[4] = e;
	}
}

/* adds the markers of the territories that the player or the player's team
   holds to the list */
// @retail 0x2bf740
void c_territories_game_engine::v2(long player_index, long list_pointer)
{
	s_territory_spawn_influence_list *list = (s_territory_spawn_influence_list *)list_pointer;
	s_territories_state *state = g_territories_game_state;

	for (long i = 0; i < (short)g_territories_game_state->territory_count; i++)
	{
		if ((short)state->marker_indices[i] != NONE)
		{
			if (state->holder_indices[i] == player_index ||
				(state->holder_indices[i] != NONE && datum_get_inlined(g_player_records, state->holder_indices[i]) &&
				 player_get_2be(state->holder_indices[i])->team == player_get_2be(player_index)->team))
			{
				point3f const *source = &g_scenario->marker_entries[(short)state->marker_indices[i]].position;
				point_list_add_2bf(list, *source,
					*(real *)&g_spawn_influence_definitions[37], *(real *)&g_spawn_influence_definitions[38], *(real *)&g_spawn_influence_definitions[2], *(real *)&g_spawn_influence_definitions[3], *(real *)&g_spawn_influence_definitions[39]);
			}
		}
	}
}

PRIVATE __forceinline void territory_marker_extents_include(s_territories_state *state, long index, point3f const *origin, point3f const *point)
{
    vector3f delta;
    vector3d_from_points3d(origin, point, &delta);
    real square = delta.j * delta.j + delta.i * delta.i;
    real distance = (real)sqrt(square);
    real below = origin->z - point->z;
    real above = point->z - origin->z + 0.8f;
    state->radii[index] = MAX(state->radii[index], distance);
    state->depths_below_center[index] = MAX(state->depths_below_center[index], below);
    state->heights_above_center[index] = MAX(state->heights_above_center[index], above);
}

PRIVATE __forceinline void territory_marker_position_copy(point3f *destination, point3f const *source)
{
    *destination = *source;
}

// @retail 0x2bf5b0
void c_territories_game_engine::v34()
{
	s_territories_state *state = g_territories_game_state;
	s_palette_source_globals *globals = g_scenario;

	for (long i = 0; i < 8; i++)
	{
		short n = g_current_game_options->territory_count;

		if (n == 0 || n > i)
		{
			long ids[8];
			long count = marker_find_matching(0, 0.0f, 10, NONE, i, 8, ids, 0.0f);

			if (count >= 1)
			{
				state->marker_indices[i] = (word)ids[0];
				point3f p0;
				territory_marker_position_copy(&p0, &globals->marker_entries[ids[0]].position);
				state->radii[i] = 1.0f;
				state->depths_below_center[i] = 0.1f;
				state->heights_above_center[i] = 0.9f;
				for (long j = 1; j < count; j++)
				{
					point3f p;
					territory_marker_position_copy(&p, &globals->marker_entries[ids[j]].position);
					territory_marker_extents_include(state, i, &p0, &p);
				}
			}
		}
	}
}

/* retail fills this event field by field, as the other engines' event
   senders do, not through the shared initializer */
// @retail 0x2bf480
void c_territories_game_engine::v28(long a)
{
	s_event event;

	event.type = 9;
	event.subtype = 0;
	event.cause_player_index = NONE;
	event.cause_team = NONE;
	event.effect_player_index = NONE;
	event.effect_team = NONE;
	event.f = 0;
	event.a = a;
	event.g = NONE;
	game_engine_event_send_inline(&event);
}

/* an object's header (12 bytes) and the object's definition, as v38 reads
   them */
struct s_territory_object_header
{
	byte unknown00[3];
	byte type;
	byte unknown04[4];
	long *object;
};

struct s_territory_weapon_definition
{
	byte unknown000[0x290];
	short objective_type;
};

/* whether the object can be picked up: not a weapon whose definition says
   value290 is 1 */
/* each player's progress taking the territory they stand in, or leaving
   the one they stood in */
// @retail 0x2bfc40
void territories_update_players()
{
	s_territory_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		s_territories_state *state = g_territories_game_state;
		long player = iterator.index & 0xffff;

		if (iterator.player->unit_index != NONE)
		{
			point3f position;
			bool inside = false;

			object_get_world_position(iterator.player->unit_index, &position);
			for (long i = 0; i < (short)state->territory_count; i++)
			{
				short marker = (short)state->marker_indices[i];

				if (marker != NONE)
				{
					point3f center;
					territory_marker_position_copy(&center, &g_scenario->marker_entries[marker].position);
					real dx = position.x - center.x;
					real dy = position.y - center.y;
					real distance_squared = dy * dy + dx * dx;

					if (distance_squared < state->radii[i] * state->radii[i] &&
						state->heights_above_center[i] > position.z - center.z &&
						state->depths_below_center[i] > center.z - position.z)
					{
						inside = true;
						if ((char)state->player_progress[player].a != i)
						{
							state->player_progress[player].a = (byte)i;
							if ((char)state->player_progress[player].previous != i)
							{
								state->player_progress[player].time_inside = 0;
								state->player_progress[player].time_outside = 0;
								state->player_progress[player].b = 0;
							}
							state->player_progress[player].previous = 0xff;
							game_engine_globals_changed_mask_2bf(1 << (player + 6));
						}
					}
				}
			}
			if (!inside)
			{
				long time;

				if (state->player_progress[player].a != 0xff)
				{
					state->player_progress[player].previous = state->player_progress[player].a;
					state->player_progress[player].a = 0xff;
					game_engine_globals_changed_mask_2bf(1 << (player + 6));
				}
				if (state->player_progress[player].time_inside > 0)
				{
					time = MAX(state->player_progress[player].time_inside - 3, 0);
					state->player_progress[player].time_outside = 0;
					state->player_progress[player].time_inside = (short)time;
					state->player_progress[player].b = (byte)((short)time * 63 / (short)state->neutralization_ticks);
					game_engine_globals_changed_mask_2bf(1 << (player + 6));
				}
				else if (state->player_progress[player].time_outside > 0)
				{
					time = MAX(state->player_progress[player].time_outside - 3, 0);
					state->player_progress[player].time_inside = 0;
					state->player_progress[player].time_outside = (short)time;
					state->player_progress[player].b = (byte)((short)time * 63 / (short)state->capture_ticks);
					game_engine_globals_changed_mask_2bf(1 << (player + 6));
				}
			}
		}
		else
		{
			state->player_progress[player].previous = 0xff;
			if (state->player_progress[player].a != 0xff)
			{
				state->player_progress[player].a = 0xff;
				state->player_progress[player].time_inside = 0;
				state->player_progress[player].time_outside = 0;
				state->player_progress[player].b = 0;
				game_engine_globals_changed_mask_2bf(1 << (player + 6));
			}
		}
	}
}
// @retail 0x2bfbe0
bool c_territories_game_engine::v38(long player_index, long object_index)
{
	bool result = true;
	s_territory_object_header *header = &((s_territory_object_header *)g_object_headers->data)[object_index & 0xffff];

	if ((1 << header->type) & 4)
	{
		if (((s_territory_weapon_definition *)g_tag_instances[*header->object & 0xffff].bytes)->objective_type == 1)
		{
			result = false;
		}
	}
	return result;
}
// @retail 0x2c02e0
bool c_territories_game_engine::v5(long a, long b)
{
	return c_game_engine::v5(a, b);
}

/* the scenario's string list, as v20 reads it */
struct s_territory_scenario_view
{
	byte unknown000[0x3a4];
	long string_list_tag_index;
};

/* a string of the scenario's string list */
inline void scenario_get_string(long string_handle, word *buffer)
{
	long tag_index = ((s_territory_scenario_view *)g_scenario)->string_list_tag_index;

	buffer[0] = 0;
	if (tag_index != NONE)
	{
		localized_text_copy(tag_index, string_handle, buffer);
	}
}

/* writes the name of the event's territory for the #territory_name token */
// @retail 0x2c02f0
long c_territories_game_engine::v20(long token, long token_length, long event_pointer, long destination_pointer, long remaining)
{
	s_event *event = (s_event *)event_pointer;
	word *destination = (word *)destination_pointer;
	long result = 0;
	word text[0x100];

	if (!wcsncmp(L"#territory_name", (const wchar_t *)token, token_length) && event && event->g != NONE)
	{
		long string_handle;

		switch (event->g)
		{
		case 0:
			string_handle = 0x1a0006c5;
			break;
		case 1:
			string_handle = 0x1a0006c6;
			break;
		case 2:
			string_handle = 0x1a0006c7;
			break;
		case 3:
			string_handle = 0x1a0006c8;
			break;
		case 4:
			string_handle = 0x1a0006c9;
			break;
		case 5:
			string_handle = 0x1a0006ca;
			break;
		case 6:
			string_handle = 0x1a0006cb;
			break;
		case 7:
			string_handle = 0x1a0006cc;
			break;
		}
		scenario_get_string(string_handle, text);
		result = unicode_string_vsnprintf(destination, remaining, L"%s", text);
		if (result < 0)
		{
			result = remaining;
		}
	}
	return result;
}
// @retail 0x2c0410
void c_territories_game_engine::v14(long, s_stats *stats_)
{
	s_stats_b *stats = (s_stats_b *)stats_;

	memset(stats, 0, sizeof(s_stats_b));
	memset(stats->b, 0xff, sizeof(stats->b));
	((c_engine_peer *)this)->p41(stats_);
}

/* copies the territories' holders and the entries the mask selects into
   the settings, and returns the mask of what changed */
// @retail 0x2c0450
void c_territories_game_engine::v15(dword *value, long unused, long settings_)
{
	s_territories_state_update *settings = (s_territories_state_update *)settings_;
	long result = 0;
	dword m = *value & 0x1f;

	if (m)
		((c_engine_peer *)this)->p42(m, &result, settings_);
	s_territories_state *state = g_territories_game_state;
	if (*value & 0x20)
	{
		bool changed = false;

		for (long i = 0; i < (short)state->territory_count; i++)
		{
			if ((short)state->marker_indices[i] != NONE)
			{
				long holder = state->holder_indices[i] == NONE ? NONE : state->holder_indices[i] & 0xffff;

				if (settings->holders[i] != holder)
				{
					settings->holders[i] = holder;
					changed = true;
				}
			}
		}
		if (changed)
			result |= 0x20;
		else
			result &= ~0x20;
	}
	for (long j = 0; j < 16; j++)
	{
		dword bit = 1 << (j + 6);

		if (*value & bit)
		{
			if (settings->a[j] != state->player_progress[j].a || settings->b[j] != state->player_progress[j].b)
			{
				settings->a[j] = state->player_progress[j].a;
				settings->b[j] = state->player_progress[j].b;
				result |= bit;
			}
		}
	}
	*value = result;
}

struct s_effect_owner;
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
long __stdcall object_new_from_placement(void *creation);
void __stdcall simulation_object_create_entities(long object_index);
void __stdcall game_engine_globals_mark_changed(dword mask);
void __stdcall object_choose_tint_colors(long object_index, dword color_mask, color3f const *colors);
void game_engine_register_objective(long object_index, short value);
bool game_engine_get_player_colors(s_player_appearance const *appearance, short team_index, color3f *colors);
bool game_engine_add_player_score(long delta, long player_index);
long game_engine_get_player_score(dword player_index);
void player_announce_points_to_win(long player_index, long score);

/* The territory item uses its holder's four appearance colors. */
struct s_territory_placement
{
	byte unknown00[0x1c];
	point3f position;
	byte unknown28[0x74 - 0x28];
	dword color_mask;
	color3f colors[4];
	long emblem;
	byte unknownac[0xc4 - 0xac];
};

struct s_territory_item
{
	byte unknown00[0x17e];
	short territory;
};

// @retail 0x2c0980
long territory_create_item(long player_index, long territory)
{
	long result = NONE;

	if ((short)g_territories_game_state->marker_indices[territory] != NONE)
	{
		s_territory_placement placement;

		object_placement_set_defaults(&placement, engine_object_definition(_engine_object_flag), NONE, 0);
		territory_marker_position_copy(&placement.position, &g_scenario->marker_entries[(short)g_territories_game_state->marker_indices[territory]].position);
		s_hill_scoring_player *player = player_get_2be(player_index);
		placement.color_mask |= 15;
		game_engine_get_player_colors((s_player_appearance const *)((byte *)player + 0x84), player->team, placement.colors);
		placement.emblem = *(long *)((byte *)player + 0x89);
		result = object_new_from_placement(&placement);
		if (result != NONE)
		{
			simulation_object_create_entities(result);
			game_engine_register_objective(result, (short)territory);
		}
	}
	return result;
}

// @retail 0x2c0b70
void territory_update_item_colors(long object_index)
{
	s_territory_item *item = (s_territory_item *)((s_territory_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	long territory = item->territory;
	color3f colors[4];

	if (territory >= 0 && territory < (short)g_territories_game_state->territory_count)
	{
		long holder = g_territories_game_state->holder_indices[territory];

		if (holder != NONE)
		{
			s_hill_scoring_player *player = (s_hill_scoring_player *)record_pool_lookup(g_player_records, holder);

			if (player)
			{
				game_engine_get_player_colors((s_player_appearance const *)((byte *)player + 0x84), player->team, colors);
				object_choose_tint_colors(object_index, 15, colors);
			}
		}
	}
}

// @retail 0x2c0740
void territory_set_holder(long holder, long territory, bool silent)
{
	long previous = g_territories_game_state->holder_indices[territory];

	if (previous != holder)
	{
		g_territories_game_state->holder_indices[territory] = holder;
		game_engine_globals_changed_2bf();
		territory_drop_team_item_2bf(territory);
		if (!silent)
		{
			if (previous != NONE && record_pool_lookup(g_player_records, previous))
			{
				game_results_add_player_counter(previous, game_engine_is_team_game(), 0x2c, 1);
			}
			if (holder != NONE && record_pool_lookup(g_player_records, holder))
			{
				game_results_add_player_counter(holder, game_engine_is_team_game(), 0x2b, 1);
			}
		}
		if (holder != NONE)
		{
			territory_create_item(holder, territory);
		}
		if (!silent)
		{
			s_event event;

			if (previous != NONE && record_pool_lookup(g_player_records, previous))
			{
				game_engine_event_initialize_inline(&event, 9, game_engine_is_team_game() ? 5 : 2);
				event.cause_player_index = holder;
				event.effect_player_index = previous;
				if (game_engine_is_team_game())
				{
					if (holder != NONE)
					{
						event.cause_team = player_get_2be(holder)->team;
					}
					event.effect_team = player_get_2be(previous)->team;
				}
				event.g = (short)territory;
				game_engine_event_send(&event);
			}
			if (holder != NONE)
			{
				game_engine_event_initialize_inline(&event, 9, game_engine_is_team_game() ? 4 : 1);
				event.cause_player_index = holder;
				if (game_engine_is_team_game())
				{
					event.cause_team = player_get_2be(holder)->team;
				}
				event.g = (short)territory;
				game_engine_event_send_inline(&event);
			}
		}
	}
}

// @retail 0x2c0a90
void territories_update_scores()
{
	bool tick = g_game_time_globals->game_time % g_game_time_globals->ticks_per_second == 0;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->round_state == 1 &&
		(g_current_game_options->mode == 4 || g_multiplayer_match_state->requested_round_state == 1) && tick)
	{
		for (long i = 0; i < (short)g_territories_game_state->territory_count; i++)
		{
			s_territories_state *state = g_territories_game_state;

			if ((short)state->marker_indices[i] != NONE && state->holder_indices[i] != NONE)
			{
				long holder = state->holder_indices[i];
				long old_score = game_engine_get_player_score(holder);

				game_engine_add_player_score(1, holder);
				long score = game_engine_get_player_score(holder);
				if (score != old_score)
				{
					player_announce_points_to_win(holder, score);
				}
			}
		}
	}
}

PRIVATE inline void advance_territory_counter(short *reset, short *counter)
{
	*reset = 0;
	++*counter;
}

// @retail 0x2bff80
void territories_update_holders()
{
	dword changed = 0;
	s_territory_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	bool active = player_iterator_next((long *)&iterator);
	while (active)
	{
		long player = iterator.index & 0xffff;
		long territory = (char)g_territories_game_state->player_progress[player].a;

		if (territory != NONE && iterator.player->unit_index != NONE)
		{
			long holder = g_territories_game_state->holder_indices[territory];

			if (holder != NONE)
			{
				holder &= 0xffff;
				if (holder != player)
				{
					short team = ((s_hill_scoring_player *)iterator.player)->team;
					short holder_team = ((s_hill_scoring_player *)g_player_records->data)[holder].team;
					c_engine_peer *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
					if (engine)
					{
						bool opposing = engine->p27(holder_team, team);
						if (opposing)
						{
							if ((char)g_territories_game_state->player_progress[holder].a == territory)
							{
								g_territories_game_state->player_progress[player].time_inside = 0;
								g_territories_game_state->player_progress[player].time_outside = 0;
								g_territories_game_state->player_progress[player].b = 0;
								game_engine_globals_mark_changed(1 << (player + 6));
							}
							else
							{
								advance_territory_counter(&g_territories_game_state->player_progress[player].time_outside, &g_territories_game_state->player_progress[player].time_inside);
								if (g_territories_game_state->player_progress[player].time_inside < (short)g_territories_game_state->neutralization_ticks)
								{
									g_territories_game_state->player_progress[player].b = (byte)(g_territories_game_state->player_progress[player].time_inside * 63 / (short)g_territories_game_state->neutralization_ticks);
									game_engine_globals_mark_changed(1 << (player + 6));
								}
								else
								{
									territory_set_holder(NONE, territory, false);
									changed |= 1 << territory;
								}
							}
						}
					}
				}
			}
			else
			{
				advance_territory_counter(&g_territories_game_state->player_progress[player].time_inside, &g_territories_game_state->player_progress[player].time_outside);
				if (g_territories_game_state->player_progress[player].time_outside < (short)g_territories_game_state->capture_ticks)
				{
					g_territories_game_state->player_progress[player].b = (byte)(g_territories_game_state->player_progress[player].time_outside * 63 / (short)g_territories_game_state->capture_ticks);
					game_engine_globals_changed_mask_2bf(1 << (player + 6));
				}
				else
				{
					territory_set_holder(iterator.index, territory, false);
					changed |= 1 << territory;
				}
			}
		}
		active = player_iterator_next((long *)&iterator);
	}
	iterator.data = g_player_records;
	iterator.absolute_index = NONE;
	iterator.index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		long player = iterator.index & 0xffff;
		long territory = (char)g_territories_game_state->player_progress[player].a;

		if (territory != NONE && iterator.player->unit_index != NONE && (changed & (1 << territory)))
		{
			g_territories_game_state->player_progress[player].time_outside = 0;
			g_territories_game_state->player_progress[player].time_inside = 0;
			g_territories_game_state->player_progress[player].b = 0;
			game_engine_globals_changed_mask_2bf(1 << (player + 6));
		}
	}
}

// @retail 0x2c0230
void c_territories_game_engine::v40()
{
	if (g_current_game_options->mode != 4 && !g_current_game_options->finish_countdown_started)
	{
		territories_update_players();
		for (long i = 0; i < (short)g_territories_game_state->territory_count; i++)
		{
			s_territories_state *state = g_territories_game_state;

			if ((short)state->marker_indices[i] != NONE && state->holder_indices[i] != NONE)
			{
				byte *player = record_pool_lookup(g_player_records, state->holder_indices[i]);

				if (!player)
				{
					territory_set_holder(NONE, i, false);
				}
				else if (player[2] & 2)
				{
					territory_set_holder(NONE, i, false);
				}
			}
		}
		territories_update_holders();
		territories_update_scores();
	}
}

struct s_spawn_influence_list;
void spawn_influence_add_by_type(long type, point3f const *point, s_spawn_influence_list *list);

// @retail 0x2bdb00
void c_hill_game_engine::v2(long unused, long list_pointer)
{
	long count = ((s_hill_polygon *)g_hill_game_state)->count;

	if (count >= 4 && !(count & 1))
	{
		point3f const *point = (point3f const *)&((s_hill_polygon *)g_hill_game_state)->center_x;

		spawn_influence_add_by_type(8, point, (s_spawn_influence_list *)list_pointer);
		spawn_influence_add_by_type(7, point, (s_spawn_influence_list *)list_pointer);
	}
}

// @retail 0x2c0400
void c_territories_game_engine::v43(long object_index)
{
	territory_update_item_colors(object_index);
}

void game_engine_get_team_color(long team_index, color3f *color);

// @retail 0x2bf8d0
void territory_marker_color(long player_index, long territory, s_color_bits *color)
{
	if (player_index != NONE && g_territories_game_state->holder_indices[territory] != NONE &&
		record_pool_lookup(g_player_records, g_territories_game_state->holder_indices[territory]))
	{
		long holder = g_territories_game_state->holder_indices[territory];

		if (game_engine_is_team_game())
		{
			game_engine_get_team_color(player_get_2be(holder)->team, (color3f *)color);
		}
		else
		{
			*color = *player_get_marker_color(g_render_view_storage.view_context.local_user);
		}
	}
	else
	{
		*color = *(s_color_bits *)g_color_rgb_gray;
	}
}

// @retail 0x2bf960
void c_territories_game_engine::v36(long local_player)
{
	long player_index = NONE;
	if (local_player != NONE)
		player_index = g_local_player_assignments->entries[local_player];
	s_territories_state *state = g_territories_game_state;
	for (long i = 0; i < (short)state->territory_count; ++i)
	{
		if ((short)state->marker_indices[i] != NONE)
		{
			s_color_bits color;
			territory_marker_color(player_index, i, &color);
			s_marker_list list;
			s_marker_entry const &marker = g_scenario->marker_entries[(short)state->marker_indices[i]];
			list.b0 = 0;
			list.b1 = 0;
			list.label_index = 1;
			list.position = marker.position;
			long holder = state->holder_indices[i];
			list.base_height = 0.4f;
			list.maximum_lift = 0.1f;
			list.screen_height_offset = 0.0f;
			list.ignored_object_index = NONE;
			if (!datum_get_inlined(g_player_records, holder))
				list.base_height = 0.0f;
			list.alpha = 1.0f;
			list.fill_fraction = 1.0f;
			list.count = 1;
			list.items[0].kind = 7;
			list.items[0].a = color;
			list.items[0].b = color;
			list.items[0].r = 1.0f;
			list.items[0].index = NONE;
			list.primary_color = color;
			list.secondary_color = color;
			hud_marker_draw_list(&list);
			state = g_territories_game_state;
		}
	}
	if (player_index != NONE)
	{
		s_hill_scoring_player *player = player_get_2be(player_index);
		if (*(long *)((byte *)player + 0x2c) != NONE)
		{
			s_territory_player_iterator iterator;
			iterator.data = g_player_records;
			iterator.absolute_index = NONE;
			iterator.index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				long other = iterator.index;
				if (other != player_index)
				{
					short own_team = player->team;
					short other_team = ((s_hill_scoring_player *)iterator.player)->team;
					c_engine_peer *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
					bool friendly = false;
					if (engine)
						friendly = engine->p27(other_team, own_team);
					if (!friendly)
					{
						s_marker_list list;
						if (player_marker_build(other, &list))
							hud_marker_draw_list(&list);
					}
				}
			}
		}
	}
}

static inline byte *territory_player_from_slot(s_record_pool *data, long index)
{
	byte *result = 0;

	if (index != NONE && index >= 0 && index < data->high_water_index)
	{
		byte *player = data->data + data->size * index;

		if (*(short *)player != 0)
		{
			result = player;
		}
	}
	return result;
}

// @retail 0x2c05f0
bool c_territories_game_engine::v16(dword mask, long unused, long settings_)
{
	s_territories_state_update *settings = (s_territories_state_update *)settings_;
	dword base_mask = mask & 0x1f;
	bool result = true;

	if (base_mask)
	{
		result = ((c_engine_peer *)this)->p43(base_mask, settings_) != 0;
	}
	s_territories_state *state = g_territories_game_state;
	if (mask & 0x20)
	{
		for (long i = 0; i < (short)g_territories_game_state->territory_count; i++)
		{
			if ((short)state->marker_indices[i] != NONE)
			{
				long slot = settings->holders[i];
				byte *player = territory_player_from_slot(g_player_records, slot);
				long holder = NONE;

				if (player)
				{
					holder = data_datum_index(g_player_records, slot);
				}
				state->holder_indices[i] = holder;
				s_territory_objective_entry *entry = (s_territory_objective_entry *)game_engine_find_team_entry((short)i);
				if (entry && entry->item_index != NONE)
				{
					territory_update_item_colors(entry->item_index);
				}
			}
		}
	}
	for (long j = 0; j < 16; j++)
	{
		if (mask & (1 << (j + 6)))
		{
			state->player_progress[j].a = settings->a[j];
			state->player_progress[j].b = settings->b[j];
		}
	}
	return result;
}

#include "flexible_surface_calls.h"
struct s_sort_record;
typedef bool (__stdcall *t_record_fill_2be)(long, void *, long, long, long, void *, s_sort_record *);
void render_queue_add_surface(short group, long tag, long kind, real distance, t_record_fill_2be fill,
    dword value, void (__stdcall *callback)(void *), void *context, point3f const *position);
void __stdcall hill_on_ring_pass(long, long, long, long, long, long, void *);

// Draws the transparent layers of the hill ring material when the render queue requests them.
// @retail 0x2be650
void __stdcall hill_on_ring_draw(void *submission)
{
    material_draw_transparent_layers(submission, render_queue_fill_surface_record, hill_on_ring_pass);
}

// Queues the boundary material and its drawing callbacks at the center of the hill.
// @retail 0x2be670
void hill_queue_ring(s_hill_polygon *hill)
{
    byte *definition = g_tag_instances[g_globals_tag->index & 0xffff].bytes;
    byte *data = *(byte **)(definition + 0xc);
    byte *item = *(byte **)(data + 0x534);
    render_queue_add_surface(0, *(long *)(item + 0xc4), NONE, 640.f,
        (t_record_fill_2be)render_queue_fill_surface_record, (dword)hill_on_ring_pass,
        hill_on_ring_draw, (void *)NONE, (point3f *)&hill->center_x);
}

bool game_engine_is_round_active();
bool game_engine_add_player_score(long delta, long player_index);
void game_results_record_objective_holder(long player_index, long value14, long value10);
long game_engine_get_player_score(dword player_index);
void player_announce_points_to_win(long player_index, long score);

// Awards points each second to eligible hill occupants under the team and sole control rules.
// @retail 0x2beee0
void hill_update_scores()
{
    long players = 0;
    long teams = 0;
    s_hill_scoring_iterator iterator;
    iterator.data = g_player_records;
    iterator.absolute_index = NONE;
    iterator.index = NONE;
    while (player_iterator_next_with_unit((long *)&iterator))
    {
        if (iterator.player->time_inside)
        {
            players |= 1 << (byte)iterator.index;
            if (game_is_team_game_2be() && iterator.player->team != NONE)
                teams |= 1 << (byte)iterator.player->team;
        }
    }
    if ((g_current_game_options->engine_flags & 1))
    {
        if (game_is_team_game_2be())
        {
            if (!teams || ((teams - 1) & teams))
                return;
        }
        else if (!players || ((players - 1) & players))
            return;
    }
    if (!game_engine_is_round_active())
        return;
    if (game_is_team_game_2be())
    {
        for (long i = 0; i < 8; ++i)
        {
            if (teams & (1 << i))
                ++((long *)((byte *)g_hill_game_state + 0x180))[i];
            else
                ((long *)((byte *)g_hill_game_state + 0x180))[i] = 0;
        }
        for (long team = 0; team < 8; ++team)
        {
            long last = NONE;
            if ((teams & (1 << team)) &&
                ((long *)((byte *)g_hill_game_state + 0x180))[team] % g_game_time_globals->ticks_per_second == 0)
            {
                s_hill_scoring_iterator members;
                members.data = g_player_records;
                members.absolute_index = NONE;
                members.index = NONE;
                while (player_iterator_next_with_unit((long *)&members))
                {
                    if (members.player->team == team && members.player->time_inside)
                    {
                        bool award = true;
                        if (!(g_current_game_options->engine_flags & 2))
                        {
                            iterator.data = g_player_records;
                            iterator.absolute_index = NONE;
                            iterator.index = NONE;
                            while (player_iterator_next_with_unit((long *)&iterator))
                            {
                                if (iterator.index != members.index && iterator.player->team == members.player->team &&
                                    iterator.player->time_inside &&
                                    (iterator.player->time_inside > members.player->time_inside ||
                                    (iterator.player->time_inside == members.player->time_inside &&
                                     (members.index & 0xff) < (iterator.index & 0xff))))
                                    award = false;
                            }
                        }
                        if (award)
                        {
                            long score = game_engine_get_player_score(members.index);
                            game_engine_add_player_score(1, members.index);
                            long updated = game_engine_get_player_score(members.index);
                            last = members.index;
                            if (score != updated)
                                player_announce_points_to_win(members.index, updated);
                        }
                    }
                }
                if (last != NONE)
                    player_get_2be(last)->time_inside = 1;
            }
        }
    }
    else
    {
        s_hill_scoring_iterator members;
        members.data = g_player_records;
        members.absolute_index = NONE;
        members.index = NONE;
        while (player_iterator_next_with_unit((long *)&members))
        {
            if (members.player->time_inside && members.player->time_inside % g_game_time_globals->ticks_per_second == 0)
            {
                long score = game_engine_get_player_score(members.index);
                game_results_record_objective_holder(members.index, 4, NONE);
                game_engine_add_player_score(1, members.index);
                long updated = game_engine_get_player_score(members.index);
                if (score != updated)
                    player_announce_points_to_win(members.index, updated);
            }
        }
    }
}

void hill_ring_draw(long tag, long group, long variant, long pass, void *context,
    point2f const *vertices, long count, point3f const *center, real radius,
    real perimeter, point3f const *color, real height);

// Draws the hill boundary for one material pass in the color seen by the local player.
// @retail 0x2be5d0
void __stdcall hill_on_ring_pass(long arg_0, long arg_1, long arg_2, long arg_3,
    long arg_4, long arg_5, void *arg_6)
{
    s_hill_polygon *hill = (s_hill_polygon *)g_hill_game_state;
    if (hill->count >= 4 && !(hill->count & 1))
    {
        long player = NONE;
        s_color_bits color;
        if (g_render_view_storage.view_context.local_user != NONE)
            player = g_local_player_assignments->entries[g_render_view_storage.view_context.local_user];
        hill_color(player, &color);
        hill_ring_draw(arg_0, arg_2, arg_3, arg_4, arg_6, hill->vertices, 32,
            (point3f *)&hill->center_x, hill->radius, hill->perimeter, (point3f *)&color, 0.8f);
    }
}
