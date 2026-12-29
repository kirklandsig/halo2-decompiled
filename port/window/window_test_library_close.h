/* port/window/window_test_library_close.h: part of window_test_library.c.
   Check how the window follows a growing key script, handles close
   requests in different game states and resumes after simulated sleep. */

/* ---- Append text to a running key script ---- */

static void add_line(const char *name, const char *text)
{
	FILE *file = fopen(name, "ab");
	if (file)
	{
		fputs(text, file);
		fclose(file);
	}
}

/* Present 60 frames per simulated second and read the gamepad after
   each frame. Return the number of reads with A fully pressed. */
static int play_on(double seconds)
{
	int i, held = 0;
	for (i = 0; i < seconds * 60; i++)
	{
		present();
		read_pad();
		held += pad.analog[0] == 255;
	}
	return held;
}

/* Start with an incomplete second line. The script must wait for its
   newline and keep accepting new steps even after an hour of play. */
static void part_follow(void)
{
	const char *name = file_of("+0 tap space\n+0 ta");
	static const char tap_line[] = "+0 tap space\n";
	static const char prefix[] = "+0 press space 3r # ";
	enum { TAPS_PER_BATCH = 200, TAP_LENGTH = sizeof(tap_line) - 1, BATCHES = 11, LONG_LINE_LENGTH = 700 };
	/* Two completed taps, the press and tap after an hour, and the press with a long remark. */
	enum { EARLIER_STEPS = 5, EXPECTED_STEPS = EARLIER_STEPS + BATCHES * TAPS_PER_BATCH };
	char lines[TAPS_PER_BATCH * TAP_LENGTH + 1];
	int i;
	struct port_window_status status;
	setenv("HALO2_PORT_WINDOW_KEY_SCRIPT", name, 1);
	setenv("HALO2_PORT_WINDOW_KEY_SCRIPT_FOLLOW", "1", 1);
	check("follow", "a followed script's first step is made", play_on(1) == 1);
	check("follow", "a line without its end is left until it is whole", play_on(1) == 0 && !said("line 2 left out"));
	add_line(name, "p space\n");
	check("follow", "and then made", play_on(1) == 1);
	play_on(3600);
	add_line(name, "+0 press space 3r\n+0 jump\n+6r tap enter\n");
	check("follow", "lines written an hour later are made at once, one that cannot be read said by its number",
		play_on(1) == 4 && said("line 4 left out") == 1);
	/* a remark longer than the reader's 511 letters, its end written later */
	memset(lines, 'x', LONG_LINE_LENGTH);
	memcpy(lines, prefix, sizeof(prefix) - 1);
	lines[LONG_LINE_LENGTH] = 0;
	add_line(name, lines);
	check("follow", "a step with a long remark is left until its line is whole too", play_on(1) == 0);
	add_line(name, " x\n");
	check("follow", "and is one step then", play_on(1) == 3 && said(" left out: ") == 1);
	/* Append more taps than the script has slots (2048 in window_script.c).
	   Let each batch finish so the next can reuse those slots. */
	for (i = 0; i < TAPS_PER_BATCH; i++)
		strcpy(lines + i * TAP_LENGTH, tap_line);
	for (i = 0; i < BATCHES; i++)
	{
		add_line(name, lines);
		play_on(15);
	}
	port_window_read_status(&status);
	check("follow", "a script followed for an evening has no last place", status.key_script_steps == EXPECTED_STEPS &&
		status.key_script_made == EXPECTED_STEPS && status.key_script_refused == 1);
	add_line(name, "+0 close\n+0 tap space\n");
	check("follow", "its close is the window's", play_on(1) == 0 && interrupts == 1);
	unlink(name);
}

#include "window_test_game.h"
unsigned char *volatile test_options __asm__("?g_current_game@@3PAUs_current_game@@A") = options;

/* Checks that closing during a campaign level lets the game leave the level
   and save before the program ends. The window close and program quit events
   from one click on the title bar count as one request. */
static void part_close_level(void)
{
	struct port_window_status status;
	setenv("HALO2_PORT_WINDOW_TITLE_RATE", "1", 1);
	set_game_mode(CAMPAIGN);
	play_on(2);
	push_cross();
	present();
	port_window_read_status(&status);
	check("close", "the cross in a campaign level: the window stays, and the game is asked to leave the level, which "
		"saves it", QUIT == 1 && !interrupts && status.state == PORT_WINDOW_OPEN);
	play_on(3);
	check("close", "the title says what is going on, not the frame rate",
		strstr(library.title, "saving your campaign") != NULL);
	port_window_read_status(&status);
	check("close", "and the status gives the title as it reads", strcmp(status.title, library.title) == 0);
	set_game_mode(MENUS);
	play_on(4);
	check("close", "the menus stand a while before the end", !interrupts);
	play_on(4);
	port_window_read_status(&status);
	check("close", "then the program ends, once", interrupts == 1 && status.state == PORT_WINDOW_CLOSED);
}

static void part_close_twice(void)
{
	set_game_mode(CAMPAIGN);
	play_on(1);
	push_cross();
	play_on(1);
	check("close", "the cross in a campaign level waits", !interrupts);
	push_cross();
	play_on(0.1);
	check("close", "pressed again it ends the program at once", interrupts == 1);
}

static void part_close_elsewhere(void)
{
	/* In the menus the game can close immediately. The multiplayer
	   and opening cases run in separate processes. */
	set_game_mode(MENUS);
	play_on(1);
	push_cross();
	present();
	check("close", "in the menus the cross ends the program at that frame", interrupts == 1 && !QUIT);
}

static void part_close_shared(void)
{
	set_game_mode(MULTIPLAYER);
	play_on(1);
	push_cross();
	present();
	check("close", "in a split screen game too: there is nothing to save", interrupts == 1 && !QUIT);
}

/* Checks that port_window_answer handles a close during loading when
   the game presents no new frame. */
static void part_close_loading(void)
{
	set_game_mode(MENUS);
	play_on(1);
	push_cross();
	advance_test_clock(0.1);
	check("close", "in a loading screen that shows no new frame the cross is taken by the answer within it",
		port_window_answer() == 1 && interrupts == 1);
}

static void part_close_opening(void)
{
	/* (the cross just after the window's first frame) */
	present();
	push_cross();
	present();
	check("close", "at the first frames the cross ends the program", interrupts == 1);
}

/* Advance the clock by eight hours between frames to simulate sleep.
   Check input and the frame rate on resume, then repeat while leaving
   a level and while the menus stand before the end. Sleep must not
   exhaust either timeout. */

static void part_sleep(void)
{
	struct port_window_status before, after;
	const char *name = file_of("0.5 down w\n0.6 mouse 600 0\n");
	int i, turned = 0;
	setenv("HALO2_PORT_WINDOW_TITLE_RATE", "1", 1);
	setenv("HALO2_PORT_WINDOW_KEY_SCRIPT", name, 1);
	set_game_mode(CAMPAIGN);
	play_on(3);
	port_window_read_status(&before);
	advance_test_clock(8 * 3600.0); /* (the clock of Windows goes on while the PC sleeps) */
	present();
	read_pad();
	port_window_read_status(&after);
	check("sleep", "after a night's sleep the window is open and nothing ends the game", after.state == PORT_WINDOW_OPEN &&
		!interrupts && !QUIT);
	check("sleep", "a key held before it is held after it", pad.left_y == 32767);
	for (i = 0; i < 30; i++)
	{
		present();
		read_pad();
		turned += pad.right_x > 9000 && pad.right_x < 32767;
	}
	check("sleep", "the mouse turns at its speed again, not at a night's motion at once", turned >= 28);
	play_on(2);
	port_window_read_status(&after);
	check("sleep", "the title gives the rate of the frames since, not of the night's",
		strstr(library.title, ", 0.0 frames") == NULL && after.title_updates > before.title_updates);
	push_cross();
	present();
	advance_test_clock(8 * 3600.0);
	play_on(3);
	check("sleep", "asleep while a closed level is left: it goes on being left", !interrupts && QUIT == 1);
	set_game_mode(MENUS);
	play_on(1);
	advance_test_clock(8 * 3600.0);
	play_on(3);
	check("sleep", "and asleep while the menus stand: they still stand their time", !interrupts);
	play_on(4);
	check("sleep", "before the end", interrupts == 1);
	unlink(name);
}
