/* Set up the game shared by the campaign tests. Stand in for functions that need a level,
   a physics world or a screen, and record what the game's own functions do.
   Start at game_begin for the players and units and at tick for one update.
   main runs the campaign_test supplied by each test file. */

#include "game.h"
#include "game_engine_shared_rules.h"
#include "game_loop.h"
#include "object_deletion.h"
#include "object_tag_definitions.h"
#include "player_interaction.h"
#include "simulation_view_records.h"
#include "unit_request_dispatch.h"

extern "C" int __cdecl printf(char const *format, ...);
extern "C" int __cdecl fflush(void *file);

long setting = 4;
extern "C" long __cdecl port_campaign_players(void) { return setting; }

static int failed;

void check(bool right, char const *what, long asked, long players)
{
	if (right)
		return;
	failed++;
	printf("FAIL: %s (setting %ld, %ld players)\n", what, asked, players);
	fflush(0);
}

/* ---- the players' records and the units ---- */

s_vehicle_record units[MOST_PLAYERS + 1];
long blocked, refused, airborne, attempts, deleted, spawn_tried, moved, turned;
real moved_to;
bool scene, enemy_near, legendary;

static byte headers[(MOST_PLAYERS + 1) * sizeof(s_object_header_datum)], records[MOST_PLAYERS * sizeof(s_player_datum)];
static dword records_used[1];
static byte player_globals[sizeof(s_players_globals)];
s_local_player_assignments *g_local_player_assignments = (s_local_player_assignments *)player_globals;
s_record_pool *g_player_records, *g_object_headers;
s_current_game *g_current_game;
s_loaded_scenario *g_scenario;
short g_scenario_loaded_structure;

/* Advance to the next occupied slot. Return true if there is a record there.
   The tests supply this iterator because they do not link src/base/data_iterator.cpp. */
__attribute__((used)) bool data_datum_iterator_next(s_data_datum_iterator *iterator)
{
	iterator->index = record_pool_get_next_used_index(iterator->data, iterator->index + 1);
	iterator->datum = iterator->index == NONE ? NULL : iterator->data->data + iterator->index * iterator->data->size;
	iterator->datum_index = iterator->index == NONE ? NONE : HANDLE(iterator->index);
	return iterator->datum != NULL;
}

s_object *object_try_get(long index, dword kinds)
{
	long slot = slot_of(index);
	bool machine = slot == MACHINE;
	if (index == NONE || (kinds == k_object_biped_flag && machine) || (kinds == k_object_vehicle_flag && !machine))
		return NULL;
	return (s_object *)&units[slot];
}

s_object *object_get(long index) { return object_try_get(index, k_object_unit_mask); }
long object_get_root(long index)
{
	for (;;)
	{
		long parent = units[slot_of(index)].parent_index;
		if (parent == NONE)
			return index;
		index = parent;
	}
}
void object_request_deletion(long index) { deleted = index; }
void object_make_active(long) {}
void object_make_inactive(long) {}
bool object_root_is_in_clusters(long) { return false; }
void object_refresh_cluster_record(long) {}

enum { k_hidden_mask = 1 << _object_hidden_bit };

void object_hide_or_show(long index, bool hide)
{
	dword &flags = units[slot_of(index)].object_flags;
	flags = hide ? flags | k_hidden_mask : flags & ~k_hidden_mask;
}

void player_set_unit(long player_index, long index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	if (player->unit_index != NONE)
		units[slot_of(player->unit_index)].controlling_player = NONE;
	player->unit_index = index;
	if (index != NONE)
		units[slot_of(index)].controlling_player = player_index;
}

/* Record which players try to spawn a new unit. The test level has no unit types or starting places,
   so only a player with a kept unit can get one back. */
static s_tag_header_globals no_bodies;
s_tag_header_globals *g_globals_tag = &no_bodies;
long player_choose_spawn_location(long player_index, long, bool, bool)
{
	spawn_tried |= 1 << slot_of(player_index);
	return NONE;
}

/* ---- room to stand ---- */

static vector3f up = { 0.0f, 0.0f, 1.0f }, zero;
vector3f *g_real_math_up3d = &up, *g_real_math_zero_vector3d = &zero;

bool __stdcall object_move_to_clear_spot(long index, long, point3f const *position, point3f *, real, real, bool)
{
	long slot = slot_of(index);
	long unit = 1 << slot;
	attempts++;
	if (blocked & (1 << (long)position->x) || refused & unit)
		return false;
	moved |= unit;
	moved_to = position->x;
	units[slot].bounds_center.x = position->x;
	return true;
}

bool object_get_platform_velocity(long, vector3f *, bool) { return false; }

/* The biped radius and vehicle bounds are zero, so every offset leads to the vehicle centre. */
static byte machine_definition[sizeof(s_biped_definition)];
static s_tag_instance machine_tag;
s_tag_instance *g_tag_instances = &machine_tag;
static s_random_globals random_globals;
s_random_globals *g_random_seeds = &random_globals;
vector3f g_random_unit_vector_table[k_random_unit_vector_count];
real vector3f_normalize_get_length(vector3f *) { return 1.0f; }

void matrix4x3_from_position_and_axes(transform4x3f *frame, point3f const *position, vector3f const *, vector3f const *)
{
	memset(frame, 0, sizeof(*frame));
	frame->position = *position;
}

/* ---- time, scenes, and what holds a respawn up ---- */

static s_game_time_globals game_time;
s_game_time_globals *g_game_time_globals = &game_time;
bool cutscene_is_playing() { return scene; }
bool __stdcall units_find_attacking_or_dying(long *) { return false; }
bool ai_is_respawn_blocked() { return enemy_near; }
bool game_has_coop_players() { return players_state()->player_count > 1; }
bool game_allows_cooperative_respawn() { return !legendary; }
bool simulation_machine_is_ready(s_machine_address const *) { return true; }
bool biped_is_airborne(long index) { return airborne >> slot_of(index) & 1; }

/* ---- script object lists, with the pool sizes from src/scripts/object_list_storage.cpp ---- */

static s_record_pool list_heads, list_references;
s_record_pool *g_object_list_headers = &list_heads, *g_object_list_references = &list_references;
enum { k_lists = 48, k_references = 128, k_record_bytes = 12 };

/* Count the bitmap words needed for one bit per record, including a partial last word. */
static constexpr long bitmap_word_count(long count)
{
	return (count + k_record_pool_bit_mask) >> k_record_pool_word_shift;
}
static_assert(bitmap_word_count(0) == 0 && bitmap_word_count(32) == 1 && bitmap_word_count(33) == 2,
	"only a nonempty group of 32 records needs a bitmap word");

static byte head_records[k_lists * k_record_bytes], reference_records[k_references * k_record_bytes];
static dword heads_used[bitmap_word_count(k_lists)];
static dword references_used[bitmap_word_count(k_references)];

static void object_pool_begin(s_record_pool *pool, byte *data, dword *bitmap, long count)
{
	memset(pool, 0, sizeof(*pool));
	memset(data, 0, count * k_record_bytes);
	memset(bitmap, 0, bitmap_word_count(count) * sizeof(*bitmap));
	pool->maximum_count = count;
	pool->size = k_record_bytes;
	pool->valid = true;
	pool->next_salt = 1;
	pool->data = data;
	pool->bitmap = bitmap;
}

/* ---- script calls ---- */

extern real const g_player_look_pitch_threshold = 0;
script_value arguments[4];
s_hs_builtin_signature *g_hs_functions_table[1];
script_value *__stdcall hs_evaluate_frame_collect_parameters(long, short, short const *, bool) { return arguments; }
void hs_thread_return_value(long, long) {}

void script_calls(s_hs_builtin_signature const &function)
{
	g_hs_functions_table[0] = (s_hs_builtin_signature *)&function;
	function.evaluate(0, 0, false);
}

void __stdcall hs_object_apply_cutscene_flag(long unit, short flag, bool move, bool turn)
{
	if (unit == NONE || flag == NONE)
		return;
	point3f position = { (real)flag, 0.0f, 0.0f };
	long slot = slot_of(unit);
	if (turn)
		turned |= 1 << slot;
	if (move && units[slot].controlling_player != NONE)
		player_teleport_biped(units[slot].controlling_player, NONE, &position);
}

void script_places(long number, short flag)
{
	arguments[0].long_integer = HANDLE(number);
	arguments[1].bits = flag;
	script_calls(g_hs_place_at_flag_builtin);
}

/* Send the first player to flag 8 and deny the third player room to follow.
   Leave the refusal in place until the test allows a retry. */
void deny_third_player_room_to_follow()
{
	refused = 1 << 2;
	script_places(0, 8);
}

real place_of(long number) { return units[number].bounds_center.x; }

long object_list_from_players();

long script_player(long place)
{
	long reference, unit = object_list_begin_walk(object_list_from_players(), &reference);
	while (place-- > 0 && unit != NONE)
		unit = object_list_advance_reference(&reference);
	return unit == NONE ? -1 : slot_of(unit);
}

/* ---- a game ---- */

static void game_begin(long game_mode, long players, long without_unit)
{
	static s_record_pool pool, objects;
	static s_current_game game;
	static s_loaded_scenario scenario;

	memset(records, 0, sizeof(records));
	memset(player_globals, 0, sizeof(player_globals));
	memset(units, 0, sizeof(units));
	players_state()->player_count = players;
	players_state()->reserved_unit_index = NONE;
	players_state()->bsp_switch_player_index = NONE;
	blocked = refused = airborne = attempts = spawn_tried = moved = turned = 0;
	moved_to = -1.0f;
	deleted = NONE;
	scene = enemy_near = legendary = false;
	memset(&game, 0, sizeof(game));
	game.game_mode = game_mode;
	g_current_game = &game;
	g_scenario = &scenario;
	game_time.ticks_per_second = TEST_TICKS_PER_SECOND;

	pool.maximum_count = MOST_PLAYERS;
	pool.size = sizeof(s_player_datum);
	pool.high_water_index = pool.actual_count = players;
	pool.data = records;
	pool.bitmap = records_used;
	records_used[0] = (1 << players) - 1;
	g_player_records = &pool;
	objects.data = headers;
	g_object_headers = &objects;

	/* Put a biped at x = N in each player slot N and the vehicle in the last slot.
	   Each player controls the matching biped except the player named by without_unit. */
	for (long i = 0; i <= MOST_PLAYERS; i++)
	{
		s_object_header_datum *header = (s_object_header_datum *)headers + i;
		header->object = &units[i];
		header->type = i == MACHINE ? _object_kind_vehicle : _object_kind_biped;
		units[i].bounds_center.x = (real)i;
		units[i].parent_index = NONE;
		units[i].first_child_index = NONE;
		units[i].parent_seat_index = NONE;
		memset(units[i].weapon_object_indices, NONE, sizeof(units[i].weapon_object_indices));
		units[i].controlling_player = NONE;
	}
	for (long i = 0; i < players; i++)
	{
		s_player_datum *player = PLAYER(i);
		player->identifier = k_test_handle_salt;
		player->flags_word = k_player_connected_flag;
		player->unit_index = NONE;
		player->previous_unit_index = NONE;
		player->user_index = NONE;
		player->kept_unit_index = NONE;
		if (i != without_unit)
			player_set_unit(HANDLE(i), HANDLE(i));
	}

	object_pool_begin(&list_heads, head_records, heads_used, k_lists);
	object_pool_begin(&list_references, reference_records, references_used, k_references);
	machine_tag.bytes = machine_definition;
}

void campaign_begin(long players, long without_unit) { game_begin(_game_mode_campaign_level, players, without_unit); }
void multiplayer_begin(long players) { game_begin(_game_mode_multiplayer, players, NONE); }

s_players_globals *players_state() { return (s_players_globals *)player_globals; }
bool everybody_has_fallen() { return players_state()->every_player_is_dead; }
bool somebody_has_fallen() { return players_state()->any_player_dead; }

void falls(long number)
{
	player_set_unit(HANDLE(number), NONE);
	players_update_dead_flags();
}

long players_without_unit()
{
	long who = 0;
	for (long i = 0; i < players_state()->player_count; ++i)
		if (PLAYER(i)->unit_index == NONE)
			who |= 1 << i;
	return who;
}

long hidden_units()
{
	long who = 0;
	for (long i = 0; i < MOST_PLAYERS; ++i)
		if (units[i].object_flags & k_hidden_mask)
			who |= 1 << i;
	return who;
}

void ride(long number, bool on)
{
	units[number].parent_index = on ? HANDLE(MACHINE) : NONE;
	units[number].parent_seat_index = on ? 0 : NONE;
}

void tick()
{
	static s_simulation_tick_controls nobody_plays;
	players_update_spawns_and_actions((byte const *)&nobody_plays);
}

bool unit_request_by_type(long unit, long type)
{
	check(unit != NONE, "a request to a unit that is not there");
	if (unit != NONE && type == _unit_request_vehicle_exit_immediate)
		ride(slot_of(unit), false);
	return true;
}

void object_detach_by_type(long unit) { ride(slot_of(unit), false); }

void wait_seconds(long seconds)
{
	for (long i = 0; i < seconds * TEST_TICKS_PER_SECOND; ++i)
		tick();
}

extern "C" int __cdecl main()
{
	campaign_test();
	return failed != 0;
}
