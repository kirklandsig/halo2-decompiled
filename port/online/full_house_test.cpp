/* port: runs one copy of a full house system link game and writes what it
   sees for full_house_compare.py. The copies can share a network or run in
   separate networks, each with its own split-screen players.

   Start with full_house to follow a copy from startup through the games
   and back to the lobby. play_the_house shows what happens each frame
   during play. full_house_test_main reads the settings.

   A copy starts, runs its frames and signs in as the system link game test's do
   (system_link_game_test_run.h and the headers beside it). Here each copy
   signs in PORT_TEST_LOCAL controllers (1 to 4) with a profile each, except
   in scene 4, which signs in only the first. The first signs in before the
   copy looks for the session and the others in the lobby, where their players
   would press START (the game's main menu takes one signed-in player and no
   more, c_main_menu_screen::on_loaded 0x230b32). Each player has
   a gamepad that walks, jumps, shoots and throws grenades, so players die and
   come back.

   PORT_TEST_SCENE says who leaves, and when (full_house_test_scenes.h). A copy
   leaves with session_lobby_begin_leave 0x199e3c, the call that the quit of the
   pause menu (mp_pause_game_quit_confirmed 0x232c9e) and of the lobby make. Only
   the clients of scene 4 call session_lobby_leave_both directly. The other
   copies reach it through session_lobby_begin_leave.
   The scenes:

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
     6  one of two teammates kills the other until the game puts its PC out
        (full_house_test_boot.h), and the others play on

   With PORT_TEST_VOICE 1 the test expects the first player of every copy
   to have the scripted headset. The players with headsets talk
   (full_house_test_voice.h) in the lobby each in turn and then all at once,
   and in the map one at a time, or two with four or more talkers.

   PORT_TEST_VARIANT is the kind of game, 0 (slayer) to 6. The others are
   about more than the fighting: full_house_test_objective.h says how the
   copies play them and what each writes down. In a game of teams the talkers
   of every second turn in the map hold the white button: while alive they
   reach their living teammates, however far, unless either player mutes the other.
   PORT_TEST_VARIANT2 and so on are the kinds of
   the games that follow the first (play_the_later_games), and PORT_TEST_PRESET
   takes one of the ready-made variants of the kind (choose_the_variant).

   PORT_TEST_SWITCH, PORT_TEST_BOARD, PORT_TEST_DRIVE, PORT_TEST_HITS and
   PORT_TEST_MUTE at 1 add what full_house_test_switch.h, _board.h, _drive.h,
   _hits.h and _mute.h tell of. With PORT_TEST_BOARD 2 players only turn over
   the vehicles that lie on their roofs. Muting also requires voice and more
   than one local player. The mouse settings of port/window
   give a copy what _mouse.h does. In every game a
   copy writes down who jumps on its screen (_jumps.h), what everybody looks like
   there (_looks.h, which PORT_TEST_FINDS is for) and which kinds of messages came
   to it (_messages.h).

   With PORT_TEST_SLOW this copy sleeps so many milliseconds each frame
   of play_the_house, as on a PC that is slow at drawing.

   After each stretch of play, each copy except one that gets booted writes
   the player positions it sees to DIR/NAME-samples. A second stretch in
   the same game replaces the first stretch's samples. The file starts
   with the count, a word with bits for this copy's players and three more
   words. Each sample holds the game time, the wall clock, a word with bits
   for the players with a unit, one unused word and 16 positions.

   After the game each copy still in the session writes what its results
   screen shows to DIR/NAME-results, with a line for each player. The script
   compares the results. For later games both file names end with the game
   number.

   Usage: full_house_test host|client DIR MAP_ID PATH (a client has the map
   too: it may lead later). The settings are the game test's PORT_TEST_MEMBERS,
   _CLIENT, _MAP_SECONDS and _TIME_LIMIT, the ones above and four more.
   PORT_TEST_WAY says what the meetings of PORT_TEST_HITS are fought with
   (_hits.h). PORT_TEST_LACKS 1 says that the last client lacks the first map
   (one_lacks_the_map). PORT_TEST_HOUSES is the number of sessions on the network
   (_meet.h). PORT_TEST_VOICE_LOST gives the extra number of lost frames
   the test allows per turn of talk (_voice.h). PATH can be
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

#include "game_variant_fields.h"
#include "game_variant_presets.h"
#include "player_slot_state.h"
#include "session_lobby.h"	/* what the lobby's line says: e_lobby_status */
#include "session_lobby_hosting.h"
#include "screen_widgets.h"
#include "ui_definition.h"
#include "window_manager_events.h"

/* what the results screen shows (postgame_statistics_build_rows 0x232d77 makes
   it as the game ends; the record it comes from goes when the main menu's map
   loads) */
#include "postgame_statistics.h"
#include "postgame_statistics_storage.h"
extern long g_postgame_statistics_game_type;	/* the game's type */

enum
{
	PLAYERS = k_variant_player_limit,
	LAST_MAP_ID_TO_TRY = 4096,	/* Map IDs can have gaps. Stop the search even if the name never matches. */
	HOUSE_SAMPLES = 6000,	/* one in three frames: ten minutes */
	WHOLE_GAME = 900000,	/* milliseconds: the longest play of a game that has to end by itself */
	SECOND_PLAY = 32000,	/* milliseconds, after somebody left or came back: room for three turns of talk that a copy sees whole */

	/* PORT_TEST_SCENE, as told above */
	SCENE_WHOLE = 0,
	SCENE_CLIENT_LEAVES = 1,
	SCENE_HOST_LEAVES = 2,
	SCENE_LOBBY = 3,
	SCENE_JOINS = 4,
	SCENE_SLEEPS = 5,
	SCENE_BOOT = 6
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
} house_samples;

static long scene;
static long original_machine;		/* 0 for the original host, unchanged when another copy takes over */
static long locals = 1;
static long house_frames;		/* of all plays: every third is a sample until the buffer fills */
static long house_play_frames;		/* the frames of this play */
static long frame_sleep_milliseconds;		/* PORT_TEST_SLOW: milliseconds to sleep each frame of play_the_house, as on a PC that draws slowly */
static real house_path[PLAYERS];	/* how far each player went here, in steps of less than 2 */
static real house_last_position[PLAYERS][3];
static long house_seen[PLAYERS];	/* the frames it had a unit */
static long house_unit_count[PLAYERS];	/* how many units it had, one after another */
static long house_last_unit[PLAYERS];
static long house_most;			/* the most players with a unit in one frame */

/* the number of this game, from 1: others can follow the first (play_the_later_games) */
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
	static s_player_profile profiles[k_local_player_limit];
	printf("%sstep: sign-in: a new profile for controllers %ld to %ld\n", who, first, last - 1);
	for (long i = first; i < last; i++)
	{
		player_profile_initialize(&profiles[i], 0);
		player_slot_set_profile(i, (s_player_profile_settings *)&profiles[i], NONE);
	}
	long users = 0;
	for (long i = 0; i < k_local_player_limit; i++)
	{
		XUID xuid;
		users += network_session_interface_get_user_xuid(i, &xuid);
	}
	check(users == last, "every controller so far has a local user");
	if (scene == SCENE_JOINS)
		check(users == locals, "the repeated joins count only the signed-in users");
}

static void wait_for_files(const char *directory, const char *what, long from, long to, unsigned int limit);

static bool drive_asked;		/* PORT_TEST_DRIVE (full_house_test_drive.h) */

static bool objective_put(long player, const real *target);

#include "full_house_test_mouse.h"
#include "full_house_test_board.h"
#include "full_house_test_objective.h"
#include "full_house_test_world.h"
#include "full_house_test_switch.h"
#include "full_house_test_jumps.h"
#include "full_house_test_looks.h"
#include "full_house_test_hits.h"
#include "full_house_test_messages.h"
#include "full_house_test_boot.h"
#include "full_house_test_drive.h"
#include "full_house_test_voice.h"
#include "full_house_test_mute.h"
#include "full_house_test_voice_map.h"

/* Sets this copy's gamepads for one frame, now milliseconds into the play.
   Each player runs in turns of two seconds, turning. From ten seconds on it
   also jumps, shoots, throws a grenade and strikes a blow, once in every eight
   seconds. Each gamepad slot is 1700 ms ahead of the one before it.
   Each machine has four slots, including unused ones, so every player
   does this at another time. host_stick gets 1000 ms more, since it rests in
   its first second. The kind of game and the settings then change what they
   need (objective_pad and the calls after it). The X button stays up unless an
   action calls for it: a dead player's would ask for the betrayal boot */
static void house_pads(unsigned int now)
{
	for (long i = 0; i < locals; i++)
	{
		unsigned int pad_time = now + (unsigned int)(original_machine * k_local_player_limit + i) * 1700;
		s_pad_state pad;
		memset(&pad, 0, sizeof(pad));
		host_stick(1000 + pad_time, &pad);
		pad.right_x = (pad_time / 3000) % 2 ? 9000 : -7000;
		if (now >= 10000)
		{
			unsigned int in_cycle = pad_time % 8000;
			if (in_cycle < 300)
				pad.analog[PAD_JUMP] = 255;
			if (in_cycle >= 1000 && in_cycle < 4000)
				pad.analog[PAD_FIRE] = 255;
			if (in_cycle >= 5000 && in_cycle < 5300)
				pad.analog[PAD_GRENADE] = 255;
			if (in_cycle >= 6000 && in_cycle < 6300)
				pad.analog[PAD_BLOW] = 255;
		}
		objective_pad(i, now, &pad);
		switch_pad(i, &pad);
		board_pad(i, &pad);
		drive_pad(i, &pad);
		hits_pad(i, &pad);
		if (finds_asked)
			finds_pad(i, &pad);
		boot_pad(i, &pad);
		if (i == 0 && house_radio_down)
			pad.analog[PAD_RADIO] = 255;
		port_gamepad_set_state((int)i, pad.buttons, pad.analog, pad.left_x, pad.left_y, pad.right_x, pad.right_y);
	}
}

static void house_pads_still(void)
{
	unsigned char none[8] = {0, 0, 0, 0, 0, 0, 0, 0};
	for (long i = 0; i < locals; i++)
		port_gamepad_set_state((int)i, 0, none, 0, 0, 0, 0);
}

/* a frame of the play: how far each player went, and in every third frame where all are
   until the sample buffer fills */
static void house_sample(void)
{
	bool keep = house_frames++ % 3 == 0 && house_samples.count < HOUSE_SAMPLES;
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
		if (house_seen[i]++ && unit == house_last_unit[i])
		{
			real d = separation(places[i], house_last_position[i]);
			if (d < 2.0f)
				house_path[i] += d;
		}
		else
			house_unit_count[i]++;
		house_last_unit[i] = unit;
		memcpy(house_last_position[i], places[i], sizeof(places[i]));
	}
	if (count > house_most)
		house_most = count;
	for (long i = 0; i < k_local_player_limit; i++)
	{
		long player = house_local_player(i);
		if (player != NONE)
			house_samples.own_mask |= 1 << player;
	}
	if (!keep)
		return;
	s_house_sample *sample = &house_samples.samples[house_samples.count];
	sample->game_time = game_ticks();
	sample->clock = port_link_test_shared_milliseconds();
	sample->unit_mask = mask;
	memcpy(sample->position, places, sizeof(places));
	house_samples.count++;
}

#include "full_house_test_meet.h"

/* True once the session is in the game and its map has loaded. */
static bool ready_to_play(void)
{
	return g_session_lifecycle_state.state == _session_manager_state_in_game && map_is_loaded();
}

/* Runs frames for up to limit milliseconds while the map loads and
   the session enters the game. Returns true if both are ready and
   connects all local gamepads in that case. */
static bool into_the_map(unsigned int limit)
{
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < limit && !ready_to_play())
	{
		frame();
		pace();
		objective_take_teams();
	}
	bool there = ready_to_play();
	printf("%sinto the map: %s after %u ms\n", who, there ? "there" : "not there", port_link_test_milliseconds() - start);
	check(there, "the map is loaded and the session is in the game");
	for (long i = 0; there && i < locals; i++)
		port_gamepad_connect((int)i);
	return there;
}

/* plays for so many milliseconds, or until this copy leaves the in-game state */
static void play_the_house(unsigned int milliseconds)
{
	unsigned int start = port_link_test_milliseconds(), shown = start, longest = 0;
	long ticks = game_ticks();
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
		looks_frame();
		if (finds_asked && leads())
			finds_host_frame(FIND_WEAPON | FIND_POWER_UP, 0);
		boot_host_frame();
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
				game_ticks());
			if (objective_time_is_up())
				objective_says_what_holds();
			fflush(NULL);
		}
	}
	house_pads_still();
	unsigned int took = port_link_test_milliseconds() - start;
	printf("%splayed for %u ms: %ld ticks of the game in %ld frames, the longest %u ms; owner state %ld\n", who, took,
		game_ticks() - ticks, house_play_frames, longest, g_session_lifecycle_state.state);
	house_play_frames = 0;
	fflush(NULL);
}

/* Clear the records for this stretch of play, including a second stretch after a player rejoins. */
static void reset_play_records(void)
{
	world_anew();
	jumps_anew();
	hits_anew();
	looks_anew();
	words_anew();
	house_samples.count = house_samples.own_mask = 0;
	house_most = 0;
	memset(house_path, 0, sizeof(house_path));
	memset(house_seen, 0, sizeof(house_seen));
	memset(house_unit_count, 0, sizeof(house_unit_count));
}

static s_game_variant house_variant;	/* of this game (choose_the_variant) */

/* Check movement, write this copy's observations and mark the current host with a leads file.
   Some of the ready-made variants let only so many live at once, the others wait (0x15d770) */
static void finish_play_report(const char *directory, long players)
{
	long there = 0, walked_ones = 0;
	printf("%sthe players here (units, how far on foot):", who);
	for (long i = 0; i < PLAYERS; i++)
		if (house_seen[i])
		{
			there++;
			walked_ones += house_path[i] > 1.0f;
			printf(" %ld%s: %ld, %.0f;", i, house_samples.own_mask >> i & 1 ? " (own)" : "", house_unit_count[i], house_path[i]);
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
	size_t header_bytes = sizeof(house_samples) - sizeof(house_samples.samples);
	size_t bytes = header_bytes + house_samples.count * sizeof(house_samples.samples[0]);
	check(port_link_test_write(file, &house_samples, (int)bytes) == 0, "this copy's samples are written");
	world_ends(directory);
	switch_ends();
	board_ends(directory);
	drive_ends();
	jumps_end(directory);
	hits_ends(directory);
	looks_end(directory);
	words_end(directory);
	messages_end(directory);
	if (leads())
		tell(directory, house_file("leads"));
}

/* Keep each name and score in one printable ASCII field in the results file. */
static char result_character(word c)
{
	return c > ' ' && c < 127 ? (char)c : '_';
}

/* Writes this copy's results screen and checks numeric team scores
   against the points recorded across all rounds when the score is known.
   Each player gets a line with the identifier, name, score, place,
   four statistics, medals and kills against each player in row order.
   Team games also have one line per team. */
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
		for (int k = 0; k < k_postgame_name_length && row->name[k]; k++)
			text[at++] = result_character(row->name[k]);
		at += sprintf(text + at, " score ");
		for (int k = 0; k < k_postgame_text_length && row->score_text[k]; k++)
			text[at++] = result_character(row->score_text[k]);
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
		for (int k = 0; k < k_postgame_text_length && row->score[k]; k++)
		{
			text[at++] = result_character(row->score[k]);
			plain = plain && row->score[k] >= '0' && row->score[k] <= '9';
			points = points * 10 + row->score[k] - '0';
		}
		text[at++] = '\n';
		if (plain && row->color_index >= 0 && row->color_index < TEAMS && objective_known[NOTE_TEAM_SCORE + row->color_index])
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

/* Builds the variant of this game (house_variant) and notes whether it is
   played by teams, in rounds, and ready-made (objective_teams,
   objective_in_rounds, objective_ready_made). It also reads what the meetings
   are fought with (hits_way, PORT_TEST_WAY). The variant is the kind's own, or
   the ready-made one of its kind that PORT_TEST_PRESET (PORT_TEST_PRESET2 for
   the second game, ...) counts from 1, built from the settings tag as the main
   menu does for its list of saved ones (0x149f88). Every copy builds it:
   whether it is a game of teams is in it */
static void choose_the_variant(void)
{
	char name[32];
	sprintf(name, house_game > 1 ? "PORT_TEST_PRESET%ld" : "PORT_TEST_PRESET", house_game);
	long preset = port_link_test_setting_number(name, 0), count = 0;
	game_variant_initialize_defaults(&house_variant, objective_kind);
	if (scene == SCENE_BOOT)
		house_variant.rule_flags |= k_variant_teams_flag;
	objective_teams = objective_kind >= KIND_FLAG || scene == SCENE_BOOT;
	objective_in_rounds = house_variant.round_limit > 0;
	objective_ready_made = preset > 0;
	sprintf(name, house_game > 1 ? "PORT_TEST_WAY%ld" : "PORT_TEST_WAY", house_game);
	hits_way = port_link_test_setting_number(name, 0);
	long weapon = hits_manner().weapon;
	if (hits_asked && weapon)
	{
		/* Use the menu's starting weapon setting. */
		house_variant.primary_starting_weapon = (char)weapon;
		house_variant.secondary_starting_weapon = _starting_weapon_none;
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

/* Requests the leader's map without asking to stop the countdown as the lobby does.
   Returns true if the map has a path and the party is live, even if this copy is not the leader. */
static bool choose_the_map(long map_id, const char *map_path)
{
	/* with a second team the lobby's screen stops the countdown for a map
	   that is not from the level tables, which hold how many teams it takes */
	if (strncmp(map_path, "tables", 6) == 0)
	{
		const char *name = map_path[6] ? map_of_this_game(map_path + 7) : NULL;
		map_id = name ? 0 : level_first_multiplayer_map();	/* the first */
		map_path = level_get_scenario_path(NONE, map_id);
		while (name && map_id < LAST_MAP_ID_TO_TRY)
		{
			const char *slash = map_path ? strrchr(map_path, '\\') : NULL;
			if (slash && strcmp(slash + 1, name) == 0)
				break;
			map_path = level_get_scenario_path(NONE, ++map_id);
		}
	}
	check(map_path != NULL, "the map has a path");
	return map_path && network_session_interface_set_map_selection(NONE, map_id, map_path);
}

/* the leader's map, variant and countdown, as the lobby sets them */
static void start_the_game(long map_id, const char *map_path)
{
	step("the leader: the map, the variant and the countdown");
	bool ok = choose_the_map(map_id, map_path);
	s_game_variant &variant = house_variant;
	long limit = port_link_test_setting_number("PORT_TEST_TIME_LIMIT", -1);
	if (limit >= 0)
		variant.round_time_limit = limit;
	/* Short rounds often end in draws, so three or four wins can take too long. */
	if (variant.round_limit >= _first_to_three_rounds)
		variant.round_limit = _play_four_rounds;
	if (objective_kind != KIND_SLAYER && (scene != SCENE_WHOLE || house_talks))
		variant.score_limit = 0;	/* no score to win: three flags could end it before anybody leaves, or had their talk */
	printf("%sthe game's time limit: %ld s\n", who, (long)variant.round_time_limit);
	ok = network_session_interface_set_variant(&variant) && ok;
	frames(1000, NULL);
	if (objective_teams)
	{
		/* Give each copy time to pick teams before the first team game's countdown. */
		objective_take_teams();
		frames(3000, NULL);
	}
	ok = network_session_interface_request_countdown_change(0, true, 5, 0) && ok;
	check(ok, "the session takes the map, the variant and the countdown");
}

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

/* True when the session is in the pre-game state. */
static bool back_in_the_lobby(void)
{
	return g_session_lifecycle_state.state == _session_manager_state_pre_game;
}

/* the game's end: the leader asks for it, unless it is over by itself;
   then everybody goes back to the lobby together */
static void end_the_game(const char *directory, long members, long players, bool by_itself)
{
	if (by_itself)
		check(g_session_lifecycle_state.state != _session_manager_state_in_game, "the game ends by itself, at its time limit");
	else if (leads())
	{
		step("the leader ends the game");
		check(session_party_request_game_end(), "the leader ends the game as its pause menu does (session_party_request_game_end 0x19a1bd)");
	}
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < 90000 && !game_over_and_menu_loaded())
	{
		frame();
		/* a point may come after the play: the results have it */
		if (g_session_lifecycle_state.state == _session_manager_state_in_game && objective_looks())
			objective_frame();
		pace();
	}
	printf("%sthe game is over and the main menu's map loaded after %u ms; owner state %ld\n", who,
		port_link_test_milliseconds() - start, g_session_lifecycle_state.state);
	check(game_over_and_menu_loaded(), "the game is over and the main menu's map is loaded again");
	frames(5000, NULL);
	check(wait_for_house_size(members, players), "the session still has its members and players after the game");
	write_results(directory);
	if (leads())
	{
		step("the leader: back to the lobby (session_party_return_to_lobby 0x19a942)");
		session_party_return_to_lobby();
	}
	wait_for_session_change(port_link_test_milliseconds(), 30000, back_in_the_lobby);
	check(back_in_the_lobby(), "the session is back in the lobby");
	check(wait_for_house_size(members, players), "with its members and players");
}

#include "full_house_test_scenes.h"

static void play_the_later_games(const char *directory, long members, long players, long map_id, const char *map_path);

/* a copy's whole run, from its start-up to its end */
static void full_house(const char *directory, bool hosting, long map_id, const char *map_path)
{
	long machines = members_expected;
	s_house_size size = {machines, machines * locals};
	unsigned int milliseconds = (unsigned int)port_link_test_setting_number("PORT_TEST_MAP_SECONDS", 60) * 1000;
	bool last = original_machine == machines - 1, whole = scene == SCENE_WHOLE;

	/* to the main menu, and into the session */
	start_up();
	messages_are_counted();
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
		only_joins(directory, hosting, machines, milliseconds);
		return;
	}
	if ((!hosting && !join_the_house()) || !fill_the_lobby(directory, &size))
		return;
	wait_for_files(directory, "in-lobby", 0, machines, 30000);
	if (!lobby_to_the_map(directory, hosting, last, &size, map_id, map_path))
		return;

	/* the game: whole, or until somebody leaves */
	reset_play_records();
	play_the_house(whole ? WHOLE_GAME : milliseconds);
	house_voice_report();
	if (scene != SCENE_BOOT)
		check_connections();	/* a betrayer's machine may be on its way out just now */
	if (scene != SCENE_BOOT || g_session_lifecycle_state.state == _session_manager_state_in_game)
		finish_play_report(directory, size.players);	/* but not on the copy that was booted */
	if (whole)
		objective_ends(directory);
	if (!somebody_leaves(directory, hosting, last, machines, &size))
		return;

	/* the end, the next games, and the leader goes last */
	if (!whole)
	{
		tell(directory, client_file("played"));
		wait_for_files(directory, "played", machines - size.members, machines, 60000);
	}
	end_the_game(directory, size.members, size.players, whole);
	if (whole)
		play_the_later_games(directory, size.members, size.players, map_id, map_path);
	tell(directory, client_file("done"));
	if (leads())
		wait_for_files(directory, "done", machines - size.members, machines, 60000);
}

/* the games after the first, of the kinds PORT_TEST_VARIANT2, PORT_TEST_VARIANT3
   and so on give, until one is not there. The same people, as they are back in
   the lobby; what one kind of game leaves behind, the next must not find */
static void play_the_later_games(const char *directory, long members, long players, long map_id, const char *map_path)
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
		/* The same members start a new game. play_again checks connections after someone leaves or rejoins. */
		reset_play_records();
		objective_anew(false);
		play_the_house(WHOLE_GAME);
		house_voice_report();
		finish_play_report(directory, players);
		objective_ends(directory);
		end_the_game(directory, members, players, true);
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
	scene = port_link_test_setting_number("PORT_TEST_SCENE", SCENE_WHOLE);
	locals = scene == SCENE_JOINS ? 1 : port_link_test_setting_number("PORT_TEST_LOCAL", 1);
	long board = port_link_test_setting_number("PORT_TEST_BOARD", 0);
	board_asked = board != 0;
	board_roofs_only = board == 2;
	drive_asked = port_link_test_setting_number("PORT_TEST_DRIVE", 0) != 0;
	switch_asked = port_link_test_setting_number("PORT_TEST_SWITCH", 0) != 0;
	hits_asked = port_link_test_setting_number("PORT_TEST_HITS", 0) != 0;
	hits_directory = argv[2];
	finds_asked = port_link_test_setting_number("PORT_TEST_FINDS", 0) != 0;
	frame_sleep_milliseconds = port_link_test_setting_number("PORT_TEST_SLOW", 0);
	house_talks = port_link_test_setting_number("PORT_TEST_VOICE", 0) != 0;
	house_mutes = house_talks && locals > 1 && port_link_test_setting_number("PORT_TEST_MUTE", 0) != 0;
	house_loss_allowance = (unsigned int)port_link_test_setting_number("PORT_TEST_VOICE_LOST", 0);
	objective_kind = port_link_test_setting_number("PORT_TEST_VARIANT", KIND_SLAYER);
	if (objective_kind < 0 || objective_kind >= KINDS || members_expected < 2 ||
		locals < 1 || locals > k_local_player_limit || members_expected * locals > PLAYERS)
		return 2;
	original_machine = hosting ? 0 : port_link_test_setting_number("PORT_TEST_CLIENT", 1);
	if (hosting)
		client_name = "host";
	else if (original_machine >= 2)
	{
		sprintf(client_name_buffer, "client%ld", original_machine);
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
