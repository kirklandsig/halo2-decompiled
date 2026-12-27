/* Set up the game shared by the campaign tests. Stand in for functions that need a level,
   a physics world or a screen, and record what the game's own functions do.
   Start at game_begin for the players and units and at tick for one update.
   main runs the campaign_test supplied by each test file. */

#include "game.h"
#include "game_loop.h"
#include "object_deletion.h"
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

static s_object_common_datum *unit_at(long number) { return (s_object_common_datum *)&units[number]; }

/* Advance to the next occupied slot. Return true if there is a record there.
   The tests supply this iterator because they do not link src/data_iterator.cpp. */
__attribute__((used)) bool data_datum_iterator_next(s_data_datum_iterator *iterator)
{
	iterator->index = record_pool_get_next_used_index(iterator->data, iterator->index + 1);
	iterator->datum = iterator->index == NONE ? NULL : iterator->data->data + iterator->index * iterator->data->size;
	iterator->datum_index = iterator->index == NONE ? NONE : HANDLE(iterator->index);
	return iterator->datum != NULL;
}

s_object *object_try_get(long index, dword kinds)
{
	bool machine = (index & 0xffff) == MACHINE;
	if (index == NONE || (kinds == k_object_biped_flag && machine) || (kinds == k_object_vehicle_flag && !machine))
		return NULL;
	return (s_object *)&units[index & 0xffff];
}

s_object *object_get(long index) { return object_try_get(index, k_object_unit_mask); }
long object_get_root(long index)
{
	while (unit_at(index & 0xffff)->parent_index != NONE)
		index = unit_at(index & 0xffff)->parent_index;
	return index;
}
void object_request_deletion(long index) { deleted = index; }
void object_make_active(long) {}
void object_make_inactive(long) {}
bool object_root_is_in_clusters(long) { return false; }
void object_refresh_cluster_record(long) {}

void object_hide_or_show(long index, bool hide)
{
	dword &flags = unit_at(index & 0xffff)->object_flags;
	flags = hide ? flags | 1 : flags & ~1;
}

void player_set_unit(long player_index, long index)
{
	s_player_datum *player = PLAYER_DATUM_AT(player_index);
	if (player->unit_index != NONE)
		units[player->unit_index & 0xffff].controlling_player = NONE;
	player->unit_index = index;
	if (index != NONE)
		units[index & 0xffff].controlling_player = player_index;
}

/* Record which players try to spawn a new unit. The test level has no unit types or starting places,
   so only a player with a kept unit can get one back. */
static s_tag_header_globals no_bodies;
s_tag_header_globals *g_globals_tag = &no_bodies;
long player_choose_spawn_location(long player_index, long, bool, bool)
{
	spawn_tried |= 1 << (player_index & 0xffff);
	return NONE;
}

/* ---- room to stand ---- */

static vector3f up = { 0.0f, 0.0f, 1.0f }, zero;
vector3f *g_real_math_up3d = &up, *g_real_math_zero_vector3d = &zero;

bool __stdcall object_move_to_clear_spot(long index, long, point3f const *position, point3f *, real, real, bool)
{
	long unit = 1 << (index & 0xffff);
	attempts++;
	if (blocked & (1 << (long)position->x) || refused & unit)
		return false;
	moved |= unit;
	moved_to = position->x;
	unit_at(index & 0xffff)->bounds_center.x = position->x;
	return true;
}

bool object_get_platform_velocity(long, vector3f *, bool) { return false; }

/* The biped radius and vehicle bounds are zero, so every offset leads to the vehicle centre. */
static byte machine_definition[0x300];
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
bool game_is_cooperative() { return players_state()->player_count > 1; }
bool game_allows_cooperative_respawn() { return !legendary; }
bool simulation_machine_is_ready(s_machine_address const *) { return true; }
bool biped_is_airborne(long index) { return airborne >> (index & 0xffff) & 1; }

/* ---- script object lists, with the pool sizes from src/object_list_storage.cpp ---- */

static s_record_pool list_heads, list_references;
s_record_pool *g_object_list_headers = &list_heads, *g_object_list_references = &list_references;
enum { k_lists = 48, k_references = 128, k_record_bytes = 12, k_bits_per_word = 32 };
static byte head_records[k_lists * k_record_bytes], reference_records[k_references * k_record_bytes];
static dword heads_used[(k_lists + k_bits_per_word - 1) / k_bits_per_word];
static dword references_used[(k_references + k_bits_per_word - 1) / k_bits_per_word];

static void object_pool_begin(s_record_pool *pool, byte *data, dword *bitmap, long count)
{
	memset(pool, 0, sizeof(*pool));
	memset(data, 0, count * k_record_bytes);
	memset(bitmap, 0, (count + k_bits_per_word - 1) / k_bits_per_word * sizeof(*bitmap));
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
	if (turn)
		turned |= 1 << (unit & 0xffff);
	if (move && units[unit & 0xffff].controlling_player != NONE)
		player_teleport_biped(units[unit & 0xffff].controlling_player, NONE, &position);
}

void script_places(long number, short flag)
{
	arguments[0].long_integer = HANDLE(number);
	arguments[1].bits = flag;
	script_calls(g_hs_place_at_flag_builtin);
}

real place_of(long number) { return unit_at(number)->bounds_center.x; }

long object_list_from_players();

long script_player(long place)
{
	long reference, unit = script_list_head_object(object_list_from_players(), &reference);
	while (place-- > 0 && unit != NONE)
		unit = object_list_advance_reference(&reference);
	return unit == NONE ? -1 : unit & 0xffff;
}

/* ---- a game ---- */

static void game_begin(long state, long players, long without_unit)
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
	game.game_type = state;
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

	/* Give each player a biped at x = the player's number. The last slot holds the vehicle. */
	for (long i = 0; i <= MOST_PLAYERS; i++)
	{
		s_object_header_datum *header = (s_object_header_datum *)headers + i;
		header->object = unit_at(i);
		header->type = i == MACHINE ? _object_kind_vehicle : _object_kind_biped;
		unit_at(i)->bounds_center.x = (real)i;
		unit_at(i)->parent_index = NONE;
		unit_at(i)->first_child_index = NONE;
		units[i].parent_seat_index = NONE;
		memset(units[i].weapon_object_indices, NONE, sizeof(units[i].weapon_object_indices));
		units[i].controlling_player = i < players && i != without_unit ? HANDLE(i) : NONE;
	}
	for (long i = 0; i < players; i++)
	{
		s_player_datum *player = PLAYER(i);
		player->identifier = HANDLE(0) >> 16;
		player->flags_word = 1;
		player->unit_index = i == without_unit ? NONE : HANDLE(i);
		player->previous_unit_index = NONE;
		player->user_index = NONE;
		player->kept_unit_index = NONE;
	}

	object_pool_begin(&list_heads, head_records, heads_used, k_lists);
	object_pool_begin(&list_references, reference_records, references_used, k_references);
	machine_tag.bytes = machine_definition;
}

void campaign_begin(long players, long without_unit) { game_begin(_game_state_campaign, players, without_unit); }
void multiplayer_begin(long players) { game_begin(_game_state_multiplayer, players, NONE); }

s_players_globals *players_state() { return (s_players_globals *)player_globals; }
bool everybody_has_fallen() { return ((s_game_players_view *)player_globals)->every_player_is_dead; }
bool somebody_has_fallen() { return ((s_game_players_view *)player_globals)->any_player_dead; }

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
		who |= (unit_at(i)->object_flags & 1) << i;
	return who;
}

void ride(long number, bool on)
{
	unit_at(number)->parent_index = on ? HANDLE(MACHINE) : NONE;
	units[number].parent_seat_index = on ? 0 : NONE;
}

void __stdcall players_update_spawns_and_actions(byte const *input);

void tick()
{
	static s_simulation_tick_controls nobody_plays;
	players_update_spawns_and_actions((byte const *)&nobody_plays);
}

bool unit_request_by_type(long unit, long type)
{
	check(unit != NONE, "a request to a unit that is not there");
	if (unit != NONE && type == _unit_request_vehicle_exit_immediate)
		ride(unit & 0xffff, false);
	return true;
}

void object_detach_by_type(long unit) { ride(unit & 0xffff, false); }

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
