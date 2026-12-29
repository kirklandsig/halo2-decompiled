// @flags /O2 /arch:SSE /Gr
/* King of the Hill scores players inside a boundary drawn from map markers.
   Territories awards points for holding marked areas after capture. Each mode has its own
   functions here to update scores, show who controls each objective and send changes to clients.
   Both modes adjust spawn scores near objectives. A territory affects spawn scores for its
   holder and teammates. Only the holder earns the individual point.
   The hill outline is a spline, a loop of curves sampled at 32 points for scoring and drawing.
   In hill_game_engine.cpp, c_hill_game_engine::update calls hill_update_scores, near the end of this file.
   In this file, c_territories_game_engine::update handles captures and scoring for Territories.
   The hill's bonuses, client updates, outline and boundary test come first. Territories follows, from
   c_territories_game_engine::set_up_for_map to its apply_mode_update, with the hill's
   add_spawn_influences in between. The hill's ring and scoring come last. */

#include "simulation_types.h"
#include "saved_game_variant_types.h"
#include "object_kinds.h"
#include "object_placement_data.h"
#include <string.h>
#include "player_datum.h"
#include <math.h>
#include <wchar.h>
#include "base_definitions.h"
#include "globals.h"
#include "marker_search.h"
#include "game_engine_interface.h"
#include "game_engine_globals_update.h"
#include "object_datum.h"
#include "weapon_definition.h"
#include "weapons.h"
#include "layout_checks.h"
#include "hill_polygon_and_scoring.h"
#include "multiplayer_mode_classes.h"
#include "game_engine_events.h"
#include "engine_object_definition.h"
#include "hud_marker.h"
#include "data_array.h"
#include "player_team_colors.h"
#include "view_context_storage.h"
#include "simulation_entity_create.h"
#include "game_engine_state_queries.h"
#include "game_engine_shared_rules.h"
#include "localized_string_tables.h"
#include "unicode_strings.h"
#include "player_queries.h"
#include "player_hud_markers.h"
#include "game_engine_team_lookup.h"
#include "object_deletion.h"
#include "object_transforms.h"
#include "object_creation.h"
#include "simulation_objects.h"
#include "simulation_event_senders.h"
#include "object_base_type.h"
#include "game_engine_player_colors.h"
#include "game_engine_points.h"
#include "player_spawn_influences.h"
#include "game_engine_team_color.h"
#include "game_results_recording.h"
#include "multiplayer_starting_weapons.h"
#include "hill_ring_drawing.h"
#include "game_loop.h"
#include "render_queue.h"
#include "render_queue_sources.h"
#include "material_surface_passes.h"
#include "value_limits.h"
#include "port_differences.h"
#include "weapon_objective_type.h"

void render_queue_add_surface(short group, long tag, long unused_part_type, real screen_size, t_record_fill fill,
	dword draw, t_transparent_draw_callback callback, void *geometry_handle, point3f const *position);
void __stdcall hill_on_ring_pass(long tag_index, long render_context, long group, long stage,
	long pass, long surface_context, void *sort_record);

enum
{
	k_hill_maximum_height_markers = 8,
	k_hill_player_slot_mask = 0xff,
	k_hill_markers_per_segment = 2,
	k_cubic_control_point_count = 4,
	k_maximum_territories = 8,
	k_territory_maximum_markers = 8,
	k_territory_none = 0xff,
	k_territory_minimum_seconds = 1,
	k_preserved_influence_words = 2
};

enum e_hill_marker_role
{
	_hill_marker_outline = 0,
	_hill_marker_height_bound = 1
};

enum e_scenario_marker_type
{
	_scenario_marker_territory = 10
};

// The player models whose HUD shows markers in the alternate style. Models 1 and 3 are the same character,
// 1 in the campaign and 3 in multiplayer. first_person_users.h names all four models.
enum e_marker_player_model
{
	k_first_alternate_style_model = 1,
	k_second_alternate_style_model = 3
};

enum e_hud_marker_icon_kind
{
	_hud_marker_icon_hill = 6,
	_hud_marker_icon_territory = 7
};

enum e_territories_event_subtype
{
	_territories_event_start = 0,
	_territories_event_captured = 1,
	_territories_event_lost = 2,
	_territories_event_team_captured = 4,
	_territories_event_team_lost = 5
};

// Each slot has a localized scenario name, empty if the list or entry is missing.
enum e_territory_name
{
	_territory_name_0 = 0x1a0006c5,
	_territory_name_1 = 0x1a0006c6,
	_territory_name_2 = 0x1a0006c7,
	_territory_name_3 = 0x1a0006c8,
	_territory_name_4 = 0x1a0006c9,
	_territory_name_5 = 0x1a0006ca,
	_territory_name_6 = 0x1a0006cb,
	_territory_name_7 = 0x1a0006cc
};

#define k_hill_crossing_test_length 100.0f
#define k_hill_crossing_epsilon 1e-4f
#define k_hill_height_padding_below 0.1f
#define k_hill_height_padding_above 0.8f
#define k_territory_holders_update_flag 0x20
#define k_territory_player_update_bit_base 6
#define k_territory_height_above_padding 0.8f
#define k_territory_minimum_radius 1.0f
#define k_territory_minimum_depth_below 0.1f
#define k_territory_minimum_height_above 0.9f
#define k_territory_decay_ticks 3
#define k_territory_hud_progress_max 63
#define k_all_tint_colors_mask 15
#define k_territory_claimed_marker_height 0.4f
#define k_hill_ring_screen_size 640.f
#define k_hill_uncontested_scoring_flag 1
#define k_hill_team_all_occupants_score_flag 2
#define k_hill_ring_height 0.8f

// The state of a King of the Hill match: the boundary, a shared clock for each team and who is inside.
// Each player's own timer is ticks_in_hill in the player record.
// s_hill_state_unsigned_view in hill_game_engine.cpp reads the mask as unsigned player bits.
// Here the mask matches the signed update field and the colors copy point3f values.
struct s_hill_state
{
	s_hill_polygon polygon;
	long team_timers[k_variant_team_limit];
	long hill_index;
	long time_to_move; // Ticks until the hill moves.
	short occupant_mask; // One bit for each player slot.
	byte unknown1aa[2];
	point3f colors[k_hill_color_count];
};

CHECK_OFFSET(s_hill_polygon, center, 0x164);
CHECK_SIZE(s_hill_state, 0x1dc);
CHECK_OFFSET(s_hill_state, hill_index, 0x1a0);
CHECK_OFFSET(s_hill_state, time_to_move, 0x1a4);
CHECK_OFFSET(s_hill_state, colors, 0x1ac);

// The state of a Territories match. A territory is neutral or belongs to one player, even in a team game.
// Neutralization removes the current holder. Capture gives the neutral territory to a player.
// In player_progress, neutralization_ticks and capture_ticks are the progress of one player.
// The fields of the same names at the end of the record are the ticks required, the same for every player.
struct s_territories_state
{
	/* A cylinder around the center of each territory, in world units. A player inside it can capture. */
	real radii[k_maximum_territories];
	real depths_below_center[k_maximum_territories];
	real heights_above_center[k_maximum_territories];
	word marker_indices[k_maximum_territories]; /* Scenario marker at the center. Read as a short, 0xffff is NONE. */
	long holder_indices[k_maximum_territories]; /* Player index, or NONE for a neutral territory. */
	/* Territory 0xff means none. Read as a char it is NONE. HUD progress runs from 0 to 63. */
	struct
	{
		short neutralization_ticks;
		short capture_ticks;
		byte previous_territory;
		byte current_territory;
		byte hud_progress;
		byte unknown7;
	} player_progress[k_variant_player_limit];
	word neutralization_ticks;
	word capture_ticks;
	word territory_count;
	byte unknown116[2];
};

CHECK_SIZE(s_territories_state, 0x118);
CHECK_OFFSET(s_territories_state, marker_indices, 0x60);
CHECK_OFFSET(s_territories_state, neutralization_ticks, 0x110);
CHECK_OFFSET(s_multiplayer_match_state, game_type_state, 0xfc);

/* The host sends one of these two updates to the clients of a match.
   The first fields of both match the layout of s_match_state_update. Its last word is cleared at initialization.
   Clients rebuild the hill polygon from the map. s_king_globals_update sends the same
   one-bit-per-player mask as an unsigned word. */
struct s_hill_state_update
{
	s_game_engine_globals_update globals;
	word shared_state_tail;
	short hill_index;
	short occupant_mask;
};

/* The rules use 0xff for no territory. s_territories_globals_update reads the same
   territory indices as signed bytes to encode NONE. */
struct s_territories_state_update
{
	s_game_engine_globals_update globals;
	word shared_state_tail;
	long holder_slots[k_maximum_territories];
	byte current_territory[k_variant_player_limit];
	byte hud_progress[k_variant_player_limit];
};

CHECK_SIZE(s_hill_state_update, 0x28);
CHECK_OFFSET(s_hill_state_update, hill_index, 0x24);
CHECK_SIZE(s_territories_state_update, 0x64);
CHECK_OFFSET(s_territories_state_update, holder_slots, 0x24);
CHECK_OFFSET(s_territories_state_update, current_territory, 0x44);
CHECK_OFFSET(s_territories_state_update, hud_progress, 0x54);

s_hill_state *g_hill_game_state;
s_territories_state *g_territories_game_state;
// The hill stores the three components after alpha as the coordinates of a point.
point3f *g_color_rgb_white = (point3f *)&g_color_opaque_white.rgb;

class c_territories_game_engine : public c_game_engine
{
public:
	virtual long get_type()
	{
		return _match_engine_territories;
	}
	virtual long get_simulation_entity_type()
	{
		return _simulation_entity_territories_globals;
	}
	virtual void add_spawn_influences(long, long);
	virtual bool player_has_bonus(long, long);
	virtual bool set_up_for_map();
	virtual bool prepare_round();
	virtual void on_player_ready(long);
	virtual void on_player_team_changed(long);
	virtual void on_game_started();
	virtual void draw_player_hud(long);
	virtual bool can_pick_up_objective(long, long);
	virtual void update();
	virtual void on_objective_registered(long);
	virtual void initialize_mode_state(long state_size, s_match_state_update *mode_update);
	virtual void build_mode_update(dword *flags, long state_size, long update_address);
	virtual bool apply_mode_update(dword mask, long state_size, long update_address);
	virtual long get_event_token_text(long, long, long, long, long);
};

c_territories_game_engine g_territories_engine;
c_game_engine *g_territories_mode_engine = &g_territories_engine;

// Sets all four hill colors to white when the map starts.
// @retail 0x2bd960
void hill_reset_colors()
{
	s_hill_state *state = g_hill_game_state;

	state->colors[0] = *g_color_rgb_white;
	state->colors[1] = *g_color_rgb_white;
	state->colors[2] = *g_color_rgb_white;
	state->colors[3] = *g_color_rgb_white;
}

// Returns true if the player has the requested bonus.
// Hill bonuses replace the usual bonuses while ticks_in_hill is positive.
// Distributed clients keep the timer at zero and use the usual bonuses.
// @retail 0x2bd9d0
bool c_hill_game_engine::player_has_bonus(long player_index, long bonus_type)
{
	s_player_datum *player =
		(s_player_datum *)(g_player_records->data +
			(player_index & k_record_pool_index_mask) * (long)sizeof(s_player_datum));
	bool result = false;

	if (player->ticks_in_hill > 0)
	{
		if (bonus_type == _player_bonus_extra_damage)
			result = g_current_game->hill_traits.extra_damage;
		else if (bonus_type == _player_bonus_damage_resistance)
			result = g_current_game->hill_traits.damage_resistance;
		else if (bonus_type == _player_bonus_camouflage)
			result = g_current_game->hill_traits.camouflage;
	}
	else
		result = c_game_engine::player_has_bonus(player_index, bonus_type);
	return result;
}

// Records credited kills of hill occupants and credited kills from inside the hill.
// A positive hill timer identifies an occupant. A kill can count toward both.
// The killer must exist and differ from the victim. Uncredited kills, including
// betrayals, count toward neither. A reported suicide can still give an enemy
// credit for the kill through the victim's damage history.
// @retail 0x2bda60
void c_hill_game_engine::on_player_kill(long killer_index, long victim_index, bool kill_uncredited, long kill_award)
{
	if (((s_player_datum *)(g_player_records->data +
		(victim_index & k_record_pool_index_mask) * (long)sizeof(s_player_datum)))->ticks_in_hill > 0 &&
		!kill_uncredited && killer_index != NONE && killer_index != victim_index)
	{
		game_results_add_player_counter(killer_index, game_engine_is_team_game(), _game_statistic_kills_of_hill_occupants, 1);
	}
	if (killer_index != NONE && !kill_uncredited && killer_index != victim_index &&
		((s_player_datum *)(g_player_records->data +
			(killer_index & k_record_pool_index_mask) * (long)sizeof(s_player_datum)))->ticks_in_hill > 0)
	{
		game_results_add_player_counter(killer_index, game_engine_is_team_game(), _game_statistic_kills_from_the_hill, 1);
	}
}

// Starts the replicated hill state with hill zero and an empty occupant mask.
// @retail 0x2bdb40
void c_hill_game_engine::initialize_mode_state(long state_size, s_match_state_update *mode_update)
{
	s_hill_state_update *update = (s_hill_state_update *)mode_update;

	memset(update, 0, sizeof(s_hill_state_update));
	((c_game_engine_interface *)this)->initialize_shared_state((s_match_state_update *)update);
}

// Copies requested changes into the update and returns the changed field mask through flags.
// @retail 0x2bdb80
void c_hill_game_engine::build_mode_update(dword *flags, long state_size, long update_address)
{
	s_hill_state_update *update = (s_hill_state_update *)update_address;
	long result = 0;
	dword shared_mask = *flags & k_match_update_mask;

	if (shared_mask)
		((c_game_engine_interface *)this)->build_shared_update(shared_mask, (dword *)&result, (s_match_state_update *)update);

	s_hill_state *state = g_hill_game_state;
	if (*flags & k_hill_index_update_flag)
	{
		if (update->hill_index != state->hill_index)
		{
			update->hill_index = (short)state->hill_index;
			result |= k_hill_index_update_flag;
		}
	}
	if (*flags & k_hill_occupants_update_flag)
	{
		if (update->occupant_mask != state->occupant_mask)
		{
			update->occupant_mask = state->occupant_mask;
			result |= k_hill_occupants_update_flag;
		}
	}
	*flags = result;
}

// Apply a hill update on a client and return true if the shared update succeeds or none is requested.
// Rebuild the boundary only when the hill index changes. NONE clears the outline count.
// @retail 0x2bdc00
bool c_hill_game_engine::apply_mode_update(dword flags, long state_size, long update_address)
{
	s_hill_state_update *update = (s_hill_state_update *)update_address;
	dword shared_mask = flags & k_match_update_mask;
	bool result = true;

	if (shared_mask)
		result = ((c_game_engine_interface *)this)->apply_shared_update(shared_mask, (s_match_state_update *)update) != 0;
	s_hill_state *state = g_hill_game_state;
	if (flags & k_hill_index_update_flag)
	{
		long hill_index = update->hill_index;

		if (state->hill_index != hill_index)
		{
			state->hill_index = hill_index;
			state->polygon.hill_set(hill_index);
		}
	}
	if (flags & k_hill_occupants_update_flag)
	{
		if (state->occupant_mask != update->occupant_mask)
		{
			state->occupant_mask = update->occupant_mask;
		}
	}
	return result;
}

// Copies the scenario marker positions in the order specified by the hill spline.
// @retail 0x2bdd20
void hill_spline_get_positions(s_hill_polygon *spline, point3f *points)
{
	for (long i = 0; i < spline->count; i++, points++)
	{
		s_loaded_scenario *scenario = g_scenario;
		s_marker_entry *entry = &scenario->marker_entries[spline->ids[i]];

		if (points)
			*points = entry->position;
	}
}

// Write the four control points for one cubic segment of the hill outline.
// Each pair of markers supplies the two inner control points. The endpoints are the midpoints
// between this pair and its neighbors, wrapping around to close the spline.
// @retail 0x2bdd70
void hill_spline_get_controls(s_hill_polygon *spline, point3f *points, long segment_index, point3f *out)
{
	long segment_start_marker = segment_index * (long)k_hill_markers_per_segment;
	long previous_pair_second_marker = segment_start_marker - 1;
	long second_marker = segment_start_marker + 1;
	long next_pair_first_marker = segment_start_marker + (long)k_hill_markers_per_segment;

	if (previous_pair_second_marker < 0)
		previous_pair_second_marker += spline->count;
	if (next_pair_first_marker >= spline->count)
		next_pair_first_marker -= spline->count;

	point3f &first_output = out[0];
	point3f *previous_point = &points[previous_pair_second_marker];
	point3f *first_point = &points[segment_start_marker];
	point3f *second_point = &points[second_marker];
	point3f *next_point = &points[next_pair_first_marker];
	first_output.x = first_point->x + previous_point->x;
	first_output.y = first_point->y + previous_point->y;
	first_output.z = first_point->z + previous_point->z;
	first_output.x *= 0.5f;
	first_output.y *= 0.5f;
	first_output.z *= 0.5f;
	out[1] = *first_point;
	out[2] = *second_point;
	point3f &last_output = out[3];
	last_output.x = next_point->x + second_point->x;
	last_output.y = next_point->y + second_point->y;
	last_output.z = next_point->z + second_point->z;
	last_output.x *= 0.5f;
	last_output.y *= 0.5f;
	last_output.z *= 0.5f;
}

// Evaluates the cubic Bezier segment at the given fraction. The argument order matches the original's code.
// @retail 0x2bde90
void hill_spline_evaluate_cubic(real fraction, point3f *points, point3f *out)
{
	real cubed = fraction * fraction * fraction;
	real squared = fraction * fraction;
	real linear = fraction;
	real basis_matrix[k_cubic_control_point_count][k_cubic_control_point_count] =
	{
		{ -1.0f, 3.0f, -3.0f, 1.0f },
		{ 3.0f, -6.0f, 3.0f, 0.0f },
		{ -3.0f, 3.0f, 0.0f, 0.0f },
		{ 1.0f, 0.0f, 0.0f, 0.0f }
	};
	real weights[k_cubic_control_point_count];
	long control_index = 0;

	do
	{
		weights[control_index] = basis_matrix[control_index][0] * cubed +
			basis_matrix[control_index][1] * squared + basis_matrix[control_index][2] * linear +
			basis_matrix[control_index][3];
		control_index++;
	}
	while (control_index < k_cubic_control_point_count);

	*out = *g_real_math_origin3d;
	out->x = points[0].x * weights[0] + points[1].x * weights[1] + points[2].x * weights[2] + points[3].x * weights[3];
	out->y = points[0].y * weights[0] + points[1].y * weights[1] + points[2].y * weights[2] + points[3].y * weights[3];
	out->z = points[0].z * weights[0] + points[1].z * weights[1] + points[2].z * weights[2] + points[3].z * weights[3];
}

/* Samples the closed spline for the outline and perimeter. The center is the mean of the
   outline markers. The greatest horizontal distance from the center to a marker sets the radius. */
// @retail 0x2be050
void hill_build_polygon(s_hill_polygon *hill, long hill_index)
{
	long segment_count;
	long vertex;
	long marker_ids[k_hill_maximum_height_markers];
	point3f control[k_cubic_control_point_count];
	point3f point;
	point3f points[k_hill_maximum_markers];
	long i;
	long count;

	// Sample each cubic spline segment into the polygon vertices.
	segment_count = hill->count / (long)k_hill_markers_per_segment;
	vertex = 0;
	hill_spline_get_positions(hill, points);
	for (i = 0; i < segment_count; i++)
	{
		long steps = hill->steps[i];

		hill_spline_get_controls(hill, points, i, control);
		for (long j = 0; j < steps; j++)
		{
			hill_spline_evaluate_cubic((real)j / (real)steps, control, &point);
			hill->vertices[vertex].x = point.x;
			hill->vertices[vertex].y = point.y;
			vertex++;
		}
	}

	// Sum the horizontal edge lengths around the closed outline.
	hill->perimeter = 0.0f;
	for (i = 0; i < k_hill_polygon_vertex_count; i++)
	{
		long previous = (i != 0) ? i - 1 : k_hill_polygon_vertex_count - 1;
		real dx = hill->vertices[previous].x - hill->vertices[i].x;
		real dy = hill->vertices[previous].y - hill->vertices[i].y;

		hill->perimeter += (real)sqrt(dy * dy + dx * dx);
	}

	// Average the outline markers to find the hill center.
	count = hill->count;
	hill->center = *g_real_math_origin3d;
	if (count > 0)
	{
		for (i = 0; i != count; i++)
		{
			hill->center.x = points[i].x + hill->center.x;
			hill->center.y = points[i].y + hill->center.y;
			hill->center.z = points[i].z + hill->center.z;
		}
	}
	real scale = 1.0f / (real)count;
	point3f *center = &hill->center;
	center->x = center->x * scale;
	center->y = center->y * scale;
	center->z = center->z * scale;

	// Set the enclosing radius to the farthest outline marker horizontally.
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

	// Start with the height range of the outline markers.
	hill->z_min = hill->center.z;
	hill->z_max = hill->center.z;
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
	// Up to eight height markers extend only the vertical range.
	count = marker_find_matching(0, 0.0f, (short)(hill_index + k_hill_first_marker_type), NONE,
		_hill_marker_height_bound, k_hill_maximum_height_markers, marker_ids, 0.0f);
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
	hill->z_min -= k_hill_height_padding_below;
	hill->z_max += k_hill_height_padding_above;
}

/* Builds the hill boundary from marker pairs, dropping an unpaired marker.
   Fewer than four matches leave the old count and steps in place and can mix
   old and new marker IDs in a rebuild. Only NONE clears the count. */
// @retail 0x2bdc70
void s_hill_polygon::hill_set(long hill_index)
{
	if (hill_index != NONE)
	{
		long count = marker_find_matching(0, 0.0f, (short)(hill_index + k_hill_first_marker_type), NONE,
			_hill_marker_outline, k_hill_maximum_markers, ids, 0.0f);

		if (count >= k_hill_minimum_markers)
		{
			long segment_count;

			count -= count & 1;
			this->count = count;
			segment_count = count / (long)k_hill_markers_per_segment;
			for (long i = 0; i < segment_count; i++)
			{
				steps[i] = (i + 1) * k_hill_polygon_vertex_count / segment_count -
					i * k_hill_polygon_vertex_count / segment_count;
			}
		}
		/* The separate check of the stored count matches the original's code. */
		if (this->count >= k_hill_minimum_markers && !(this->count & 1))
		{
			hill_build_polygon(this, hill_index);
		}
	}
	else
	{
		this->count = 0;
	}
}

// Return the player record without checking the index. The caller must supply a valid player index.
// Player lookups here and above use the record size as a signed byte stride to match the original's code.
static inline s_player_datum *player_get_unchecked(long player_index)
{
	return (s_player_datum *)(g_player_records->data +
		(player_index & k_record_pool_index_mask) * (long)sizeof(s_player_datum));
}

// Return true if the match has an engine and the variant enables teams.
// hill_color and hill_update_scores inline this test, while the statistics calls use game_engine_is_team_game.
static inline bool hill_is_team_game()
{
	bool result = false;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
	{
		result = TEST_FIELD_BIT(g_current_game->variant_flags.teams_enabled);
	}
	return result;
}

// Set the HUD marker color for the viewing player's model.
// This inline lookup uses the default style when there is no viewing player.
static __forceinline void local_marker_color_inline(s_color_bits *color)
{
	color3f *marker = &g_hud_marker_style_colors[_hud_marker_style_default].rgb;

	if (g_render_view_storage.view_context.local_user != NONE)
	{
		long local_player_index = g_local_player_assignments->players_by_user[g_render_view_storage.view_context.local_user];

		if (local_player_index != NONE)
		{
			s_player_datum *player =
				(s_player_datum *)(g_player_records->data +
				(local_player_index & k_record_pool_index_mask) * (long)sizeof(s_player_datum));

			if (player->settings.representation_byte == k_first_alternate_style_model ||
				player->settings.representation_byte == k_second_alternate_style_model)
			{
				marker = &g_hud_marker_style_colors[_hud_marker_style_alternate].rgb;
			}
		}
	}
	color->rgb = *marker;
}

/* Choose the hill color for this view. Count only occupants with units. A player sees gray
   if the hill is empty or contains both teammates and opponents. Otherwise team games use
   the last occupant's team color. Individual games and views without a player use the local marker color. */
// @retail 0x2be3b0
void hill_color(long player_index, s_color_bits *color)
{
	if (player_index != NONE)
	{
		s_player_datum *player = player_get_unchecked(player_index);
		bool friendly = false;
		bool enemy = false;
		long occupant = NONE;
		s_player_iterator iterator;

		// Group occupants by whether their team number matches the viewer's.
		iterator.data = g_player_records;
		iterator.index = NONE;
		iterator.datum_index = NONE;
		while (player_iterator_next_with_unit((long *)&iterator))
		{
			if ((1 << (byte)iterator.datum_index) & (word)g_hill_game_state->occupant_mask)
			{
				if (iterator.player->team == player->team)
				{
					occupant = iterator.datum_index;
					friendly = true;
				}
				else
				{
					occupant = iterator.datum_index;
					enemy = true;
				}
			}
		}
		// The viewer sees gray for both sides or neither.
		if (friendly)
		{
			if (enemy)
			{
				color->rgb = *g_color_rgb_gray;
				return;
			}
		}
		else if (!enemy)
		{
			color->rgb = *g_color_rgb_gray;
			return;
		}
		// In team games the last occupant supplies the color.
		if (hill_is_team_game())
		{
			color3f team_color;
			long team = player_get_unchecked(occupant)->team;

			team_color = team_get_color(team);
			color->rgb = team_color;
		}
		else
		{
			local_marker_color_inline(color);
		}
	}
	else
	{
		local_marker_color_inline(color);
	}
}

/* Draw the hill's center marker on the HUD if the outline is valid.
   The marker fades in from one to two hill radii of horizontal distance.
   Without a unit, only the viewer's HUD opacity applies. */
// @retail 0x2be6d0
void hill_marker(long local_user, s_hill_polygon *hill)
{
	if (hill->count >= k_hill_minimum_markers && !(hill->count & 1))
	{
		real fade = 1.0f;
		long player_index;
		s_color_bits color;
		s_hud_marker hud_marker;

		// Fade the center icon as the viewer approaches the hill.
		if (local_user != NONE)
		{
			player_index = g_local_player_assignments->players_by_user[local_user];
			if (player_index != NONE)
			{
				s_player_datum *player =
					(s_player_datum *)(g_player_records->data +
					(player_index & k_record_pool_index_mask) * (long)sizeof(s_player_datum));

				if (player->unit_index != NONE)
				{
					point3f position;
					real dx;
					real dy;
					real distance;

					object_get_world_position(player->unit_index, &position);
					dx = hill->center.x - position.x;
					dy = hill->center.y - position.y;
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

		// The color lookup reads the local assignment again after the position query.
		player_index = NONE;
		if (local_user != NONE)
		{
			player_index = g_local_player_assignments->players_by_user[local_user];
		}
		hill_color(player_index, &color);
		hud_marker.never_fades = 1;
		hud_marker.has_border = 0;
		hud_marker.label_index = k_hud_marker_label_index;
		hud_marker.position = hill->center;
		hud_marker.base_height = 0.0f;
		hud_marker.maximum_lift = k_marker_default_maximum_lift;
		hud_marker.screen_height_offset = 0.0f;
		hud_marker.ignored_object_index = NONE;
		hud_marker.primary_color = color;
		hud_marker.secondary_color = color;
		hud_marker.alpha = fade;
		hud_marker.fill_fraction = 1.0f;
		hud_marker.icon_count = 1;
		hud_marker.icons[0].kind = _hud_marker_icon_hill;
		hud_marker.icons[0].primary_color = color;
		hud_marker.icons[0].secondary_color = color;
		hud_marker.icons[0].timer_fraction = 1.0f;
		hud_marker.icons[0].player_index = NONE;
		hud_marker_draw(&hud_marker);
	}
}

// Return true if the player's unit is inside the hill's scoring boundary.
// Within the height limits and strictly inside the radius, a 100-unit segment from the player
// along positive x must cross an odd number of edges. Include only each edge's start to count shared vertices once.
// @retail 0x2be880
bool hill_has_player_in_bounds(long player_index, s_hill_polygon *polygon)
{
	bool result = false;

	if (player_index != NONE && polygon->count >= k_hill_minimum_markers && !(polygon->count & 1))
	{
		s_player_datum *player =
			(s_player_datum *)(g_player_records->data +
				(player_index & k_record_pool_index_mask) * (long)sizeof(s_player_datum));

		if (player->unit_index != NONE)
		{
			point3f position;

			object_get_world_position(player->unit_index, &position);
			if (position.z >= polygon->z_min && polygon->z_max >= position.z)
			{
				real dx = polygon->center.x - position.x;
				real dy = polygon->center.y - position.y;

				real radius_squared = polygon->radius * polygon->radius;
				real center_distance_squared = dx * dx;
				center_distance_squared += dy * dy;
				if (center_distance_squared < radius_squared)
				{
					// Test the horizontal segment against each polygon edge.
					long crossings = 0;

					for (long vertex = 0; vertex < k_hill_polygon_vertex_count; vertex++)
					{
						long previous = (vertex != 0) ? vertex - 1 : k_hill_polygon_vertex_count - 1;
						real determinant =
							(polygon->vertices[vertex].y - polygon->vertices[previous].y) * -k_hill_crossing_test_length;

						if (fabs(determinant) > k_hill_crossing_epsilon)
						{
							real start_y = polygon->vertices[previous].y - position.y;
							real edge_fraction = start_y * k_hill_crossing_test_length;
							real inverse = 1.0f / determinant;
							edge_fraction *= inverse;
							real ray_fraction =
								((polygon->vertices[vertex].x - polygon->vertices[previous].x) * start_y -
								(polygon->vertices[vertex].y - polygon->vertices[previous].y) *
								(polygon->vertices[previous].x - position.x)) * inverse;

							if (edge_fraction >= 0.0f && edge_fraction < 1.0f &&
								ray_fraction >= 0.0f && ray_fraction < 1.0f)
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

// Initialize the territory state for the map and always return true.
// Clear the markers and holders, then convert both time limits from seconds to ticks.
// Neutralization and capture each take at least one second.
// @retail 0x2bf310
bool c_territories_game_engine::set_up_for_map()
{
	// The state spans game_type_state and its tail. Byte addressing preserves the reloads
	// of the game settings and tick rate between stores below.
	s_territories_state *state =
		(s_territories_state *)((byte *)g_multiplayer_match_state + (long)offsetof(s_multiplayer_match_state, game_type_state));

	memset(state, 0, (long)sizeof(s_territories_state));
	for (long i = 0; i < k_maximum_territories; ++i)
		state->marker_indices[i] = (word)NONE;
	for (long j = 0; j < k_maximum_territories; j++)
		state->holder_indices[j] = NONE;
	g_territories_game_state = state;

	short neutralization_setting = g_current_game->territory_neutralization_time;
	long neutralization_seconds = neutralization_setting < k_territory_minimum_seconds ?
		k_territory_minimum_seconds : neutralization_setting;
	state->neutralization_ticks = g_game_time_globals->ticks_per_second * neutralization_seconds;

	short capture_setting = g_current_game->territory_capture_time;
	long capture_seconds = capture_setting < k_territory_minimum_seconds ?
		k_territory_minimum_seconds : capture_setting;
	state->capture_ticks = capture_seconds * g_game_time_globals->ticks_per_second;
	state->territory_count = g_current_game->territory_count;
	return true;
}

// Mark the selected territory fields for transmission if the match has a simulation entity.
static inline void territory_mark_globals_changed(dword mask)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] &&
		g_multiplayer_match_state->globals_entity_index != NONE)
	{
		simulation_entity_mark_changed(g_multiplayer_match_state->globals_entity_index, mask);
	}
}

// Mark the holders for a simulation update. One change sends all eight slots together.
static inline void territory_mark_holders_changed()
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] &&
		g_multiplayer_match_state->globals_entity_index != NONE)
	{
		simulation_entity_mark_changed(g_multiplayer_match_state->globals_entity_index, k_territory_holders_update_flag);
	}
}

// Unregisters the territory's flag and marks it for deletion.
// The territory number identifies the flag's slot in the objective list.
static inline void territory_drop_flag(long territory)
{
	s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)territory);

	if (entry)
	{
		long item_index = entry->object_index;

		if (item_index != NONE)
		{
			game_engine_unregister_objective(item_index);
			object_request_deletion(item_index);
		}
	}
}

/* Release held, marked territories and remove their flags for the new round. Always return true. */
// @retail 0x2bf3d0
bool c_territories_game_engine::prepare_round()
{
	for (long i = 0; i < (short)g_territories_game_state->territory_count; i++)
	{
		s_territories_state *state = g_territories_game_state;

		if ((short)state->marker_indices[i] != NONE && state->holder_indices[i] != NONE)
		{
			state->holder_indices[i] = NONE;
			territory_mark_holders_changed();
			territory_drop_flag(i);
		}
	}
	return true;
}

/* Release the player's marked territories and remove their flags on a team change.
   Distributed clients leave this to the host. */
// @retail 0x2bf4e0
void c_territories_game_engine::on_player_team_changed(long player_index)
{
	if (g_current_game->simulation_mode != _simulation_distributed_client)
	{
		for (long i = 0; i < (short)g_territories_game_state->territory_count; i++)
		{
			s_territories_state *state = g_territories_game_state;

			if ((short)state->marker_indices[i] != NONE && state->holder_indices[i] == player_index &&
				state->holder_indices[i] != NONE)
			{
				state->holder_indices[i] = NONE;
				territory_mark_holders_changed();
				territory_drop_flag(i);
			}
		}
	}
}

// spawn_influences_initialize fills the common heights and one set of radii and weight per type.
// The match keeps the first two words when it clears these settings.
// type_string_ids points at a string id for each type (g_spawn_influence_types_table). Nothing in this file reads it.
struct s_territory_spawn_settings
{
	dword preserved[k_preserved_influence_words];
	real upper_height;
	real lower_height;
	struct
	{
		real inner_radius;
		real outer_radius;
		real weight;
	} types[k_spawn_influence_type_count];
	byte const *type_string_ids;
};
CHECK_OFFSET(s_territory_spawn_settings, types, 0x10);
CHECK_SIZE(s_territory_spawn_settings, 0xa4);

extern dword g_spawn_influence_definitions[sizeof(s_territory_spawn_settings) / sizeof(dword)];
#define TERRITORY_SPAWN_SETTINGS ((s_territory_spawn_settings const *)g_spawn_influence_definitions)

// The same list as s_spawn_influence_list. Only with the five values as an array does add_spawn_influences keep the
// original order of its instructions. They are the inner and outer radius, the upper and lower height and the weight.
struct s_territory_spawn_influence
{
	point3f point;
	real values[5];
};

struct s_territory_spawn_influence_list
{
	long count;
	s_territory_spawn_influence influences[k_maximum_spawn_influences];
};

// Appends a region that changes the score of nearby spawn points if the list has room.
static __forceinline void territory_spawn_influence_add(s_territory_spawn_influence_list *list, point3f position,
	real inner_radius, real outer_radius, real upper_height, real lower_height, real weight)
{
	if (list->count < k_maximum_spawn_influences)
	{
		s_territory_spawn_influence *item = &list->influences[list->count++];

		item->point = position;
		item->values[0] = inner_radius;
		item->values[1] = outer_radius;
		item->values[2] = upper_height;
		item->values[3] = lower_height;
		item->values[4] = weight;
	}
}

// Add spawn influences at marked territories held by the player or a teammate.
// Each influence affects the scores of nearby spawn points.
// @retail 0x2bf740
void c_territories_game_engine::add_spawn_influences(long player_index, long list_pointer)
{
	s_territory_spawn_influence_list *list = (s_territory_spawn_influence_list *)list_pointer;
	s_territories_state *state = g_territories_game_state;

	for (long i = 0; i < (short)g_territories_game_state->territory_count; i++)
	{
		if ((short)state->marker_indices[i] != NONE)
		{
			if (state->holder_indices[i] == player_index ||
				(state->holder_indices[i] != NONE && datum_get_inlined(g_player_records, state->holder_indices[i]) &&
				 player_get_unchecked(state->holder_indices[i])->team == player_get_unchecked(player_index)->team))
			{
				point3f const *marker_position = &g_scenario->marker_entries[(short)state->marker_indices[i]].position;
				territory_spawn_influence_add(list, *marker_position,
					TERRITORY_SPAWN_SETTINGS->types[_spawn_friendly_territory].inner_radius,
					TERRITORY_SPAWN_SETTINGS->types[_spawn_friendly_territory].outer_radius,
					TERRITORY_SPAWN_SETTINGS->upper_height,
					TERRITORY_SPAWN_SETTINGS->lower_height,
					TERRITORY_SPAWN_SETTINGS->types[_spawn_friendly_territory].weight);
			}
		}
	}
}

#undef TERRITORY_SPAWN_SETTINGS

// Extend the capture cylinder's limits using the marker's distance and height.
// Allow extra space above the marker. The capture test excludes the cylinder's boundary.
PRIVATE __forceinline void territory_marker_extents_include(s_territories_state *state, long index,
	point3f const *origin, point3f const *point)
{
	vector3f delta;
	vector3d_from_points3d(origin, point, &delta);
	real square = delta.j * delta.j + delta.i * delta.i;
	real distance = (real)sqrt(square);
	real below = origin->z - point->z;
	real above = point->z - origin->z + k_territory_height_above_padding;
	state->radii[index] = MAX(state->radii[index], distance);
	state->depths_below_center[index] = MAX(state->depths_below_center[index], below);
	state->heights_above_center[index] = MAX(state->heights_above_center[index], above);
}

PRIVATE __forceinline void territory_marker_position_copy(point3f *destination, point3f const *source)
{
	*destination = *source;
}

// Build the territory capture cylinders from the map markers.
// The first _scenario_marker_territory marker with a territory's number sets the center. Up to seven more
// extend the radius and height limits. A count of zero searches all eight groups
// but leaves none active for occupancy tests.
// @retail 0x2bf5b0
void c_territories_game_engine::on_game_started()
{
	s_territories_state *state = g_territories_game_state;
	s_loaded_scenario *scenario = g_scenario;

	for (long i = 0; i < k_maximum_territories; i++)
	{
		short configured_count = g_current_game->territory_count;

		if (configured_count == 0 || configured_count > i)
		{
			long ids[k_territory_maximum_markers];
			long count = marker_find_matching(0, 0.0f, _scenario_marker_territory, NONE, i,
				k_territory_maximum_markers, ids, 0.0f);

			if (count >= 1)
			{
				state->marker_indices[i] = (word)ids[0];
				point3f center;
				territory_marker_position_copy(&center, &scenario->marker_entries[ids[0]].position);
				state->radii[i] = k_territory_minimum_radius;
				state->depths_below_center[i] = k_territory_minimum_depth_below;
				state->heights_above_center[i] = k_territory_minimum_height_above;
				for (long j = 1; j < count; j++)
				{
					point3f marker_position;
					territory_marker_position_copy(&marker_position, &scenario->marker_entries[ids[j]].position);
					territory_marker_extents_include(state, i, &center, &marker_position);
				}
			}
		}
	}
}

/* Sends the Territories opening announcement to the player whose machine just became ready.
   The individual field assignments match the original's code. */
// @retail 0x2bf480
void c_territories_game_engine::on_player_ready(long player_index)
{
	s_event event;

	event.type = _game_event_group_territories;
	event.subtype = _territories_event_start;
	event.cause_player_index = NONE;
	event.cause_team = NONE;
	event.effect_player_index = NONE;
	event.effect_team = NONE;
	event.display_count = 0;  // No count in the opening message.
	event.recipient_player_index = player_index;  // Address it only to the newly ready player.
	event.territory_index = NONE;  // No territory selected.
	game_engine_event_send_inline(&event);
}

/* Track each player's territory. Outside all territories, a player with a unit loses up to three ticks
   of progress per update. Without a unit, the player forgets the previous territory and loses all
   progress only if still assigned to a territory.
   Reentering the previous territory alone keeps the remaining progress.
   In overlaps, the last match wins and both timers reset each tick. */
// @retail 0x2bfc40
void territories_update_players()
{
	s_player_iterator iterator;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		s_territories_state *state = g_territories_game_state;
		long player_slot = iterator.datum_index & k_record_pool_index_mask;

		if (iterator.player->unit_index != NONE)
		{
			point3f position;
			bool inside = false;

			// Test the player's unit against each active territory cylinder.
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
						if ((char)state->player_progress[player_slot].current_territory != i)
						{
							state->player_progress[player_slot].current_territory = (byte)i;
							if ((char)state->player_progress[player_slot].previous_territory != i)
							{
								state->player_progress[player_slot].neutralization_ticks = 0;
								state->player_progress[player_slot].capture_ticks = 0;
								state->player_progress[player_slot].hud_progress = 0;
							}
							state->player_progress[player_slot].previous_territory = k_territory_none;
							territory_mark_globals_changed(1 << (player_slot + k_territory_player_update_bit_base));
						}
					}
				}
			}

			// Outside every territory, record the last one occupied and decay progress.
			if (!inside)
			{
				long remaining_ticks;

				if (state->player_progress[player_slot].current_territory != k_territory_none)
				{
					state->player_progress[player_slot].previous_territory = state->player_progress[player_slot].current_territory;
					state->player_progress[player_slot].current_territory = k_territory_none;
					territory_mark_globals_changed(1 << (player_slot + k_territory_player_update_bit_base));
				}

				if (state->player_progress[player_slot].neutralization_ticks > 0)
				{
					remaining_ticks =
						MAX(state->player_progress[player_slot].neutralization_ticks - k_territory_decay_ticks, 0);
					state->player_progress[player_slot].capture_ticks = 0;
					state->player_progress[player_slot].neutralization_ticks = (short)remaining_ticks;
					state->player_progress[player_slot].hud_progress =
						(byte)((short)remaining_ticks * k_territory_hud_progress_max /
						(short)state->neutralization_ticks);
					territory_mark_globals_changed(1 << (player_slot + k_territory_player_update_bit_base));
				}
				else if (state->player_progress[player_slot].capture_ticks > 0)
				{
					remaining_ticks =
						MAX(state->player_progress[player_slot].capture_ticks - k_territory_decay_ticks, 0);
					state->player_progress[player_slot].neutralization_ticks = 0;
					state->player_progress[player_slot].capture_ticks = (short)remaining_ticks;
					state->player_progress[player_slot].hud_progress =
						(byte)((short)remaining_ticks * k_territory_hud_progress_max / (short)state->capture_ticks);
					territory_mark_globals_changed(1 << (player_slot + k_territory_player_update_bit_base));
				}
			}
		}
		else
		{
			// Forget the last territory. Clear the timers only if the player was still inside one.
			state->player_progress[player_slot].previous_territory = k_territory_none;
			if (state->player_progress[player_slot].current_territory != k_territory_none)
			{
				state->player_progress[player_slot].current_territory = k_territory_none;
				state->player_progress[player_slot].neutralization_ticks = 0;
				state->player_progress[player_slot].capture_ticks = 0;
				state->player_progress[player_slot].hud_progress = 0;
				territory_mark_globals_changed(1 << (player_slot + k_territory_player_update_bit_base));
			}
		}
	}
}

// Returns false for every weapon of the flag or bomb category (_weapon_objective_flag_or_bomb), so that nobody
// can carry off the flag of a territory. All other objects are allowed.
// @retail 0x2bfbe0
bool c_territories_game_engine::can_pick_up_objective(long player_index, long object_index)
{
	bool result = true;
	s_object_header_datum *header =
		&((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];

	if ((1 << header->type) & k_object_weapon_flag)
	{
		if (((s_weapon_definition *)g_tag_instances[header->object->definition_index &
			k_tag_index_mask].bytes)->objective_type ==
			_weapon_objective_flag_or_bomb)
		{
			result = false;
		}
	}
	return result;
}

// Return true if the usual player bonus rules grant the requested bonus.
// Who holds the territory flags makes no difference.
// @retail 0x2c02e0
bool c_territories_game_engine::player_has_bonus(long player_index, long bonus_type)
{
	return c_game_engine::player_has_bonus(player_index, bonus_type);
}

/* Copy the localized territory name, or an empty string if unavailable.
   The caller supplies room for k_localized_text_capacity UTF-16 code units. */
inline void scenario_get_string(long string_handle, word *buffer)
{
	long tag_index = g_scenario->territory_string_list_index;

	buffer[0] = 0;
	if (tag_index != NONE)
	{
		localized_text_copy(tag_index, string_handle, buffer);
	}
}

/* Replace #territory_name or a matching prefix with the scenario's name for territory 0 through 7.
   Return the characters written, or the space remaining if formatting fails.
   Return zero for any other token, an event without a territory or an empty name.
   The caller then copies as much of the original token as fits. */
// @retail 0x2c02f0
long c_territories_game_engine::get_event_token_text(long token_address, long token_length, long event_address,
	long destination_address, long remaining)
{
	s_event *event = (s_event *)event_address;
	word *destination = (word *)destination_address;
	long result = 0;
	word text[k_localized_text_capacity];

	// Capture and loss events carry the territory number in territory_index.
	if (!wcsncmp(L"#territory_name", (const wchar_t *)token_address, token_length) && event && event->territory_index != NONE)
	{
		long string_handle;

		switch (event->territory_index)
		{
		case 0:
			string_handle = _territory_name_0;
			break;
		case 1:
			string_handle = _territory_name_1;
			break;
		case 2:
			string_handle = _territory_name_2;
			break;
		case 3:
			string_handle = _territory_name_3;
			break;
		case 4:
			string_handle = _territory_name_4;
			break;
		case 5:
			string_handle = _territory_name_5;
			break;
		case 6:
			string_handle = _territory_name_6;
			break;
		case 7:
			string_handle = _territory_name_7;
			break;
		// For indices 8 through 14, the original leaves string_handle unset.
		PORT_ONLY(default: return 0;)
		}
		scenario_get_string(string_handle, text);
		result = unicode_string_format_get_length(destination, remaining, L"%s", text);
		if (result < 0)
		{
			result = remaining;
		}
	}
	return result;
}

// Initializes the replicated state with all eight holder slots set to NONE.
// @retail 0x2c0410
void c_territories_game_engine::initialize_mode_state(long state_size, s_match_state_update *mode_update)
{
	s_territories_state_update *update = (s_territories_state_update *)mode_update;

	memset(update, 0, sizeof(s_territories_state_update));
	// Every byte of a vacant holder slot is set, giving the player index NONE.
	memset(update->holder_slots, 0xff, sizeof(update->holder_slots));
	((c_game_engine_interface *)this)->initialize_shared_state(mode_update);
}

/* Copy requested changes into the update and return their mask through flags.
   Bit 5 sends all eight holder slots if a marked territory's holder changes.
   Bits 6 through 21 each select one player's territory and HUD progress. */
// @retail 0x2c0450
void c_territories_game_engine::build_mode_update(dword *flags, long state_size, long update_address)
{
	s_territories_state_update *update = (s_territories_state_update *)update_address;
	long result = 0;
	dword shared_mask = *flags & k_match_update_mask;

	if (shared_mask)
		((c_game_engine_interface *)this)->build_shared_update(shared_mask, (dword *)&result, (s_match_state_update *)update_address);
	s_territories_state *state = g_territories_game_state;

	// The host sends the holder's slot (the low 16 bits of the player index) or NONE.
	// Clients restore the upper bits from local records. An empty slot means unclaimed.
	if (*flags & k_territory_holders_update_flag)
	{
		bool changed = false;

		for (long i = 0; i < (short)state->territory_count; i++)
		{
			if ((short)state->marker_indices[i] != NONE)
			{
				long holder_slot = state->holder_indices[i] == NONE ? NONE :
					state->holder_indices[i] & k_record_pool_index_mask;

				if (update->holder_slots[i] != holder_slot)
				{
					update->holder_slots[i] = holder_slot;
					changed = true;
				}
			}
		}
		if (changed)
			result |= k_territory_holders_update_flag;
		else
			result &= ~k_territory_holders_update_flag;
	}

	// Each player's territory and progress travel together.
	for (long j = 0; j < k_variant_player_limit; j++)
	{
		dword bit = 1 << (j + k_territory_player_update_bit_base);

		if (*flags & bit)
		{
			if (update->current_territory[j] != state->player_progress[j].current_territory ||
				update->hud_progress[j] != state->player_progress[j].hud_progress)
			{
				update->current_territory[j] = state->player_progress[j].current_territory;
				update->hud_progress[j] = state->player_progress[j].hud_progress;
				result |= bit;
			}
		}
	}
	*flags = result;
}

// Places a flag with the holder's colors and emblem at the territory marker.
// Returns the flag's object index or NONE if the marker is missing or creation fails.
// The territory number identifies this flag in the list of objectives.
// Team games use the team color followed by the holder's first color.
// A team of NONE makes both white. Individual games use the holder's colors.
// Both flag operations pass the appearance bytes in s_player_datum as an s_player_appearance
// so the color lookup can read the four palette indices.
// @retail 0x2c0980
long territory_create_item(long player_index, long territory)
{
	long result = NONE;

	if ((short)g_territories_game_state->marker_indices[territory] != NONE)
	{
		s_object_placement_data placement;

		object_placement_set_defaults(&placement, engine_object_definition(_engine_object_flag), NONE, 0);
		territory_marker_position_copy(&placement.position,
			&g_scenario->marker_entries[(short)g_territories_game_state->marker_indices[territory]].position);
		s_player_datum *player = player_get_unchecked(player_index);
		placement.tint_mask |= k_all_tint_colors_mask;
		game_engine_get_player_colors((s_player_appearance const *)player->appearance, player->team,
			placement.tint_colors);
		placement.emblem_settings = player->emblem.value;
		result = object_new_from_placement(&placement);
		if (result != NONE)
		{
			simulation_object_create_entities(result);
			game_engine_register_objective(result, (short)territory);
		}
	}
	return result;
}

// Apply the territory holder's colors to the flag.
// Keep the current colors until the territory has a holder with a valid player record.
// @retail 0x2c0b70
void territory_update_item_colors(long object_index)
{
	s_weapon_firing_view *item = (s_weapon_firing_view *)OBJECT_DATUM_AT(object_index);
	long territory = item->objective_index;
	color3f colors[k_appearance_colors];

	if (territory >= 0 && territory < (short)g_territories_game_state->territory_count)
	{
		long holder = g_territories_game_state->holder_indices[territory];

		if (holder != NONE)
		{
			s_player_datum *player = (s_player_datum *)record_pool_lookup(g_player_records, holder);

			if (player)
			{
				game_engine_get_player_colors((s_player_appearance const *)player->appearance, player->team, colors);
				object_choose_tint_colors(object_index, k_all_tint_colors_mask, colors);
			}
		}
	}
}

// Changes the holder, removes the old flag and tries to place one for the new holder.
// A silent change skips statistics and announcements but still requests a client update.
// @retail 0x2c0740
void territory_set_holder(long holder, long territory, bool silent)
{
	long previous = g_territories_game_state->holder_indices[territory];

	if (previous != holder)
	{
		// Remove the old flag even for a silent change of control.
		g_territories_game_state->holder_indices[territory] = holder;
		territory_mark_holders_changed();
		territory_drop_flag(territory);

		// Only players who still have a record can receive credit.
		if (!silent)
		{
			if (previous != NONE && record_pool_lookup(g_player_records, previous))
			{
				game_results_add_player_counter(previous, game_engine_is_team_game(), _game_statistic_territories_lost, 1);
			}
			if (holder != NONE && record_pool_lookup(g_player_records, holder))
			{
				game_results_add_player_counter(holder, game_engine_is_team_game(), _game_statistic_territories_taken, 1);
			}
		}

		// Neutral ground has no flag.
		if (holder != NONE)
		{
			territory_create_item(holder, territory);
		}

		// Announce any loss before a capture. Both events name the territory.
		if (!silent)
		{
			s_event event;

			if (previous != NONE && record_pool_lookup(g_player_records, previous))
			{
				game_engine_event_initialize_inline(&event, _game_event_group_territories,
					game_engine_is_team_game() ? _territories_event_team_lost : _territories_event_lost);
				event.cause_player_index = holder;
				event.effect_player_index = previous;
				if (game_engine_is_team_game())
				{
					if (holder != NONE)
					{
						event.cause_team = player_get_unchecked(holder)->team;
					}
					event.effect_team = player_get_unchecked(previous)->team;
				}
				event.territory_index = (short)territory;
				game_engine_event_send(&event);
			}
			if (holder != NONE)
			{
				game_engine_event_initialize_inline(&event, _game_event_group_territories,
					game_engine_is_team_game() ? _territories_event_team_captured : _territories_event_captured);
				event.cause_player_index = holder;
				if (game_engine_is_team_game())
				{
					event.cause_team = player_get_unchecked(holder)->team;
				}
				event.territory_index = (short)territory;
				game_engine_event_send_inline(&event);
			}
		}
	}
}

// At each whole second on the game clock during an active round, award each player one point
// per marked territory held. A winning point can stop later awards in the same tick.
// @retail 0x2c0a90
void territories_update_scores()
{
	bool on_whole_second = g_game_time_globals->game_time % g_game_time_globals->ticks_per_second == 0;

	if (g_game_engine_table[g_multiplayer_match_state->engine_index] &&
		g_multiplayer_match_state->round_state == _match_round_active &&
		(g_current_game->simulation_mode == _simulation_distributed_client ||
			g_multiplayer_match_state->requested_round_state == _match_round_active) && on_whole_second)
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

// Advances either capture or neutralization by one tick and clears progress on the other.
PRIVATE inline void advance_territory_counter(short *inactive_timer, short *active_timer)
{
	*inactive_timer = 0;
	++*active_timer;
}

// Read through the global each time to match the original's reloads across calls.
#define TERRITORY_PROGRESS(slot) (g_territories_game_state->player_progress[(slot)])

// Advance each occupant's capture timer on neutral ground. On held ground, only enemies advance
// their neutralization timers, and only while the holder is away. A holder inside the territory
// clears enemy progress. Change control as soon as a timer finishes. After all players act,
// clear the progress of everyone still inside a territory that changed hands.
// @retail 0x2bff80
void territories_update_holders()
{
	dword changed_territories = 0;
	s_player_iterator iterator;

	// Update neutralization of enemy-held territories and capture of neutral territories.
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	bool has_player = player_iterator_next((long *)&iterator);
	while (has_player)
	{
		long player_slot = iterator.datum_index & k_record_pool_index_mask;
		long territory = (char)TERRITORY_PROGRESS(player_slot).current_territory;

		if (territory != NONE && iterator.player->unit_index != NONE)
		{
			long holder = g_territories_game_state->holder_indices[territory];

			if (holder != NONE)
			{
				// Only the slot selects a progress timer. The upper bits identify the player record.
				holder &= k_record_pool_index_mask;
				if (holder != player_slot)
				{
					short team = iterator.player->team;
					short holder_team = ((s_player_datum *)g_player_records->data)[holder].team;
					c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
					if (engine)
					{
						bool opposing = engine->teams_are_hostile(holder_team, team);
						if (opposing)
						{
							// A defending holder cancels the challenger's progress.
							if ((char)TERRITORY_PROGRESS(holder).current_territory == territory)
							{
								TERRITORY_PROGRESS(player_slot).neutralization_ticks = 0;
								TERRITORY_PROGRESS(player_slot).capture_ticks = 0;
								TERRITORY_PROGRESS(player_slot).hud_progress = 0;
								game_engine_globals_mark_changed(1 << (player_slot + k_territory_player_update_bit_base));
							}
							else
							{
								advance_territory_counter(&TERRITORY_PROGRESS(player_slot).capture_ticks,
									&TERRITORY_PROGRESS(player_slot).neutralization_ticks);
								if (TERRITORY_PROGRESS(player_slot).neutralization_ticks <
									(short)g_territories_game_state->neutralization_ticks)
								{
									TERRITORY_PROGRESS(player_slot).hud_progress =
										(byte)(TERRITORY_PROGRESS(player_slot).neutralization_ticks * k_territory_hud_progress_max /
										(short)g_territories_game_state->neutralization_ticks);
									game_engine_globals_mark_changed(1 << (player_slot + k_territory_player_update_bit_base));
								}
								else
								{
									territory_set_holder(NONE, territory, false);
									changed_territories |= 1 << territory;
								}
							}
						}
					}
				}
			}
			else
			{
				// Neutral territories advance each occupant's own capture timer.
				advance_territory_counter(&TERRITORY_PROGRESS(player_slot).neutralization_ticks,
					&TERRITORY_PROGRESS(player_slot).capture_ticks);
				if (TERRITORY_PROGRESS(player_slot).capture_ticks < (short)g_territories_game_state->capture_ticks)
				{
					TERRITORY_PROGRESS(player_slot).hud_progress =
						(byte)(TERRITORY_PROGRESS(player_slot).capture_ticks * k_territory_hud_progress_max /
						(short)g_territories_game_state->capture_ticks);
					territory_mark_globals_changed(1 << (player_slot + k_territory_player_update_bit_base));
				}
				else
				{
					territory_set_holder(iterator.datum_index, territory, false);
					changed_territories |= 1 << territory;
				}
			}
		}
		has_player = player_iterator_next((long *)&iterator);
	}

	// Clear progress for every occupant in territories that changed hands.
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		long player_slot = iterator.datum_index & k_record_pool_index_mask;
		long territory = (char)TERRITORY_PROGRESS(player_slot).current_territory;

		if (territory != NONE && iterator.player->unit_index != NONE && (changed_territories & (1 << territory)))
		{
			TERRITORY_PROGRESS(player_slot).capture_ticks = 0;
			TERRITORY_PROGRESS(player_slot).neutralization_ticks = 0;
			TERRITORY_PROGRESS(player_slot).hud_progress = 0;
			territory_mark_globals_changed(1 << (player_slot + k_territory_player_update_bit_base));
		}
	}
}

#undef TERRITORY_PROGRESS

// Update territory occupancy, control and scores each tick except on distributed
// clients or during the finish countdown. Release territories with missing or
// departed holders before deciding captures and scores.
// @retail 0x2c0230
void c_territories_game_engine::update()
{
	if (g_current_game->simulation_mode != _simulation_distributed_client && !g_current_game->finish_countdown_started)
	{
		territories_update_players();
		for (long i = 0; i < (short)g_territories_game_state->territory_count; i++)
		{
			s_territories_state *state = g_territories_game_state;

			if ((short)state->marker_indices[i] != NONE && state->holder_indices[i] != NONE)
			{
				s_player_datum *player = (s_player_datum *)record_pool_lookup(g_player_records, state->holder_indices[i]);

				if (!player)
				{
					territory_set_holder(NONE, i, false);
				}
				else if (player->flags & k_player_has_left_flag)
				{
					territory_set_holder(NONE, i, false);
				}
			}
		}
		territories_update_holders();
		territories_update_scores();
	}
}

// Add two spawn influences at the center of a valid hill.
// Each is an entry in the spawn settings table, with its own radii and weight for scoring spawn points.
// The game adds type 8 before type 7. With one slot left in the list, only type 8 fits.
// @retail 0x2bdb00
void c_hill_game_engine::add_spawn_influences(long player_index, long list_pointer)
{
	long count = g_hill_game_state->polygon.count;

	if (count >= k_hill_minimum_markers && !(count & 1))
	{
		point3f const *point = &g_hill_game_state->polygon.center;

		spawn_influence_add_by_type(_spawn_hill_added_first, point, (s_spawn_influence_list *)list_pointer);
		spawn_influence_add_by_type(_spawn_hill_added_second, point, (s_spawn_influence_list *)list_pointer);
	}
}

// Apply the current holder's colors to a newly registered flag.
// Leave the colors unchanged if the territory has no holder with a valid player record.
// @retail 0x2c0400
void c_territories_game_engine::on_objective_registered(long object_index)
{
	territory_update_item_colors(object_index);
}

// Choose the territory marker color for this view.
// Use gray without a viewing player or a valid holder record. Otherwise use the holder's
// team color in team games and the local marker color in individual games.
// @retail 0x2bf8d0
void territory_marker_color(long player_index, long territory, s_color_bits *color)
{
	if (player_index != NONE && g_territories_game_state->holder_indices[territory] != NONE &&
		record_pool_lookup(g_player_records, g_territories_game_state->holder_indices[territory]))
	{
		long holder = g_territories_game_state->holder_indices[territory];

		if (game_engine_is_team_game())
		{
			game_engine_get_team_color(player_get_unchecked(holder)->team, &color->rgb);
		}
		else
		{
			*color = *player_get_marker_color(g_render_view_storage.view_context.local_user);
		}
	}
	else
	{
		color->rgb = *g_color_rgb_gray;
	}
}

// Draw territory markers and, if the viewer has a unit, friendly players' markers.
// @retail 0x2bf960
void c_territories_game_engine::draw_player_hud(long local_user)
{
	long player_index = NONE;
	if (local_user != NONE)
		player_index = g_local_player_assignments->players_by_user[local_user];
	s_territories_state *state = g_territories_game_state;

	// Raise the icon for a valid holder even if the flag is missing.
	for (long i = 0; i < (short)state->territory_count; ++i)
	{
		if ((short)state->marker_indices[i] != NONE)
		{
			s_color_bits color;
			territory_marker_color(player_index, i, &color);
			s_hud_marker hud_marker;
			s_marker_entry const &marker = g_scenario->marker_entries[(short)state->marker_indices[i]];
			hud_marker.never_fades = 0;
			hud_marker.has_border = 0;
			hud_marker.label_index = k_hud_marker_label_index;
			hud_marker.position = marker.position;
			long holder = state->holder_indices[i];
			hud_marker.base_height = k_territory_claimed_marker_height;
			hud_marker.maximum_lift = k_marker_default_maximum_lift;
			hud_marker.screen_height_offset = 0.0f;
			hud_marker.ignored_object_index = NONE;
			if (!datum_get_inlined(g_player_records, holder))
				hud_marker.base_height = 0.0f;
			hud_marker.alpha = 1.0f;
			hud_marker.fill_fraction = 1.0f;
			hud_marker.icon_count = 1;
			hud_marker.icons[0].kind = _hud_marker_icon_territory;
			hud_marker.icons[0].primary_color = color;
			hud_marker.icons[0].secondary_color = color;
			hud_marker.icons[0].timer_fraction = 1.0f;
			hud_marker.icons[0].player_index = NONE;
			hud_marker.primary_color = color;
			hud_marker.secondary_color = color;
			hud_marker_draw(&hud_marker);
			state = g_territories_game_state;
		}
	}

	// Skip the viewer and anyone the engine considers hostile.
	if (player_index != NONE)
	{
		s_player_datum *player = player_get_unchecked(player_index);
		if (player->unit_index != NONE)
		{
			s_player_iterator iterator;
			iterator.data = g_player_records;
			iterator.index = NONE;
			iterator.datum_index = NONE;
			while (player_iterator_next((long *)&iterator))
			{
				long other = iterator.datum_index;
				if (other != player_index)
				{
					short own_team = player->team;
					short other_team = iterator.player->team;
					c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
					bool is_hostile = false;
					if (engine)
						is_hostile = engine->teams_are_hostile(other_team, own_team);
					if (!is_hostile)
					{
						s_hud_marker hud_marker;
						if (player_marker_build(other, &hud_marker))
							hud_marker_draw(&hud_marker);
					}
				}
			}
		}
	}
}

// Returns the local player record for the host's slot, or null for an invalid or free slot.
// The caller combines the record's identifier with the slot to rebuild the local player index.
static inline byte *territory_player_from_slot(s_record_pool *players, long slot)
{
	byte *result = 0;

	if (slot != NONE && slot >= 0 && slot < players->high_water_index)
	{
		byte *player = players->data + players->size * slot;

		if (((s_player_datum *)player)->identifier != 0)
		{
			result = player;
		}
	}
	return result;
}

// Apply a client update and return true if the shared update succeeds or none is requested.
// Restore holder indices before coloring flags. Missing records leave territories
// unclaimed. Update each selected player's territory and HUD progress, leaving timers alone.
// @retail 0x2c05f0
bool c_territories_game_engine::apply_mode_update(dword mask, long state_size, long update_address)
{
	s_territories_state_update *update = (s_territories_state_update *)update_address;
	dword base_mask = mask & k_match_update_mask;
	bool result = true;

	if (base_mask)
	{
		result = ((c_game_engine_interface *)this)->apply_shared_update(base_mask, (s_match_state_update *)update_address) != 0;
	}
	s_territories_state *state = g_territories_game_state;

	// Restore the full indices before refreshing the flags already on the map.
	if (mask & k_territory_holders_update_flag)
	{
		for (long i = 0; i < (short)g_territories_game_state->territory_count; i++)
		{
			if ((short)state->marker_indices[i] != NONE)
			{
				long slot = update->holder_slots[i];
				byte *player = territory_player_from_slot(g_player_records, slot);
				long holder = NONE;

				if (player)
				{
					holder = data_datum_index(g_player_records, slot);
				}
				state->holder_indices[i] = holder;
				s_game_engine_object_entry *entry = game_engine_find_objective_entry((short)i);
				if (entry && entry->object_index != NONE)
				{
					territory_update_item_colors(entry->object_index);
				}
			}
		}
	}

	// Each player's territory and progress travel together.
	for (long j = 0; j < k_variant_player_limit; j++)
	{
		if (mask & (1 << (j + k_territory_player_update_bit_base)))
		{
			state->player_progress[j].current_territory = update->current_territory[j];
			state->player_progress[j].hud_progress = update->hud_progress[j];
		}
	}
	return result;
}

// Draw the transparent layers of the hill ring.
// These layers use the same drawing callback as the other passes of the hill material.
// @retail 0x2be650
void __stdcall hill_on_ring_draw(void *submission)
{
	material_draw_transparent_layers(submission, render_queue_fill_surface_record, hill_on_ring_pass);
}

// Queue the hill ring's material passes. The render queue sorts transparency by the depth of the hill center.
// @retail 0x2be670
void hill_queue_ring(s_hill_polygon *hill)
{
	s_multiplayer_globals *definition =
		(s_multiplayer_globals *)g_tag_instances[g_globals_tag->multiplayer_globals_tag_index & k_tag_index_mask].bytes;
	s_multiplayer_globals_data *runtime = definition->data;
	s_map_item_constants *constants = runtime->constants;

	// The hill and Assault bomb sites share the ring material in the multiplayer globals.
	render_queue_add_surface(_render_queue_view, constants->ring_material_index, NONE, k_hill_ring_screen_size,
		(t_record_fill)render_queue_fill_surface_record, (dword)hill_on_ring_pass,
		hill_on_ring_draw, (void *)NONE, &hill->center);
}

// Score hill occupants at whole seconds on their team or individual timers.
// Uncontested scoring freezes team timers on an empty or contested hill.
// Individual timers keep running during a contest.
// @retail 0x2beee0
void hill_update_scores()
{
	long players = 0;
	long teams = 0;
	s_player_iterator iterator;

	// Build masks of hill occupants with units and their teams.
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next_with_unit((long *)&iterator))
	{
		if (iterator.player->ticks_in_hill)
		{
			players |= 1 << (byte)iterator.datum_index;
			if (hill_is_team_game() && iterator.player->team != NONE)
				teams |= 1 << (byte)iterator.player->team;
		}
	}

	// Uncontested scoring requires exactly one bit set. The AND clears the lowest set bit.
	if (g_current_game->engine_flags & k_hill_uncontested_scoring_flag)
	{
		if (hill_is_team_game())
		{
			if (!teams || ((teams - 1) & teams))
				return;
		}
		else if (!players || ((players - 1) & players))
			return;
	}
	if (!game_engine_is_round_active())
		return;
	if (hill_is_team_game())
	{
		// Advance each occupying team's timer and reset absent teams.
		for (long i = 0; i < k_variant_team_limit; ++i)
		{
			if (teams & (1 << i))
				++g_hill_game_state->team_timers[i];
			else
				g_hill_game_state->team_timers[i] = 0;
		}

		// Try to score each occupant at whole seconds on the team's timer.
		for (long team = 0; team < k_variant_team_limit; ++team)
		{
			long last_selected_player = NONE;
			if ((teams & (1 << team)) &&
				g_hill_game_state->team_timers[team] % g_game_time_globals->ticks_per_second == 0)
			{
				s_player_iterator members;
				members.data = g_player_records;
				members.index = NONE;
				members.datum_index = NONE;
				while (player_iterator_next_with_unit((long *)&members))
				{
					if (members.player->team == team && members.player->ticks_in_hill)
					{
						bool award = true;
						// For a single award, the highest hill timer wins. The higher slot breaks a tie.
						if (!(g_current_game->engine_flags & k_hill_team_all_occupants_score_flag))
						{
							iterator.data = g_player_records;
							iterator.index = NONE;
							iterator.datum_index = NONE;
							while (player_iterator_next_with_unit((long *)&iterator))
							{
								if (iterator.datum_index != members.datum_index &&
									iterator.player->team == members.player->team &&
									iterator.player->ticks_in_hill &&
									(iterator.player->ticks_in_hill > members.player->ticks_in_hill ||
									(iterator.player->ticks_in_hill == members.player->ticks_in_hill &&
									 (members.datum_index & k_hill_player_slot_mask) <
									 (iterator.datum_index & k_hill_player_slot_mask))))
									award = false;
							}
						}
						if (award)
						{
							long score = game_engine_get_player_score(members.datum_index);
							game_engine_add_player_score(1, members.datum_index);
							long updated = game_engine_get_player_score(members.datum_index);
							last_selected_player = members.datum_index;
							if (score != updated)
								player_announce_points_to_win(members.datum_index, updated);
						}
					}
				}
				// Only the last player selected for a point on each team restarts at one tick.
				if (last_selected_player != NONE)
					player_get_unchecked(last_selected_player)->ticks_in_hill = 1;
			}
		}
	}
	else
	{
		// Try to score each occupant at whole seconds on their own timer.
		s_player_iterator members;
		members.data = g_player_records;
		members.index = NONE;
		members.datum_index = NONE;
		while (player_iterator_next_with_unit((long *)&members))
		{
			if (members.player->ticks_in_hill &&
				members.player->ticks_in_hill % g_game_time_globals->ticks_per_second == 0)
			{
				long score = game_engine_get_player_score(members.datum_index);
				game_results_record_objective_holder(members.datum_index, _result_objective_hill, NONE);
				game_engine_add_player_score(1, members.datum_index);
				long updated = game_engine_get_player_score(members.datum_index);
				if (score != updated)
					player_announce_points_to_win(members.datum_index, updated);
			}
		}
	}
}

// Draws the hill boundary in the viewer's hill color for one material pass.
// The band's fixed height is independent of the scoring volume.
// @retail 0x2be5d0
void __stdcall hill_on_ring_pass(long tag_index, long render_context, long group, long stage,
	long pass, long surface_context, void *sort_record)
{
	s_hill_polygon *hill = &g_hill_game_state->polygon;
	if (hill->count >= k_hill_minimum_markers && !(hill->count & 1))
	{
		long player_index = NONE;
		s_color_bits color;
		if (g_render_view_storage.view_context.local_user != NONE)
			player_index = g_local_player_assignments->players_by_user[g_render_view_storage.view_context.local_user];
		hill_color(player_index, &color);
		// The ring takes red, green and blue in the x, y and z fields of a point.
		hill_ring_draw(tag_index, group, stage, pass, sort_record, hill->vertices, k_hill_polygon_vertex_count,
			&hill->center, hill->radius, hill->perimeter, (point3f *)&color.rgb, k_hill_ring_height);
	}
}
