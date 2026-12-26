/* port: runs one copy of a full house system link game and writes what it
   sees for full_house_compare.py. The copies can share a network or run in
   separate networks, each with its own split-screen players.

   A copy starts, runs its frames and signs in as the system link game test's do
   (system_link_game_test_run.h and the headers beside it). Here each copy
   signs in PORT_TEST_LOCAL controllers (1 to 4) with a profile each, except
   in scene 4, which signs in only the first. The first signs in before the
   copy looks for the session and the others in the lobby, where their players
   would press START (the game's main menu takes one signed-in player and no
   more, c_main_menu_screen::on_loaded 0x230b32). Each player has
   a gamepad that walks, jumps, shoots and throws grenades, so players die and
   come back.

   PORT_TEST_SCENE says who leaves, and when. It is by the call that the quit
   of the pause menu (mp_pause_game_quit_confirmed 0x232c9e) and of the lobby
   (session_lobby_begin_leave 0x199e3c) make:

     0  nobody: the game goes on to its own end (PORT_TEST_TIME_LIMIT
        seconds per round, the variant's own limit without it), and the
        host takes everybody back to the lobby
     1  the last client leaves in the middle of the game, waits at its main
        menu, joins the game again and is in it at its end
     2  the host leaves in the middle of the game: the session makes one of
        the others its host, and that one ends the game
     3  the host leaves in the lobby: the new host starts the game, and
        ends it
     4  no game: for PORT_TEST_MAP_SECONDS seconds each client joins the
        host's lobby and leaves it, again and again, and says how many
        joins held, how long they took and what the others ended with (2
        is a join that held), with PORT_TEST_REST milliseconds between
        two tries. At least one join must hold: how many a bad network
        costs is what the scene measures
     5  as 1, but the last client does not leave: its PC goes to sleep.
        The script stops the program and takes its network away once it
        has written NAME-tired, and goes on with both after a while. It
        looks at what became of its game, leaves what is left of it, and
        joins again

   With PORT_TEST_VOICE 1 the test expects the first player of every copy
   to have the scripted headset. The players with headsets talk
   (full_house_test_voice.h) in the lobby each in turn and then all at once,
   and in the map one at a time, or two with four or more talkers.

   PORT_TEST_VARIANT is the kind of game, 0 (slayer) to 6. The others are
   about more than the fighting: full_house_test_objective.h says how the
   copies play them and what each writes down. In a game of teams the talkers
   of every second turn in the map hold the white button: while alive they
   reach their living teammates, however far. PORT_TEST_VARIANT2 and so on are the kinds of
   the games that follow the first (and_another), and PORT_TEST_PRESET
   takes one of the ready-made variants of the kind (choose_the_variant).

   PORT_TEST_SWITCH, PORT_TEST_BOARD, PORT_TEST_DRIVE, PORT_TEST_HITS and
   PORT_TEST_MUTE at 1 add what full_house_test_world.h, _board.h, _drive.h,
   _hits.h and _mute.h tell of. Muting also requires voice and more than one
   local player. The mouse settings of port/window
   give a copy what _mouse.h does. In every game a
   copy writes down who jumps on its screen (_jumps.h).

   With PORT_TEST_SLOW this copy sleeps so many milliseconds each frame
   of play_the_house, as on a PC that is slow at drawing.

   After the frames in the map each copy writes where it had every player
   (DIR/NAME-samples: the count, a word with bits for the players of this
   copy, three words more, then the samples: the game time, the wall clock,
   a word with bits for the players with a unit, a word unused, and 16
   places). After the game each copy still in the session writes what its
   results screen shows (DIR/NAME-results, a line of text for each player):
   the script compares them.

   Usage: full_house_test host|client DIR MAP_ID PATH (a client has the map
   too: it may lead later). The settings are the game test's PORT_TEST_MEMBERS,
   _CLIENT, _MAP_SECONDS and _TIME_LIMIT and the ones above. PATH can be
   "tables", the first map of the game's own level tables, or
   "tables/NAME,NAME": a map for each game, and the list goes round. */

#ifdef PORT_ONLINE_NATIVE

#include "system_link_game_test_run.h"
#include "system_link_game_test_walk.h"
#include "system_link_game_test_actions.h"
#include "system_link_game_test_places.h"
#include "system_link_game_test_seats.h"
#include "system_link_game_test_fire.h"
#include "system_link_game_test_seat_entry.h"
#include "system_link_game_test_voice.h"
#include "system_link_game_test_mute.h"
#include "system_link_game_test_voice_map.h"

void session_lobby_leave_both(bool close);
void session_lobby_begin_leave(long controller);
long session_party_machine_count(void);
void player_slot_sign_out(long index);
byte *session_search_menu_get_description(long index);

/* what the results screen shows (postgame_statistics_build_rows 0x232d77 makes
   it as the game ends; the record it comes from goes when the main menu's map
   loads) */
#include "postgame_statistics_storage.h"
#include "game_variant_presets.h"
#include "session_lobby.h"	/* what the lobby's line says: e_lobby_status */
extern long g_postgame_player_count;	/* the players on it */
extern long g_postgame_team_count;	/* and the teams */
extern long g_postgame_statistics_game_type;	/* the game's type */

enum
{
	PLAYERS = 16,
	HOUSE_SAMPLES = 6000,	/* one in three frames: ten minutes */
	WHOLE_GAME = 900000,	/* the longest play of a game that has to end by itself */
	SECOND_PLAY = 32000,	/* after somebody left or came back: room for three turns of talk that a copy sees whole */

	/* PORT_TEST_SCENE, as told above */
	SCENE_WHOLE = 0,
	SCENE_CLIENT_LEAVES = 1,
	SCENE_HOST_LEAVES = 2,
	SCENE_LOBBY = 3,
	SCENE_JOINS = 4,
	SCENE_SLEEPS = 5
};

struct s_house_sample
{
	long game_time;
	unsigned int clock;
	long unit_mask;
	long unused;
	real position[PLAYERS][3];
};

static struct
{
	long count;
	long own_mask;
	long unused[3];
	s_house_sample samples[HOUSE_SAMPLES];
} house;

static long scene;
static long locals = 1;
static long house_frames;		/* of all plays: every third is a sample */
static long house_play_frames;		/* the frames of this play */
static long frame_sleep_milliseconds;		/* PORT_TEST_SLOW: milliseconds to sleep each frame of play_the_house, as on a PC that draws slowly */
static real house_path[PLAYERS];	/* how far each player went here, in steps of less than 2 */
static real house_last[PLAYERS][3];
static long house_seen[PLAYERS];	/* the frames it had a unit */
static long house_units[PLAYERS];	/* how many units it had, one after another */
static long house_unit[PLAYERS];
static long house_most;			/* the most players with a unit in one frame */

/* the number of this game, from 1: others can follow the first (and_another) */
static long house_game = 1;

/* the name of a copy's file about this game: a later one's ends with its number.
   The next call replaces the name */
static const char *house_file(const char *what)
{
	static char name[64];
	sprintf(name, house_game > 1 ? "%.40s-%ld" : "%.40s", client_file(what), house_game);
	return name;
}

/* whether this copy is the session's host now */
static bool leads(void)
{
	c_network_game_session *s = session();
	return s && s->state == _network_session_state_hosting;
}

/* the controllers from first to last - 1 sign in, each with a new profile */
static void sign_in_controllers(long first, long last)
{
	static s_player_profile profiles[4];
	printf("%sstep: sign-in: a new profile for controllers %ld to %ld\n", who, first, last - 1);
	for (long i = first; i < last; i++)
	{
		player_profile_initialize(&profiles[i], 0);
		player_slot_set_profile(i, (s_player_profile_settings *)&profiles[i], NONE);
	}
	long users = 0;
	for (long i = 0; i < 4; i++)
	{
		XUID xuid;
		users += network_session_interface_get_user_xuid(i, &xuid);
	}
	check(users == last, "every controller so far has a local user");
}

static void wait_for_files(const char *directory, const char *what, long from, long to, unsigned int limit);

static bool drive_asked;		/* PORT_TEST_DRIVE (full_house_test_drive.h) */

/* a time kept as "since then": never 0, which says there is none, and never
   ahead of the clock, or the time since would be endless */
static unsigned int marked(unsigned int now)
{
	return (now - 1) | 1;
}

#include "full_house_test_mouse.h"
#include "full_house_test_objective.h"
#include "full_house_test_world.h"
#include "full_house_test_board.h"
#include "full_house_test_jumps.h"
#include "full_house_test_hits.h"
#include "full_house_test_drive.h"
#include "full_house_test_voice.h"
#include "full_house_test_mute.h"
#include "full_house_test_voice_map.h"

/* what each gamepad does: runs in turns of two seconds, turning, and from
   ten seconds on jumps, shoots and throws, every one at another time. The
   X button stays up unless an action calls for it: a dead player's would ask for the betrayal boot */
static void house_pads(unsigned int now)
{
	long machine = who[1] == 'h' ? 0 : port_link_test_setting_number("PORT_TEST_CLIENT", 1);
	for (long i = 0; i < locals; i++)
	{
		unsigned int t = now + (unsigned int)(machine * 4 + i) * 1700;
		s_pad_state pad;
		memset(&pad, 0, sizeof(pad));
		host_stick(1000 + t, &pad);
		pad.right_x = (t / 3000) % 2 ? 9000 : -7000;
		if (now >= 10000)
		{
			unsigned int c = t % 8000;
			if (c < 300)
				pad.analog[0] = 255;			/* a jump */
			if (c >= 1000 && c < 4000)
				pad.analog[7] = 255;			/* fire */
			if (c >= 5000 && c < 5300)
				pad.analog[6] = 255;			/* a grenade */
			if (c >= 6000 && c < 6300)
				pad.analog[1] = 255;			/* a blow */
		}
		objective_pad(i, now, &pad);
		switch_pad(i, &pad);
		board_pad(i, &pad);
		drive_pad(i, &pad);
		hits_pad(i, &pad);
		if (i == 0 && house_radio_down)
			pad.analog[5] = 255;				/* white */
		port_gamepad_set_state((int)i, pad.buttons, pad.analog, pad.left_x, pad.left_y, pad.right_x, pad.right_y);
	}
}

static void house_pads_still(void)
{
	unsigned char none[8] = {0, 0, 0, 0, 0, 0, 0, 0};
	for (long i = 0; i < locals; i++)
		port_gamepad_set_state((int)i, 0, none, 0, 0, 0, 0);
}

/* a frame of the play: how far each player went, and in every third frame where all are */
static void house_sample(void)
{
	bool keep = house_frames++ % 3 == 0 && house.count < HOUSE_SAMPLES;
	s_house_sample *sample = &house.samples[keep ? house.count : 0];
	long mask = 0, count = 0;
	real places[PLAYERS][3];
	memset(places, 0, sizeof(places));
	for (long i = 0; i < PLAYERS; i++)
	{
		if (!player_unit_position(i, places[i]))
			continue;
		mask |= 1 << i;
		count++;
		long unit = player_unit(i, NULL);
		if (house_seen[i]++ && unit == house_unit[i])
		{
			real d = separation(places[i], house_last[i]);
			if (d < 2.0f)
				house_path[i] += d;
		}
		else
			house_units[i]++;
		house_unit[i] = unit;
		memcpy(house_last[i], places[i], sizeof(places[i]));
	}
	if (count > house_most)
		house_most = count;
	if (g_local_player_assignments)
		for (long i = 0; i < 4; i++)
			if (g_local_player_assignments->entries[i] != NONE)
				house.own_mask |= 1 << (g_local_player_assignments->entries[i] & 15);
	if (!keep)
		return;
	sample->game_time = g_game_time_globals ? g_game_time_globals->game_time : NONE;
	sample->clock = port_link_test_shared_milliseconds();
	sample->unit_mask = mask;
	memcpy(sample->position, places, sizeof(places));
	house.count++;
}

#include "full_house_test_meet.h"

/* frames until the map is loaded and the game is on */
static bool into_the_map(unsigned int limit)
{
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < limit && !(g_session_lifecycle_state.state == _session_manager_state_in_game && map_is_loaded()))
	{
		frame();
		pace();
		objective_take_teams();
	}
	bool there = g_session_lifecycle_state.state == _session_manager_state_in_game && map_is_loaded();
	printf("%sinto the map: %s after %u ms\n", who, there ? "there" : "not there", port_link_test_milliseconds() - start);
	check(there, "the map is loaded and the session is in the game");
	for (long i = 0; there && i < locals; i++)
		port_gamepad_connect((int)i);
	return there;
}

/* plays for so many milliseconds, or until the game is over by itself */
static void play_the_house(unsigned int milliseconds)
{
	unsigned int start = port_link_test_milliseconds(), shown = start, longest = 0;
	long ticks = g_game_time_globals ? g_game_time_globals->game_time : 0;
	house_play_from = start;
	while (port_link_test_milliseconds() - start < milliseconds && g_session_lifecycle_state.state == _session_manager_state_in_game)
	{
		unsigned int before = port_link_test_milliseconds();
		mouse_frame();
		house_pads(before - start);
		frame();
		house_sample();
		world_frame();
		switch_frame();
		board_frame();
		drive_frame();
		jumps_frame();
		hits_frame();
		if (objective_looks())
			objective_frame();
		house_voice_frame();
		house_play_frames++;
		if (frame_sleep_milliseconds)
			port_link_test_sleep((int)frame_sleep_milliseconds);
		if (port_link_test_milliseconds() - before > longest)
			longest = port_link_test_milliseconds() - before;
		pace();
		if (port_link_test_milliseconds() - shown >= 10000)
		{
			shown = port_link_test_milliseconds();
			c_network_game_session *s = session();
			printf("%splaying for %u s: members %ld, players %ld, with a unit at once %ld at most, game time %ld\n", who,
				(shown - start) / 1000, s ? s->member_count : -1L, s ? s->player_count : -1L, house_most,
				g_game_time_globals ? g_game_time_globals->game_time : -1L);
			if (objective_time_is_up())
				objective_says_what_holds();
			fflush(NULL);
		}
	}
	house_pads_still();
	unsigned int took = port_link_test_milliseconds() - start;
	printf("%splayed for %u ms: %ld ticks of the game in %ld frames, the longest %u ms; owner state %ld\n", who, took,
		(g_game_time_globals ? g_game_time_globals->game_time : 0) - ticks, house_play_frames, longest, g_session_lifecycle_state.state);
	house_play_frames = 0;
	fflush(NULL);
}

/* a new play begins: what this copy wrote down of the last one goes */
static void forget_the_walks(void)
{
	world_anew();
	jumps_anew();
	hits_anew();
	house.count = house.own_mask = 0;
	house_most = 0;
	memset(house_path, 0, sizeof(house_path));
	memset(house_seen, 0, sizeof(house_seen));
	memset(house_units, 0, sizeof(house_units));
}

static s_game_variant house_variant;	/* of this game (choose_the_variant) */

/* who had a unit here and how many went somewhere. Some of the ready-made
   variants let only so many live at once, the others wait (0x15d770) */
static void house_walks(const char *directory, long players)
{
	long there = 0, walked_ones = 0;
	printf("%sthe players here (units, how far on foot):", who);
	for (long i = 0; i < PLAYERS; i++)
		if (house_seen[i])
		{
			there++;
			walked_ones += house_path[i] > 1.0f;
			printf(" %ld%s: %ld, %.0f;", i, house.own_mask >> i & 1 ? " (own)" : "", house_units[i], house_path[i]);
		}
	printf(" %ld at once at most\n", house_most);
	long living = house_variant.living_player_limit > 0 && house_variant.living_player_limit < players ? house_variant.living_player_limit : players;
	check(there >= living && (living < players ? house_most == living : house_most >= players),
		"every player of the session has a unit here, all at once in some frame, or as many as the variant lets live");
	/* in a short game of duels one may stand and fire nearly all the time */
	bool duels = objective_kind == KIND_JUGGERNAUT || (objective_kind == KIND_SLAYER && objective_ready_made);
	check(walked_ones >= (living < players ? there : players) * (duels ? 3 : 4) / 4, duels ? "and three in four of them walk here" : "and every one of them walks here");
	char file[1024];
	path(file, directory, house_file("samples"));
	check(port_link_test_write(file, &house, (int)(sizeof(house) - sizeof(house.samples) + house.count * sizeof(house.samples[0]))) == 0,
		"this copy's samples are written");
	world_ends(directory);
	switch_ends();
	board_ends(directory);
	drive_ends();
	jumps_end(directory);
	hits_ends(directory);
	if (leads())
		tell(directory, house_file("leads"));
}

/* the results of the game as this copy's results screen shows them: a line
   for each player with its identifier, name, score, place, the four
   numbers of its row, its medals, and how often it killed each of the
   others in the rows' order; and one for each team of a game of teams */
static void write_results(const char *directory)
{
	static char text[0x4000];
	long count = g_postgame_player_count;
	int at = sprintf(text, "type %ld\n", g_postgame_statistics_game_type);
	for (long i = 0; i < count && i < PLAYERS; i++)
	{
		const s_postgame_player *row = &g_postgame_players[i];
		const unsigned char *identifier = (const unsigned char *)&row->id;
		at += sprintf(text + at, "player ");
		for (unsigned k = 0; k < sizeof(row->id); k++)
			at += sprintf(text + at, "%02x", identifier[k]);
		at += sprintf(text + at, " name ");
		for (int k = 0; k < 32 && row->name[k]; k++)
			text[at++] = row->name[k] > ' ' && row->name[k] < 127 ? (char)row->name[k] : '_';
		at += sprintf(text + at, " score ");
		for (int k = 0; k < 16 && row->score_text[k]; k++)
			text[at++] = row->score_text[k] > ' ' && row->score_text[k] < 127 ? (char)row->score_text[k] : '_';
		at += sprintf(text + at, " place %d numbers %ld %ld %ld %ld medals %ld %08lx against", row->standing, row->kills, row->times_killed,
			row->assisted_kills, row->self_kills, row->medal_count, (unsigned long)row->medals);
		for (long other = 0; other < count && other < PLAYERS; other++)
			at += sprintf(text + at, " %ld", row->kills_against_player[other]);
		text[at++] = '\n';
	}
	long wrong_team_scores = 0;
	for (long i = 0; objective_teams && i < g_postgame_team_count && i < PLAYERS; i++)
	{
		const s_postgame_team *row = &g_postgame_teams[i];
		at += sprintf(text + at, "team %d place %d score ", row->color_index, row->standing);
		long points = 0;
		bool plain = true;	/* and not a time, as some kinds show their points */
		for (int k = 0; k < 16 && row->score[k]; k++)
		{
			text[at++] = row->score[k] > ' ' && row->score[k] < 127 ? (char)row->score[k] : '_';
			plain = plain && row->score[k] >= '0' && row->score[k] <= '9';
			points = points * 10 + row->score[k] - '0';
		}
		text[at++] = '\n';
		if (plain && row->color_index >= 0 && row->color_index < 8 && objective_known[NOTE_TEAM_SCORE + row->color_index])
			wrong_team_scores += points != objective_rounds[row->color_index] + objective_was[NOTE_TEAM_SCORE + row->color_index];
	}
	printf("%sthe results: %ld player(s), %ld team(s)\n", who, count, objective_teams ? g_postgame_team_count : 0L);
	if (objective_teams)
	{
		check(g_postgame_team_count >= 2, "and both teams");
		check(wrong_team_scores == 0, "a team's row has the points the team had when the game was over, of all rounds");
	}
	check(count > 0, "this copy shows the game's results once the game is over");
	char file[1024];
	path(file, directory, house_file("results"));
	check(port_link_test_write(file, text, at) == 0, "and they are written");
}

long game_variant_get_file_type(long index);
void ui_game_variant_build_default(s_game_variant *variant, long type);
void game_variant_set_setting(long index, void *base, long value);
bool game_variant_validate_or_reset(s_game_variant *variant);

/* the variant of this game (house_game): the kind's own, or the ready-made
   one of its kind that PORT_TEST_PRESET (PORT_TEST_PRESET2 for the second
   game, ...) counts from 1, built from the settings tag as the main menu
   does for its list of saved ones (0x149f88). Every copy builds it: whether
   it is a game of teams is in it */
static void choose_the_variant(void)
{
	char name[32];
	sprintf(name, house_game > 1 ? "PORT_TEST_PRESET%ld" : "PORT_TEST_PRESET", house_game);
	long preset = port_link_test_setting_number(name, 0), count = 0;
	game_variant_initialize_defaults(&house_variant, objective_kind);
	objective_teams = objective_kind >= KIND_FLAG;
	objective_in_rounds = house_variant.round_limit > 0;
	objective_ready_made = preset > 0;
	sprintf(name, house_game > 1 ? "PORT_TEST_WAY%ld" : "PORT_TEST_WAY", house_game);
	hits_way = port_link_test_setting_number(name, 0);
	long weapon = hits_manner().weapon;
	if (hits_asked && weapon)
	{
		house_variant.primary_starting_weapon = (char)weapon;	/* as the menu's "starting weapon" sets it, */
		house_variant.secondary_starting_weapon = 1;		/* and none beside it */
	}
	if (preset <= 0)
		return;
	s_game_variant_settings *settings = game_variant_settings_table();
	bool built = false;
	for (long i = 0; settings && i < settings->preset_count; i++)
	{
		s_game_variant_preset *one = &settings->presets[i];
		if (one->defaults_index != objective_kind || ++count != preset)	/* its kinds are numbered as here */
			continue;
		ui_game_variant_build_default(&house_variant, game_variant_get_file_type(one->defaults_index));
		for (long k = 0; k < one->setting_count; k++)
			game_variant_set_setting(one->settings[k].setting_index, &house_variant, one->settings[k].value);
		built = game_variant_validate_or_reset(&house_variant) && (long)house_variant.engine_type == objective_engines[objective_kind];
		objective_teams = (house_variant.rule_flags & k_variant_teams_flag) != 0;
		printf("%sthe ready-made variant %ld: %s, %ld points to win, %ld s, rounds %ld;", who, preset, objective_teams ? "teams" : "no teams",
			(long)house_variant.score_limit, (long)house_variant.round_time_limit, (long)house_variant.round_limit);
		for (long k = 0; k < one->setting_count; k++)
			printf(" %ld=%ld", one->settings[k].setting_index, one->settings[k].value);
		printf("\n");
	}
	objective_in_rounds = house_variant.round_limit > 0;
	printf("%s%ld ready-made variants of this kind\n", who, count);
	check(built, "the ready-made variant is there, and needs no change");
}

static long house_maps_passed;	/* the maps of the list that no game was played on (one_lacks_the_map) */

/* of a list of maps with commas between them the one for this game; the
   list goes round. The next call replaces the name */
static const char *map_of_this_game(const char *names)
{
	static char name[64];
	long count = 1;
	for (const char *c = names; *c; c++)
		count += *c == ',';
	for (long k = (house_game - 1 + house_maps_passed) % count; k > 0; k--)
		names = strchr(names, ',') + 1;
	size_t length = 0;
	for (; names[length] && names[length] != ',' && length < sizeof(name) - 1; length++)
		name[length] = names[length];
	name[length] = 0;
	return name;
}

/* the leader's choice of the map, as the lobby sets it */
static bool choose_the_map(long map_id, const char *map_path)
{
	/* with a second team the lobby's screen stops the countdown for a map
	   that is not from the level tables, which hold how many teams it takes */
	if (strncmp(map_path, "tables", 6) == 0)
	{
		const char *name = map_path[6] ? map_of_this_game(map_path + 7) : NULL;
		map_id = name ? 0 : level_first_multiplayer_map();	/* the first */
		map_path = level_get_scenario_path(NONE, map_id);
		while (name && map_id < 4096 && !(map_path && strrchr(map_path, '\\') && strcmp(strrchr(map_path, '\\') + 1, name) == 0))
			map_path = level_get_scenario_path(NONE, ++map_id);
	}
	check(map_path != NULL, "the map has a path");
	return map_path && network_session_interface_set_map_selection(NONE, map_id, map_path);
}

/* the leader's map, variant and countdown, as the lobby sets them */
static bool start_the_game(long map_id, const char *map_path)
{
	step("the leader: the map, the variant and the countdown");
	bool ok = choose_the_map(map_id, map_path);
	s_game_variant &variant = house_variant;
	long limit = port_link_test_setting_number("PORT_TEST_TIME_LIMIT", -1);
	if (limit >= 0)
		variant.round_time_limit = limit;
	if (variant.round_limit >= 5)
		variant.round_limit = 2;	/* four rounds instead of playing to three or four wins: with rounds so short many are drawn */
	if (objective_kind != KIND_SLAYER && (scene != SCENE_WHOLE || house_talks))
		variant.score_limit = 0;	/* no score to win: three flags could end it before anybody leaves, or had their talk */
	printf("%sthe game's time limit: %ld s\n", who, (long)variant.round_time_limit);
	ok = network_session_interface_set_variant(&variant) && ok;
	frames(1000, NULL);
	if (objective_teams)
	{
		/* everybody picks a team before the countdown */
		objective_take_teams();
		frames(3000, NULL);
	}
	ok = network_session_interface_start_countdown(0, true, 5, 0) && ok;
	check(ok, "the session takes the map, the variant and the countdown");
	return ok;
}

long session_lobby_get_status(real *progress);
bool session_lobby_advance_countdown(long controller, long countdown, long minimum);
long network_session_interface_get_members_status(long *progress);

/* Checks that the lobby identifies whether this machine or another lacks the map
   and that A starts no countdown. With PORT_TEST_LACKS 1 the test expects the
   first map file to be missing from the last client's game folder. After three
   failed copy attempts (cache_copy_requests.cpp) the game reports the failure
   to the other machines. session_lobby_get_status (0x19a2ce) distinguishes the
   two cases. The test advances the map list so everyone plays on the next map. */
static void one_lacks_the_map(long map_id, const char *map_path, bool lacks)
{
	if (leads())
	{
		step("the leader picks a map that one machine lacks");
		check(choose_the_map(map_id, map_path), "the session takes the map");
	}
	unsigned int start = port_link_test_milliseconds(), longest = 0;
	long wanted = lacks ? _lobby_status_map_failed_here : _lobby_status_map_failed_elsewhere, status = NONE;
	while (port_link_test_milliseconds() - start < 60000 && status != wanted)
	{
		unsigned int before = port_link_test_milliseconds();
		frame();
		if (port_link_test_milliseconds() - before > longest)
			longest = port_link_test_milliseconds() - before;
		pace();
		status = session_lobby_get_status(NULL);
	}
	printf("%sthe lobby's status is %ld of %ld after %u ms, the members' %ld; the longest frame %u ms\n", who, status, wanted,
		port_link_test_milliseconds() - start, network_session_interface_get_members_status(NULL), longest);
	check(status == wanted, "the lobby says that a machine lacks the map, and whether it is this one");
	if (leads())
		check(!session_lobby_advance_countdown(0, 5, 0), "and A in the lobby starts no countdown");
	frames(5000, NULL);
	check(g_session_lifecycle_state.state == _session_manager_state_pre_game && session_lobby_get_status(NULL) == wanted, "everybody is still in the lobby, which says the same");
	if (leads())
		frames(3000, NULL);	/* the others look at the same map to the end of their time */
	house_maps_passed++;
}

/* the game's end: the leader asks for it, unless it is over by itself;
   then everybody goes back to the lobby together */
static void end_the_house(const char *directory, long members, long players, bool by_itself)
{
	if (by_itself)
		check(g_session_lifecycle_state.state != _session_manager_state_in_game, "the game ends by itself, at its time limit");
	else if (leads())
	{
		step("the leader ends the game");
		check(session_party_request_game_end(), "the leader ends the game as its pause menu does (session_party_request_game_end 0x19a1bd)");
	}
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < 90000 && !(g_session_lifecycle_state.state != _session_manager_state_in_game && menu_is_loaded()))
	{
		frame();
		/* a point may come after the play: the results have it */
		if (g_session_lifecycle_state.state == _session_manager_state_in_game && objective_looks())
			objective_frame();
		pace();
	}
	printf("%sthe game is over and the main menu's map loaded after %u ms; owner state %ld\n", who,
		port_link_test_milliseconds() - start, g_session_lifecycle_state.state);
	check(g_session_lifecycle_state.state != _session_manager_state_in_game && menu_is_loaded(), "the game is over and the main menu's map is loaded again");
	frames(5000, NULL);
	check(house_is(members, players), "the session still has its members and players after the game");
	write_results(directory);
	if (leads())
	{
		step("the leader: back to the lobby (session_party_return_to_lobby 0x19a942)");
		session_party_return_to_lobby();
	}
	start = port_link_test_milliseconds();
	while (g_session_lifecycle_state.state != _session_manager_state_pre_game && port_link_test_milliseconds() - start < 30000)
	{
		frame();
		pace();
	}
	check(g_session_lifecycle_state.state == _session_manager_state_pre_game, "the session is back in the lobby");
	check(house_is(members, players), "with its members and players");
}

/* the PC of this copy sleeps: the script holds the program and takes its
   network away once the file is there. Awake again, half a minute of
   frames shows what became of its game */
static void sleep_and_wake(const char *directory)
{
	step("the PC goes to sleep");
	house_pads_still();
	unsigned int start = port_link_test_milliseconds(), last_frame = start, longest = 0;
	tell(directory, client_file("tired"));
	while (longest < 2000 && port_link_test_milliseconds() - start < 60000)
	{
		frame();
		pace();
		unsigned int now = port_link_test_milliseconds();
		if (now - last_frame > longest)
			longest = now - last_frame;
		last_frame = now;
	}
	check(longest >= 2000, "the script put this copy to sleep");
	printf("%sslept for %u ms\n", who, longest);
	long state = -2, owner = -2, count = -2;
	start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < 30000)
	{
		c_network_game_session *s = session();
		if (!s || s->state != state || g_session_lifecycle_state.state != owner || s->member_count != count)
		{
			state = s ? s->state : -1;
			owner = g_session_lifecycle_state.state;
			count = s ? s->member_count : -1;
			printf("%s%u ms after waking: session state %ld (5 leads), members %ld, owner state %ld (3 in the game)\n", who,
				port_link_test_milliseconds() - start, state, count, owner);
			fflush(NULL);
		}
		frame();
		pace();
	}
}

/* waits until the machines from to to - 1 (the host is 0) have written
   their file of that name, or returns silently at the time limit */
static void wait_for_files(const char *directory, const char *what, long from, long to, unsigned int limit)
{
	unsigned int start = port_link_test_milliseconds();
	for (long k = from; k < to; k++)
	{
		char name[48];
		if (k == 0)
			sprintf(name, "host-%.24s", what);
		else if (k == 1)
			sprintf(name, "client-%.24s", what);
		else
			sprintf(name, "client%ld-%.24s", k, what);
		while (!file_there(directory, name) && port_link_test_milliseconds() - start < limit)
			frames(100, NULL);
	}
}

static void and_another(const char *directory, long members, long players, long map_id, const char *map_path);

/* how many are in the house */
struct s_house_size
{
	long members;
	long players;
};

/* the host makes the session and leaves its identifier for the others */
static void open_the_house(const char *directory)
{
	check(network_session_manager_host_system_link(), "a session is hosted (network_session_manager_host_system_link 0x591f0)");
	frames(1000, NULL);
	byte key[16];
	long key_index, local;
	char file[1024];
	path(file, directory, "hosting");
	check(network_session_get_key(session(), &house_id, key, &key_index, &local) &&
		port_link_test_write(file, &house_id, sizeof(house_id)) == 0, "the session has an identifier, and it is written");
}

/* a client waits for the host's word */
static void look_for_the_house(const char *directory)
{
	unsigned int start = port_link_test_milliseconds();
	char file[1024];
	path(file, directory, "hosting");
	while (!house_id_known && port_link_test_milliseconds() - start < 60000)
	{
		frames(100, NULL);
		house_id_known = port_link_test_read(file, &house_id, sizeof(house_id)) == sizeof(house_id);
	}
}

/* up to a minute for the other machines to come, and then every
   machine's guests; true when the lobby has everybody */
static bool fill_the_lobby(const char *directory, const s_house_size *size)
{
	unsigned int start = port_link_test_milliseconds();
	while (session()->member_count < size->members && port_link_test_milliseconds() - start < 60000)
		frames(100, NULL);
	if (locals > 1)
		sign_in_controllers(1, locals);
	bool full = house_is(size->members, size->players);
	check(full, "the lobby has every machine and every player");
	session_status("the lobby");
	tell(directory, client_file("in-lobby"));
	return full;
}

/* the host leaves, in the lobby or in the game; the others run frames until
   their session has another leader. False on the host, which is done */
static bool the_leader_leaves(bool hosting, s_house_size *size, const char *what)
{
	if (hosting)
	{
		check(leave_the_house(), "the host is out of the session and at its main menu");
		frames(5000, NULL);
		return false;
	}
	size->members--;
	size->players -= locals;
	unsigned int start = port_link_test_milliseconds();
	while (!(session()->member_count == size->members &&
		(session()->state == _network_session_state_hosting || session()->state == _network_session_state_established)) &&
		port_link_test_milliseconds() - start < 60000)
	{
		frame();
		pace();
	}
	printf("%sthe leader left the %s: noticed after %u ms, session state %ld (5 leads), owner state %ld\n", who, what,
		port_link_test_milliseconds() - start, session()->state, g_session_lifecycle_state.state);
	return true;
}

/* the member that leaves the game, or whose PC sleeps, and then joins it again;
   false when it does not get back in */
static bool leave_and_come_back(const char *directory, long machines)
{
	if (scene == SCENE_SLEEPS)
		sleep_and_wake(directory);
	check(leave_the_house(), "the member that left is out of the session and at its main menu");
	/* the leaver's last word can be lost on the way: the host then
	   keeps its channel for some seconds, and a join that comes
	   meanwhile fails */
	frames(15000, NULL);
	wait_for_files(directory, "one-less", 0, machines - 1, 60000);
	step("the member that left joins again");
	if (!join_the_house() || !into_the_map(60000))
		return false;
	if (locals > 1)
		sign_in_controllers(1, locals);
	tell(directory, "back");
	return true;
}

/* the others: they play on without it until it is back */
static void play_on_without_one(const char *directory, long members)
{
	long before = g_game_time_globals ? g_game_time_globals->game_time : 0;
	unsigned int start = port_link_test_milliseconds();
	while (session()->member_count != members - 1 && port_link_test_milliseconds() - start < 60000)
	{
		house_pads(port_link_test_milliseconds() - start);
		frame();
		pace();
	}
	printf("%sa member left: noticed after %u ms\n", who, port_link_test_milliseconds() - start);
	check(session()->member_count == members - 1 && g_session_lifecycle_state.state == _session_manager_state_in_game, "the game goes on without the member that left");
	tell(directory, client_file("one-less"));
	start = port_link_test_milliseconds();
	while (!file_there(directory, "back") && g_session_lifecycle_state.state == _session_manager_state_in_game && port_link_test_milliseconds() - start < 120000)
	{
		if (session()->member_count == members - 1 && port_link_test_milliseconds() - start > 2000)
			objective_stayed &= voice_get_player_mask();
		house_pads(port_link_test_milliseconds() - start);
		frame();
		if (objective_looks())
			objective_frame();
		pace();
	}
	check(g_game_time_globals && g_game_time_globals->game_time > before + 90, "the game's time goes on");
}

/* the game after somebody left or came back. stayed: this copy was in it all the
   time, and its players keep their points */
static void play_again(const char *directory, long players, bool stayed)
{
	forget_the_walks();
	objective_anew(stayed);
	play_the_house(SECOND_PLAY);
	house_voice_report();
	house_walks(directory, players);
	objective_ends(directory);
}

/* a copy's whole run, from its start-up to its end */
static void full_house(const char *directory, bool hosting, long map_id, const char *map_path)
{
	long client_number = hosting ? 0 : port_link_test_setting_number("PORT_TEST_CLIENT", 1);
	long machines = members_expected;
	s_house_size size = {machines, machines * locals};
	unsigned int seconds = (unsigned int)port_link_test_setting_number("PORT_TEST_MAP_SECONDS", 60);
	bool last = client_number == machines - 1, whole = scene == SCENE_WHOLE;

	/* to the main menu, and into the session */
	start_up();
	if (!main_menu_first())
		return;
	frames(300, NULL);
	sign_in_controllers(0, 1);
	frames(300, NULL);
	choose_the_variant();
	if (hosting)
		open_the_house(directory);
	else
		look_for_the_house(directory);
	if (scene == SCENE_JOINS)
	{
		if (hosting)
		{
			wait_for_files(directory, "done", 1, machines, seconds * 1000 + 60000);
			check(house_is(1, locals), "the host is alone in its session at the end");
			return;
		}
		join_again_and_again(seconds * 1000);
		tell(directory, client_file("done"));
		return;
	}
	if ((!hosting && !join_the_house()) || !fill_the_lobby(directory, &size))
		return;
	wait_for_files(directory, "in-lobby", 0, machines, 30000);
	house_voice_in_the_lobby(directory, hosting, machines);
	house_muting_in_the_lobby(directory, hosting);
	frames(3000, NULL);

	/* what happens in the lobby before the game */
	if (scene == SCENE_LOBBY)
	{
		if (!the_leader_leaves(hosting, &size, "lobby"))
			return;
		check(house_is(size.members, size.players), "the lobby goes on without the machine that left");
		frames(5000, NULL);
	}
	if (port_link_test_setting_number("PORT_TEST_LACKS", 0))
		one_lacks_the_map(map_id, map_path, last);

	/* the game: whole, or until somebody leaves */
	if (leads())
		start_the_game(map_id, map_path);
	if (!into_the_map(60000))
		return;
	forget_the_walks();
	play_the_house(whole ? WHOLE_GAME : seconds * 1000);
	house_voice_report();
	house_walks(directory, size.players);
	if (whole)
		objective_ends(directory);

	/* somebody leaves, and the others play on */
	if (scene == SCENE_CLIENT_LEAVES || scene == SCENE_SLEEPS)
	{
		if (!last)
			play_on_without_one(directory, size.members);
		else if (!leave_and_come_back(directory, machines))
			return;
		check(house_is(size.members, size.players), "the member that left is back with its players");
		play_again(directory, size.players, !last);
	}
	else if (scene == SCENE_HOST_LEAVES)
	{
		if (!the_leader_leaves(hosting, &size, "game"))
			return;
		check(house_is(size.members, size.players) && g_session_lifecycle_state.state == _session_manager_state_in_game, "the game goes on without the host that left");
		/* a client's world joins the new host's before its players have units */
		frames(8000, NULL);
		play_again(directory, size.players, true);
	}

	/* the end, the next games, and the leader goes last */
	if (!whole)
	{
		tell(directory, client_file("played"));
		wait_for_files(directory, "played", machines - size.members, machines, 60000);
	}
	end_the_house(directory, size.members, size.players, whole);
	if (whole)
		and_another(directory, size.members, size.players, map_id, map_path);
	tell(directory, client_file("done"));
	if (leads())
		wait_for_files(directory, "done", machines - size.members, machines, 60000);
}

/* the games after the first, of the kinds PORT_TEST_VARIANT2, PORT_TEST_VARIANT3
   and so on give, until one is not there. The same people, as they are back in
   the lobby; what one kind of game leaves behind, the next must not find */
static void and_another(const char *directory, long members, long players, long map_id, const char *map_path)
{
	char name[32];
	for (;;)
	{
		sprintf(name, "PORT_TEST_VARIANT%ld", house_game + 1);
		long kind = port_link_test_setting_number(name, NONE);
		if (kind < 0 || kind >= KINDS)
			return;
		house_game++;
		objective_kind = kind;
		printf("%sgame %ld: type %ld\n", who, house_game, objective_kind);
		frames(3000, NULL);
		choose_the_variant();
		if (leads())
			start_the_game(map_id, map_path);
		if (!into_the_map(60000))
			return;
		forget_the_walks();
		objective_anew(false);
		play_the_house(WHOLE_GAME);
		house_voice_report();
		house_walks(directory, players);
		objective_ends(directory);
		end_the_house(directory, members, players, true);
	}
}

extern "C" int __cdecl full_house_test_main(int argc, char **argv) __asm__("main");

extern "C" int __cdecl full_house_test_main(int argc, char **argv)
{
	bool hosting = argc > 4 && strcmp(argv[1], "host") == 0;
	if (!hosting && !(argc > 4 && strcmp(argv[1], "client") == 0))
	{
		printf("usage: full_house_test host|client DIR MAP_ID PATH\n");
		return 2;
	}
	port_link_test_report_faults();
	members_expected = port_link_test_setting_number("PORT_TEST_MEMBERS", 2);
	locals = port_link_test_setting_number("PORT_TEST_LOCAL", 1);
	scene = port_link_test_setting_number("PORT_TEST_SCENE", SCENE_WHOLE);
	board_asked = port_link_test_setting_number("PORT_TEST_BOARD", 0) != 0;
	board_roofs_only = port_link_test_setting_number("PORT_TEST_BOARD", 0) == 2;
	drive_asked = port_link_test_setting_number("PORT_TEST_DRIVE", 0) != 0;
	switch_asked = port_link_test_setting_number("PORT_TEST_SWITCH", 0) != 0;
	hits_asked = port_link_test_setting_number("PORT_TEST_HITS", 0) != 0;
	hits_directory = argv[2];
	frame_sleep_milliseconds = port_link_test_setting_number("PORT_TEST_SLOW", 0);
	house_talks = port_link_test_setting_number("PORT_TEST_VOICE", 0) != 0;
	house_mutes = house_talks && locals > 1 && port_link_test_setting_number("PORT_TEST_MUTE", 0) != 0;
	house_loss_allowance = (unsigned int)port_link_test_setting_number("PORT_TEST_VOICE_LOST", 0);
	objective_kind = port_link_test_setting_number("PORT_TEST_VARIANT", KIND_SLAYER);
	objective_teams = objective_kind >= KIND_FLAG;
	if (objective_kind < 0 || objective_kind >= KINDS || members_expected < 2 || locals < 1 || locals > 4 || members_expected * locals > PLAYERS)
		return 2;
	long client_number = port_link_test_setting_number("PORT_TEST_CLIENT", 1);
	if (hosting)
		client_name = "host";
	else if (client_number >= 2)
	{
		sprintf(client_name_buffer, "client%ld", client_number);
		client_name = client_name_buffer;
	}
	sprintf(who_buffer, "(%.16s) ", client_name);
	who = who_buffer;
	full_house(argv[2], hosting, atoi(argv[3]), argv[4]);
	printf("%s%d of %d checks pass\n", who, checks - failures, checks);
	fflush(NULL);
	port_link_test_exit(failures != 0);
	return failures != 0;
}

#endif
