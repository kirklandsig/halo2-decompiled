/* port: a full house: a system link game of up to 16 copies of the game
   with up to four players each (split screen), and up to 16 players in
   all, which is the most a session takes. full_house_test.py builds it and
   runs the copies, each in a network of its own.

   It is the system link game test (system_link_game_test.cpp, included
   here whole: its start-up, frame, sign-in, join and end of a game) with
   another main. The differences: each copy signs in PORT_TEST_LOCAL
   controllers (1 to 4) with a profile each, the first before it looks for
   the session and the others in the lobby, as their players press START
   there (the game's main menu takes one signed-in player and no more,
   c_main_menu_screen::on_loaded 0x230b32); every one of them has a gamepad that walks, jumps, shoots and throws grenades, so players die
   and come back; and somebody leaves, by the call the pause menu's quit
   (mp_pause_game_quit_confirmed 0x232c9e) and the lobby's (session_lobby_begin_leave
   0x199e3c) make, as PORT_TEST_SCENE says:

     0  nobody: the game goes on to its own end (PORT_TEST_TIME_LIMIT
        seconds, the game's own 8 minutes without it), and the host takes
        everybody back to the lobby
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
        two tries. A failed join fails no check: how many a bad network
        costs is what the scene measures
     5  as 1, but the last client does not leave: its PC goes to sleep.
        The script stops the program and takes its network away once it
        has written NAME-tired, and goes on with both after a while. It
        looks at what became of its game, leaves what is left of it, and
        joins again

   With PORT_TEST_VOICE 1 the first player of every copy has the scripted
   headset and everybody talks (house_voice below): in the lobby each in
   turn and then all at once, and in the map two at a time while they play.

   PORT_TEST_VARIANT is the kind of game, 0 (slayer) to 6. The others are
   about more than the fighting: full_house_test_objective.h says how the
   copies play them and what each writes down. In a game of teams the talkers
   of every second turn in the map hold the white button: their whole team
   must hear them, however far. PORT_TEST_VARIANT2 and so on are the kinds of
   the games that follow the first (and_another below), and PORT_TEST_PRESET
   takes one of the ready-made variants of the kind (choose_the_variant below).

   PORT_TEST_SWITCH, PORT_TEST_BOARD, PORT_TEST_DRIVE, PORT_TEST_HITS and
   PORT_TEST_MUTE at 1 add what full_house_test_world.h, _board.h, _drive.h,
   _hits.h and _mute.h tell of, and the settings of port/window that
   full_house_test.py --mouse gives a copy what _mouse.h does. In every game a
   copy writes down who jumps on its screen (_jumps.h).

   With PORT_TEST_SLOW each of this copy's frames in the map takes so many
   milliseconds longer, as on a PC that is slow at drawing.

   After the frames in the map each copy writes where it had every player
   (DIR/NAME-samples: the count, a word with bits for the players of this
   copy, three words more, then the samples: the game time, the wall clock,
   a word with bits for the players with a unit, a word unused, and 16
   places). After the game each copy writes what its results screen shows
   (DIR/NAME-results, a line of text for each player): the script compares
   them.

   Usage: full_house_test host|client DIR MAP_ID PATH (a client has the map
   too: it may lead later). The settings are the game test's PORT_TEST_MEMBERS, _CLIENT,
   _MAP_SECONDS and _TIME_LIMIT and the ones above. PATH can be "tables", the
   first map of the game's own level tables, or "tables/NAME,NAME": a map for
   each game, and the list goes round. */

#define PORT_FULL_HOUSE_TEST
#include "system_link_game_test.cpp"

#ifdef PORT_ONLINE_NATIVE

void session_lobby_leave_both(bool close);
void session_lobby_begin_leave(long controller);
long session_party_machine_count(void);
void player_slot_sign_out(long index);
byte *session_search_menu_get_description(long index);

/* what the results screen shows (postgame_statistics_build_rows 0x232d77 makes it as the
   game ends; the record it comes from goes when the main menu's map loads) */
#include "postgame_statistics_storage.h"
#include "game_variant_presets.h"
extern long g_postgame_player_count;	/* the players on it */
extern long g_postgame_team_count;	/* and the teams */
extern long g_postgame_statistics_game_type;	/* the game's type */

enum
{
	PLAYERS = 16,
	HOUSE_SAMPLES = 6000,	/* one in three frames: ten minutes */
	SECOND_PLAY = 32000,	/* after somebody left or came back: room for three turns of talk that a copy sees whole */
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
static long house_frames;
static long house_plays;		/* the frames of this play */
static long slow_frames;		/* PORT_TEST_SLOW: each frame in the map takes so many milliseconds more, as on a PC that draws slowly */
static real house_path[PLAYERS];	/* how far each player went on foot here, in steps of less than 2 */
static real house_last[PLAYERS][3];
static long house_seen[PLAYERS];	/* the frames it had a unit */
static long house_units[PLAYERS];	/* how many units it had, one after another */
static long house_unit[PLAYERS];
static long house_most;			/* the most players with a unit in one frame */

/* one game after another (PORT_TEST_THEN): the number of this one, from 1,
   which the files a copy writes about a later one end with */
static long house_game = 1;

static const char *house_file(const char *what)
{
	static char name[64];
	sprintf(name, house_game > 1 ? "%.40s-%ld" : "%.40s", client_file(what), house_game);
	return name;
}

static bool leads(void)
{
	c_network_game_session *s = session();
	return s && s->state == 5;
}

static bool map_is_loaded(void)
{
	return g_current_game_options && g_current_game_options->is_running && !strstr(g_current_game_options->name, "mainmenu");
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

/* ---- voice in the full house (PORT_TEST_VOICE 1) ----

   The headset's frames carry numbers (online_host.h), so a copy knows how
   many of a talker's frames came. In the lobby the talkers take turns, in
   the order of their player slots, which is the same on every copy, and
   everybody else must hear more than nine in ten of each one's frames; then
   all talk at once, as a full house does. In the map two talk at a time
   while everybody runs and fights. The game sends a player's voice to those
   within its reach (voice_player_settings_update_proximity 0x57080), and between two that are dead
   at any distance (voice_player_settings_get_active_value 0x56bd0), so each
   copy counts for how long a talker was surely in reach of one of its own
   players, and for how long it may have been, by its own view of the
   places: what it heard must lie between the two. The turns go by the clock
   that all copies share, since the game's own starts over on a copy that
   joins a new host's world. */
bool voice_player_is_alive(long player_index);
long voice_read_enabled_mask(void);

enum
{
	HOUSE_TURN_TALK = 1500,
	HOUSE_TURN = 2300,
	HOUSE_CROWD_TALK = 4000,
	HOUSE_CROWD = 5500,
	HOUSE_MAP_FROM = 5000,	/* a copy judges the turns that begin so long into its play: by then all play */
	HOUSE_MAP_TALK = 4000,
	HOUSE_MAP_TURN = 6000,
	HOUSE_SURE_AFTER = 500,	/* in reach for so long: the frames come by now */
	HOUSE_MAYBE_AFTER = 1000	/* out of reach for so long: none comes any more */
};
static const real HOUSE_EDGE = 1.5f;	/* a runner covers half of it in the time a frame takes */

static bool house_talks;		/* PORT_TEST_VOICE */
static long house_talkers[PLAYERS];	/* the players with a headset, in their slots' order */
static long house_talker_count;
static long house_own_talker = NONE;
static unsigned int house_clock;	/* when the talk in the lobby began: the turns in the map count from it */
static unsigned int house_play_from;	/* when this copy's play began */

struct s_house_turn
{
	long turn;
	long talker[2];
	port_voice_heard mark[2];
	unsigned int sure_since[2];	/* the talker has been surely in reach since then, or 0 */
	unsigned int maybe_until[2];
	unsigned int sure[2];	/* milliseconds of its talk */
	unsigned int maybe[2];
	unsigned int last;
	bool radio;		/* the talkers hold the white button (a game of teams, every second turn) */
	bool cut[2];		/* and the talker died meanwhile, which ends it until the button is let go */
	bool mate[2];		/* one of this copy's players is of the talker's team */
	bool near[2];		/* the talker was, or may have been, near one of them */
};
static s_house_turn house_turn;
static bool house_turn_known;	/* the turn under way is this one, and its two talk */
static bool house_turn_on;	/* and this copy judges it */
static long house_turns_heard;		/* turns of others judged */
static unsigned int house_frames_lost;	/* a network that loses datagrams (--loss) may take so many frames of a turn */
static long house_turns_near;		/* of them, with the talker surely in reach for half a second and more */
static long house_turns_far;		/* with the talker never in reach */
static long house_turns_radio;		/* a talker of the own team heard by radio alone, never near */
static bool house_radio_down;		/* this copy's first gamepad holds the white button now */
static long house_turns_wrong;
static unsigned int house_ms_sure, house_ms_heard, house_ms_far_heard;

static void house_talk_since(const port_voice_heard *then, long talker, unsigned int *frames, unsigned int *spoiled)
{
	port_voice_heard now;
	memset(&now, 0, sizeof(now));
	port_voice_heard_from((unsigned int)talker, &now);
	*frames = now.frames - then->frames;
	*spoiled = now.unknown - then->unknown + (now.out_of_order - then->out_of_order);
}

static void house_mark(long talker, port_voice_heard *mark)
{
	port_voice_heard_anew((unsigned int)talker);
	port_voice_heard_from((unsigned int)talker, mark);
}

/* frames until the clock that every copy shares has come so far */
static void house_frames_until(unsigned int clock)
{
	while ((int)(port_link_test_shared_milliseconds() - clock) < 0)
	{
		frame();
		pace();
	}
}

/* who has a headset now; the mask of them all */
static dword house_find_talkers(void)
{
	dword talkers = (dword)voice_read_enabled_mask() & voice_get_player_mask();
	house_talker_count = 0;
	house_own_talker = NONE;
	for (long i = 0; i < PLAYERS; i++)
		if (talkers & (1 << i))
		{
			house_talkers[house_talker_count++] = i;
			if (voice_get_local_player_mask() & (1 << i))
				house_own_talker = i;
		}
	return talkers;
}

static void house_voice_in_the_lobby(const char *directory, bool hosting, long machines)
{
	if (!house_talks)
		return;
	step("voice: the talkers take turns in the lobby");
	/* every copy's game has every headset, and counts every machine as
	   connected (the members its voice goes to) */
	dword everyone = (1 << machines) - 1, talkers = 0;
	unsigned int start = port_link_test_milliseconds();
	do
	{
		frame();
		pace();
		talkers = house_find_talkers();
	}
	while ((house_talker_count != machines || ((dword)voice_get_current_member_value() & everyone) != everyone) &&
		port_link_test_milliseconds() - start < 15000);
	printf("%svoice: %ld player(s) with a headset (%04lx), this copy's %ld, %ld machine(s), after %u ms\n", who, house_talker_count,
		(unsigned long)talkers, house_own_talker, machines, port_link_test_milliseconds() - start);
	check(house_talker_count == machines && house_own_talker != NONE, "voice: this copy's game has the headset of every machine");
	tell(directory, client_file("voice-ready"));
	char file[1024];
	unsigned int begin = 0;
	path(file, directory, "voice-from");
	if (hosting)
	{
		wait_for_files(directory, "voice-ready", 0, machines, 30000);
		begin = port_link_test_shared_milliseconds() + 1500;
		check(port_link_test_write(file, &begin, sizeof(begin)) == 0, "voice: the host says when the talk begins");
	}
	start = port_link_test_milliseconds();
	while (!begin && port_link_test_milliseconds() - start < 45000)
	{
		frame();
		pace();
		if (port_link_test_read(file, &begin, sizeof(begin)) != sizeof(begin))
			begin = 0;
	}
	check(begin != 0, "voice: every copy knows when");
	if (!begin)
		return;
	house_clock = begin;
	long heard = 0, others = 0;
	unsigned int least = ~0u, spoiled_in_all = 0;
	for (long k = 0; k < house_talker_count; k++)
	{
		unsigned int from = begin + (unsigned int)k * HOUSE_TURN, frames_heard, spoiled;
		bool mine = house_talkers[k] == house_own_talker;
		house_frames_until(from);
		port_voice_heard mark;
		house_mark(house_talkers[k], &mark);
		port_voice_talk(0, mine);
		house_frames_until(from + HOUSE_TURN_TALK);
		port_voice_talk(0, 0);
		house_frames_until(from + HOUSE_TURN - 100);
		if (mine)
			continue;
		house_talk_since(&mark, house_talkers[k], &frames_heard, &spoiled);
		others++;
		spoiled_in_all += spoiled;
		if (frames_heard < least)
			least = frames_heard;
		if ((frames_heard + house_frames_lost) * 10 > (unsigned int)(HOUSE_TURN_TALK / PORT_VOICE_FRAME_MILLISECONDS) * 9)
			heard++;
		else
			printf("%svoice: player %ld alone: %u frames came of %d\n", who, house_talkers[k], frames_heard,
				HOUSE_TURN_TALK / PORT_VOICE_FRAME_MILLISECONDS);
	}
	printf("%svoice in the lobby, one after another: %ld of %ld others heard, %u frames of %d at the least\n", who, heard, others,
		others ? least : 0, HOUSE_TURN_TALK / PORT_VOICE_FRAME_MILLISECONDS);
	check(others == machines - 1 && heard == others, "voice: in the lobby this copy hears every other talker (more than nine in ten frames, but for what the network loses)");

	port_voice_heard marks[PLAYERS];
	unsigned int from = begin + (unsigned int)house_talker_count * HOUSE_TURN, came[PLAYERS];
	house_frames_until(from);
	for (long k = 0; k < house_talker_count; k++)
		house_mark(house_talkers[k], &marks[k]);
	port_voice_talk(0, 1);
	house_frames_until(from + HOUSE_CROWD_TALK);
	port_voice_talk(0, 0);
	house_frames_until(from + HOUSE_CROWD);
	long count = 0;
	for (long k = 0; k < house_talker_count; k++)
	{
		unsigned int spoiled, frames_heard;
		if (house_talkers[k] == house_own_talker)
			continue;
		house_talk_since(&marks[k], house_talkers[k], &frames_heard, &spoiled);
		spoiled_in_all += spoiled;
		long at = count++;
		for (; at > 0 && came[at - 1] > frames_heard; at--)
			came[at] = came[at - 1];
		came[at] = frames_heard;
	}
	if (count)
		printf("%svoice in the lobby, all %ld at once: of each other's %d frames %u came at the least, %u in the middle, %u at the most\n", who,
			house_talker_count, HOUSE_CROWD_TALK / PORT_VOICE_FRAME_MILLISECONDS, came[0], came[count / 2], came[count - 1]);
	check(count > 0 && came[0] > 0, "voice: with everybody talking at once this copy hears each of them");
	check(spoiled_in_all == 0, "voice: no frame comes changed or after a later one");
}

#include "full_house_test_mute.h"

static long house_turns_twice;		/* a talker near by that the headset played too */

static unsigned int now_off(long talker)
{
	port_voice_heard now;
	memset(&now, 0, sizeof(now));
	port_voice_heard_from((unsigned int)talker, &now);
	return now.off[0];
}

/* a turn in the map is over: what came of its talkers */
static void house_turn_ends(void)
{
	for (int t = 0; house_turn_on && t < 2; t++)
	{
		long talker = house_turn.talker[t];
		unsigned int frames_heard, spoiled;
		if (talker == NONE || talker == house_own_talker)
			continue;
		house_talk_since(&house_turn.mark[t], talker, &frames_heard, &spoiled);
		unsigned int heard = frames_heard * PORT_VOICE_FRAME_MILLISECONDS, sure = house_turn.sure[t], maybe = house_turn.maybe[t];
		bool right = (heard + house_frames_lost * PORT_VOICE_FRAME_MILLISECONDS) * 10 + 2000 >= sure * 9 && heard <= maybe + 400 && spoiled == 0;
		house_turns_heard++;
		house_turns_near += sure >= 500;
		house_turns_far += maybe == 0;
		house_turns_radio += house_turn.radio && house_turn.mate[t] && !house_turn.near[t] && sure >= 500 && heard > 0;
		house_turns_wrong += !right;
		house_ms_sure += sure;
		house_ms_heard += heard;
		if (maybe == 0)
			house_ms_far_heard += heard;
		/* a map's talk without the radio is for the speakers: the headset is not to play it a second time */
		house_turns_twice += !house_turn.radio && now_off(talker) - house_turn.mark[t].off[0] != frames_heard;
		if (!right)
			printf("%svoice turn %ld: player %ld: %u ms of its talk came, %u of them spoiled; surely in reach for %u ms, perhaps for %u\n", who,
				house_turn.turn, talker, heard, spoiled, sure, maybe);
	}
	house_turn_on = false;
}

/* a frame in the map: the turn's two talk, and this copy follows how near
   they are to its players */
static void house_voice_frame(void)
{
	house_radio_down = false;
	if (!house_talks || !house_clock)
		return;
	unsigned int now = port_link_test_milliseconds(), clock = port_link_test_shared_milliseconds() - house_clock;
	long turn = (long)(clock / HOUSE_MAP_TURN);
	unsigned int into = clock % HOUSE_MAP_TURN;
	if (!house_turn_known || turn != house_turn.turn)
	{
		house_turn_ends();
		memset(&house_turn, 0, sizeof(house_turn));
		house_turn_known = true;
		/* one that this copy did not see begin is not judged */
		house_turn_on = into <= 400 && now - house_play_from >= HOUSE_MAP_FROM;
		house_turn.turn = turn;
		if (!house_find_talkers())
		{
			house_turn.talker[0] = house_turn.talker[1] = NONE;
			house_turn_on = false;
			return;
		}
		house_turn.last = now;
		house_turn.radio = objective_teams && (turn & 1);
		house_turn.talker[0] = house_talkers[turn % house_talker_count];
		house_turn.talker[1] = house_talker_count >= 4 ? house_talkers[(turn + house_talker_count / 2) % house_talker_count] : NONE;
		for (int t = 0; t < 2; t++)
			if (house_turn.talker[t] != NONE)
				house_mark(house_turn.talker[t], &house_turn.mark[t]);
	}
	bool talking = into >= 500 && into < 500 + HOUSE_MAP_TALK;
	bool own_turn = house_turn.talker[0] == house_own_talker || house_turn.talker[1] == house_own_talker;
	port_voice_talk(0, talking && own_turn);
	/* from before its first word to after its last: less than the ten seconds the game lets it be held */
	house_radio_down = house_turn.radio && own_turn && into >= 200 && into < 500 + HOUSE_MAP_TALK + 200;
	unsigned int passed = now - house_turn.last;
	house_turn.last = now;
	for (int t = 0; t < 2; t++)
	{
		long talker = house_turn.talker[t];
		real there[3], here[3];
		if (talker == NONE || talker == house_own_talker)
			continue;
		bool sure = false, maybe = false, known = voice_position(talker, there), talker_lives = voice_player_is_alive(talker);
		for (long i = 0; i < PLAYERS; i++)
		{
			if (!(house.own_mask >> i & 1) || muted_pair(i, talker))
				continue;
			bool lives = voice_player_is_alive(i);
			if (!known || !voice_position(i, here) || (!lives && !talker_lives))
			{
				maybe = true;
				continue;
			}
			real apart = separation(there, here);
			if (lives && talker_lives && player_unit(i, NULL) != NONE && player_unit(talker, NULL) != NONE && apart < voice_reach() - HOUSE_EDGE)
				sure = true;
			if (apart < voice_reach() + HOUSE_EDGE)
				maybe = true;
		}
		/* by radio a talker that lives has its whole team, however far
		   (voice_observer_update_talk_button 0x57620, voice_observer_update_local_talkers 0x57360) */
		house_turn.near[t] = house_turn.near[t] || maybe;
		house_turn.cut[t] = house_turn.cut[t] || !talker_lives;
		for (long i = 0; house_turn.radio && i < PLAYERS; i++)
			if ((house.own_mask >> i & 1) && !muted_pair(i, talker) && voice_players_on_same_side(i, talker))
			{
				house_turn.mate[t] = maybe = true;
				sure = sure || (!house_turn.cut[t] && voice_player_is_alive(i));
			}
		if (!sure)
			house_turn.sure_since[t] = 0;
		else if (!house_turn.sure_since[t])
			house_turn.sure_since[t] = marked(now);
		if (maybe)
			house_turn.maybe_until[t] = (now + HOUSE_MAYBE_AFTER) | 1;
		if (talking && house_turn.sure_since[t] && now - house_turn.sure_since[t] >= HOUSE_SURE_AFTER)
			house_turn.sure[t] += passed;
		if (house_turn.maybe_until[t] && (int)(house_turn.maybe_until[t] - now) > 0)
			house_turn.maybe[t] += passed;
	}
}

static void house_voice_report(void)
{
	if (!house_talks)
		return;
	/* the turn the end cut short is not judged */
	house_turn_on = house_turn_known = false;
	port_voice_talk(0, 0);
	printf("%svoice in the map: %ld turns of others, with the talker surely in reach in %ld and never in reach in %ld; %ld NOT as they should be; "
		"%u ms surely in reach, %u ms came\n", who, house_turns_heard, house_turns_near, house_turns_far, house_turns_wrong, house_ms_sure, house_ms_heard);
	check(house_turns_heard > 0, "voice: the game held whole turns of other talkers");
	check(house_turns_wrong == 0, "voice: this copy heard who was in reach and nobody who was not");
	check(house_ms_far_heard == 0, "voice: and not one frame of a talker that was never in reach");
	check(house_turns_twice == 0, "voice: who talks near by comes from the speakers, and not from the headset as well");
	house_turns_twice = 0;
	if (objective_teams)
		printf("%svoice by radio: a talker of the own team that was never near was heard in %ld turns\n", who, house_turns_radio);
	house_turns_heard = house_turns_near = house_turns_far = house_turns_wrong = house_turns_radio = 0;
	house_ms_sure = house_ms_heard = house_ms_far_heard = 0;
}

/* what each gamepad does: runs in turns of two seconds, turning, and from
   ten seconds on jumps, shoots and throws, every one at another time. The
   X button stays up: a dead player's would ask for the betrayal boot */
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

/* the session has so many members with so many players, 15 s at most */
static bool house_is(long members, long players)
{
	unsigned int start = port_link_test_milliseconds();
	c_network_game_session *s;
	for (;;)
	{
		s = session();
		if (s && s->member_count == members && s->player_count == players)
			break;
		if (port_link_test_milliseconds() - start >= 15000)
			break;
		frame();
		pace();
	}
	printf("%sthe session: %ld member(s) of %ld, %ld player(s) of %ld, state %ld, after %u ms\n", who,
		s ? s->member_count : -1L, members, s ? s->player_count : -1L, players, s ? s->state : -1L,
		port_link_test_milliseconds() - start);
	fflush(NULL);
	return s && s->member_count == members && s->player_count == players;
}

/* this copy leaves, as the quit of the menus does; true once it is out of
   the session and at its main menu */
static bool leave_the_house(void)
{
	step("leaves");
	house_pads_still();
	/* the main menu takes one signed-in player: the others sign out first
	   (player_slot_sign_out 0x190d4b). In a game the flag says that the player
	   meant to leave: without it the game would show that the connection
	   was lost, and wait for a press */
	for (long i = 1; i < locals; i++)
		player_slot_sign_out(i);
	session_lobby_begin_leave(0);
	if (g_session_lifecycle_state.state == 3)
		g_session_lobby_state.leave_was_chosen = true;
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < 60000 && !(session()->state == 0 && g_session_lifecycle_state.state != 3 && menu_is_loaded()))
	{
		frame();
		pace();
	}
	session_status("after leaving");
	status("after leaving");
	printf("%sout of the session and at the main menu after %u ms\n", who, port_link_test_milliseconds() - start);
	return session()->state == 0 && g_session_lifecycle_state.state != 3 && menu_is_loaded();
}

/* With PORT_TEST_HOUSES 2 or more there are so many sessions on the
   network: each host writes its session's identifier into DIR/hosting, and
   its clients pick that one from their list (at 0x58 of the description,
   s_session_browser_summary's id, network_session_browser_summary.cpp) */
static s_session_id house_id;
static bool house_id_known;

static long find_the_house(void)
{
	for (long i = session_search_menu_next(NONE); i != NONE; i = session_search_menu_next(i))
	{
		const byte *description = session_search_menu_get_description(i);
		if (!house_id_known || (description && memcmp(description + 0x58, &house_id, sizeof(house_id)) == 0))
			return i;
	}
	return NONE;
}

static long houses_listed(void)
{
	long count = 0;
	for (long i = session_search_menu_next(NONE); i != NONE; i = session_search_menu_next(i))
		count++;
	return count;
}

/* finds the session and asks to join it with every local user: how the
   join ended (2 when it held), or NONE when the session was not on the
   list within 15 s; found and took are the milliseconds of the two steps */
static long try_to_join(unsigned int *found, unsigned int *took)
{
	*took = 0;
	session_search_menu_open(false);
	long index = NONE, houses = port_link_test_setting_number("PORT_TEST_HOUSES", 1), listed = 0;
	unsigned int start = port_link_test_milliseconds();
	while ((index == NONE || listed < houses) && port_link_test_milliseconds() - start < 15000)
	{
		frame();
		pace();
		index = find_the_house();
		listed = houses_listed();
	}
	if (houses > 1)
	{
		printf("%sthe list has %ld session(s) of %ld, this one's own in place %ld\n", who, listed, houses, index);
		check(listed == houses, "every session on the network is on the list");
	}
	*found = port_link_test_milliseconds() - start;
	if (index == NONE)
		return NONE;
	start = port_link_test_milliseconds();
	s_session_state_joining_view *joining = (s_session_state_joining_view *)&g_session_lifecycle_state.state_joining;
	session_search_menu_join(index);
	while (joining->join_result == 0 && port_link_test_milliseconds() - start < 20000)
	{
		frame();
		pace();
	}
	*took = port_link_test_milliseconds() - start;
	return joining->join_result;
}

static bool join_the_house(void)
{
	unsigned int found, took;
	long end = try_to_join(&found, &took);
	printf("%sfound the session after %u ms; the join ended with %ld after %u ms\n", who, found, end, took);
	check(end != NONE, "the session is on the system link list within 15 s");
	check(end == 2, "the join succeeds (2)");
	return end == 2;
}

/* this copy is in no session: the state a join starts from */
static bool on_its_own(unsigned int limit)
{
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < limit && !(session()->state == 0 && g_session_lifecycle_state.state == 0))
	{
		frame();
		pace();
	}
	return session()->state == 0 && g_session_lifecycle_state.state == 0;
}

/* scene 4, a client: joins and leaves until the time is over */
static void join_again_and_again(unsigned int milliseconds)
{
	unsigned int start = port_link_test_milliseconds(), longest = 0, all = 0;
	long tries = 0, held = 0, unseen = 0, stuck = 0;
	/* where datagrams are lost, a leaver's last word can be: the host then
	   keeps its channel for some seconds, and a join that comes meanwhile
	   fails */
	unsigned int rest = (unsigned int)port_link_test_setting_number("PORT_TEST_REST", 12000);
	while (port_link_test_milliseconds() - start < milliseconds)
	{
		unsigned int found, took, now = port_link_test_milliseconds();
		long end = try_to_join(&found, &took);
		if (end == NONE)
		{
			unseen++;
			continue;
		}
		tries++;
		printf("%stry %ld at %u ms: found after %u ms, ended with %ld after %u ms; members %ld\n", who, tries, now - start, found, end,
			took, session()->member_count);
		fflush(NULL);
		if (end == 2)
		{
			held++;
			all += took;
			if (took > longest)
				longest = took;
			frames(500, NULL);
			session_lobby_leave_both(session_party_machine_count() <= 1);
		}
		if (!on_its_own(20000))
			stuck++;
		frames(rest, NULL);
	}
	printf("%sjoins: %ld of %ld held, %u ms each on the average, %u ms at most; %ld time(s) no session on the list for 15 s\n", who,
		held, tries, held ? all / (unsigned int)held : 0, longest, unseen);
	check(held > 0, "a join holds");
	check(stuck == 0, "after every one the copy is on its own again");
}

/* frames until the map is loaded and the game is on */
static bool into_the_map(unsigned int limit)
{
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < limit && !(g_session_lifecycle_state.state == 3 && map_is_loaded()))
	{
		frame();
		pace();
		objective_take_teams();
	}
	bool there = g_session_lifecycle_state.state == 3 && map_is_loaded();
	printf("%sinto the map: %s after %u ms\n", who, there ? "there" : "not there", port_link_test_milliseconds() - start);
	check(there, "the map is loaded and the session is in the game");
	for (long i = 0; there && i < locals; i++)
		port_gamepad_connect((int)i);
	return there;
}

/* plays for so many seconds, or until the game is over by itself */
static void play_the_house(unsigned int milliseconds)
{
	unsigned int start = port_link_test_milliseconds(), shown = start, longest = 0;
	long ticks = g_game_time_globals ? g_game_time_globals->game_time : 0;
	house_play_from = start;
	while (port_link_test_milliseconds() - start < milliseconds && g_session_lifecycle_state.state == 3)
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
		house_plays++;
		if (slow_frames)
			port_link_test_sleep((int)slow_frames);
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
		(g_game_time_globals ? g_game_time_globals->game_time : 0) - ticks, house_plays, longest, g_session_lifecycle_state.state);
	house_plays = 0;
	fflush(NULL);
}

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

/* every player had a unit here and went somewhere. Some of the ready-made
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
	long other_points = 0;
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
			other_points += points != objective_rounds[row->color_index] + objective_was[NOTE_TEAM_SCORE + row->color_index];
	}
	printf("%sthe results: %ld player(s), %ld team(s)\n", who, count, objective_teams ? g_postgame_team_count : 0L);
	if (objective_teams)
	{
		check(g_postgame_team_count >= 2, "and both teams");
		check(other_points == 0, "a team's row has the points the team had when the game was over, of all rounds");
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
	long weapon = hits_way == HITS_BESIDE ? HITS_RIFLE : hits_way;
	if (hits_asked && weapon > 0 && weapon < HITS_BLOW)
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
		if (one->engine_index != objective_kind || ++count != preset)	/* its kinds are numbered as here */
			continue;
		ui_game_variant_build_default(&house_variant, game_variant_get_file_type(one->engine_index));
		for (long k = 0; k < one->setting_count; k++)
			game_variant_set_setting(one->settings[k].setting_index, &house_variant, one->settings[k].value);
		built = game_variant_validate_or_reset(&house_variant) && (long)house_variant.engine_type == objective_engines[objective_kind];
		objective_teams = (house_variant.rule_flags & 1) != 0;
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
   list goes round */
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
		variant.round_limit = 2;	/* three rounds, and not until somebody has won three: with rounds so short many are drawn */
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

/* PORT_TEST_LACKS 1: the folder of the last client's game has no file of the
   first map (somebody's copy of the disc is not whole). The game tries three
   times to copy the map (cache_copy_requests.cpp) and tells the others then that
   this machine has none. The lobby's line has words for it on both sides
   (session_lobby_get_status 0x19a2ce: 5 when another machine lacks the map,
   6 when this one does), and A starts no countdown. The host takes the next map
   of the list then, and everybody plays */
static void one_lacks_the_map(long map_id, const char *map_path, bool lacks)
{
	if (leads())
	{
		step("the leader picks a map that one machine lacks");
		check(choose_the_map(map_id, map_path), "the session takes the map");
	}
	unsigned int start = port_link_test_milliseconds(), longest = 0;
	long wanted = lacks ? 6 : 5, status = NONE;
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
	check(g_session_lifecycle_state.state == 1 && session_lobby_get_status(NULL) == wanted, "everybody is still in the lobby, which says the same");
	if (leads())
		frames(3000, NULL);	/* the others look at the same map to the end of their time */
	house_maps_passed++;
}

/* the game's end: the leader asks for it, unless it is over by itself;
   then everybody goes back to the lobby together */
static void end_the_house(const char *directory, long members, long players, bool by_itself)
{
	if (by_itself)
		check(g_session_lifecycle_state.state != 3, "the game ends by itself, at its time limit");
	else if (leads())
	{
		step("the leader ends the game");
		check(session_party_request_game_end(), "the leader ends the game as its pause menu does (session_party_request_game_end 0x19a1bd)");
	}
	unsigned int start = port_link_test_milliseconds();
	while (port_link_test_milliseconds() - start < 90000 && !(g_session_lifecycle_state.state != 3 && menu_is_loaded()))
	{
		frame();
		/* a point may come after the play: the results have it */
		if (g_session_lifecycle_state.state == 3 && objective_looks())
			objective_frame();
		pace();
	}
	printf("%sthe game is over and the main menu's map loaded after %u ms; owner state %ld\n", who,
		port_link_test_milliseconds() - start, g_session_lifecycle_state.state);
	check(g_session_lifecycle_state.state != 3 && menu_is_loaded(), "the game is over and the main menu's map is loaded again");
	frames(5000, NULL);
	check(house_is(members, players), "the session still has its members and players after the game");
	write_results(directory);
	if (leads())
	{
		step("the leader: back to the lobby (session_party_return_to_lobby 0x19a942)");
		session_party_return_to_lobby();
	}
	start = port_link_test_milliseconds();
	while (g_session_lifecycle_state.state != 1 && port_link_test_milliseconds() - start < 30000)
	{
		frame();
		pace();
	}
	check(g_session_lifecycle_state.state == 1, "the session is back in the lobby");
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
   their file of that name */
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

static void full_house(const char *directory, bool hosting, long map_id, const char *map_path)
{
	long client_number = hosting ? 0 : port_link_test_setting_number("PORT_TEST_CLIENT", 1);
	long machines = members_expected, members = machines, players = members * locals;
	unsigned int seconds = (unsigned int)port_link_test_setting_number("PORT_TEST_MAP_SECONDS", 60);
	bool last = client_number == members - 1;
	start_up();
	if (!main_menu_first())
		return;
	stand_in_memory_stage();
	frames(300, NULL);
	sign_in_controllers(0, 1);
	frames(300, NULL);
	choose_the_variant();
	if (hosting)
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
	else
	{
		unsigned int start = port_link_test_milliseconds();
		char file[1024];
		path(file, directory, "hosting");
		while (!house_id_known && port_link_test_milliseconds() - start < 60000)
		{
			frames(100, NULL);
			house_id_known = port_link_test_read(file, &house_id, sizeof(house_id)) == sizeof(house_id);
		}
		if (scene == SCENE_JOINS)
		{
			join_again_and_again(seconds * 1000);
			tell(directory, client_file("done"));
			return;
		}
		if (!join_the_house())
			return;
	}
	if (scene == SCENE_JOINS)
	{
		wait_for_files(directory, "done", 1, machines, seconds * 1000 + 60000);
		check(house_is(1, locals), "the host is alone in its session at the end");
		return;
	}
	/* the others come one after another: up to a minute for all */
	unsigned int start = port_link_test_milliseconds();
	while (session()->member_count < members && port_link_test_milliseconds() - start < 60000)
		frames(100, NULL);
	if (locals > 1)
		sign_in_controllers(1, locals);
	bool full = house_is(members, players);
	check(full, "the lobby has every machine and every player");
	session_status("the lobby");
	tell(directory, client_file("in-lobby"));
	if (!full)
		return;
	wait_for_files(directory, "in-lobby", 0, machines, 30000);
	house_voice_in_the_lobby(directory, hosting, machines);
	house_muting_in_the_lobby(directory, hosting);
	frames(3000, NULL);

	if (scene == SCENE_LOBBY)
	{
		if (hosting)
		{
			check(leave_the_house(), "the host is out of the session and at its main menu");
			frames(5000, NULL);
			return;
		}
		members--;
		players -= locals;
		start = port_link_test_milliseconds();
		while (!(session()->member_count == members && (session()->state == 5 || session()->state == 3)) &&
			port_link_test_milliseconds() - start < 60000)
		{
			frame();
			pace();
		}
		printf("%sthe leader left the lobby: noticed after %u ms, session state %ld (5 leads)\n", who,
			port_link_test_milliseconds() - start, session()->state);
		check(house_is(members, players), "the lobby goes on without the machine that left");
		frames(5000, NULL);
	}

	if (port_link_test_setting_number("PORT_TEST_LACKS", 0))
		one_lacks_the_map(map_id, map_path, last);
	if (leads())
		start_the_game(map_id, map_path);
	if (!into_the_map(60000))
		return;
	forget_the_walks();
	bool whole = scene == SCENE_WHOLE;
	play_the_house(whole ? 900000 : seconds * 1000);
	house_voice_report();
	house_walks(directory, players);
	if (whole)
		objective_ends(directory);

	if (scene == SCENE_CLIENT_LEAVES || scene == SCENE_SLEEPS)
	{
		long before = g_game_time_globals ? g_game_time_globals->game_time : 0;
		if (last)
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
				return;
			if (locals > 1)
				sign_in_controllers(1, locals);
			tell(directory, "back");
		}
		else
		{
			start = port_link_test_milliseconds();
			while (session()->member_count != members - 1 && port_link_test_milliseconds() - start < 60000)
			{
				house_pads(port_link_test_milliseconds() - start);
				frame();
				pace();
			}
			printf("%sa member left: noticed after %u ms\n", who, port_link_test_milliseconds() - start);
			check(session()->member_count == members - 1 && g_session_lifecycle_state.state == 3, "the game goes on without the member that left");
			tell(directory, client_file("one-less"));
			start = port_link_test_milliseconds();
			while (!file_there(directory, "back") && g_session_lifecycle_state.state == 3 && port_link_test_milliseconds() - start < 120000)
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
		check(house_is(members, players), "the member that left is back with its players");
		forget_the_walks();
		objective_anew(!last);
		play_the_house(SECOND_PLAY);
		house_voice_report();
		house_walks(directory, players);
		objective_ends(directory);
	}
	else if (scene == SCENE_HOST_LEAVES)
	{
		if (hosting)
		{
			check(leave_the_house(), "the host is out of the session and at its main menu");
			frames(5000, NULL);
			return;
		}
		members--;
		players -= locals;
		start = port_link_test_milliseconds();
		while (!(session()->member_count == members && (session()->state == 5 || session()->state == 3)) &&
			port_link_test_milliseconds() - start < 60000)
		{
			frame();
			pace();
		}
		printf("%sthe leader left the game: noticed after %u ms, session state %ld (5 leads), owner state %ld\n", who,
			port_link_test_milliseconds() - start, session()->state, g_session_lifecycle_state.state);
		check(house_is(members, players) && g_session_lifecycle_state.state == 3, "the game goes on without the host that left");
		/* a client's world joins the new host's before its players have units */
		frames(8000, NULL);
		forget_the_walks();
		objective_anew(true);
		play_the_house(SECOND_PLAY);
		house_voice_report();
		house_walks(directory, players);
		objective_ends(directory);
	}
	if (!whole)
	{
		tell(directory, client_file("played"));
		wait_for_files(directory, "played", machines - members, machines, 60000);
	}
	end_the_house(directory, members, players, whole);
	if (whole)
		and_another(directory, members, players, map_id, map_path);
	tell(directory, client_file("done"));
	if (leads())
		wait_for_files(directory, "done", machines - members, machines, 60000);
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
		play_the_house(900000);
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
	slow_frames = port_link_test_setting_number("PORT_TEST_SLOW", 0);
	house_talks = port_link_test_setting_number("PORT_TEST_VOICE", 0) != 0;
	house_mutes = house_talks && locals > 1 && port_link_test_setting_number("PORT_TEST_MUTE", 0) != 0;
	house_frames_lost = (unsigned int)port_link_test_setting_number("PORT_TEST_VOICE_LOST", 0);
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
