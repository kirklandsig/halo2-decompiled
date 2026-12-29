/* port/runtime/gamepad_first_test.cpp tests how input.c chooses player one.
   The keyboard and gamepad claim ports in the order they arrive. When
   both are present, the first Start or A press at the title can swap
   their places in the game's order. If the first port is empty, the
   keyboard in the second port stays there.
   The test supplies both devices and reads all four ports as the game
   does. Start at main to find the test for each HALO2_PORT_TEST_MODE.
   Each mode runs separately because the first press can happen only
   once. Read picture to see how the game reads the ports in its own
   order. g_keyboard and g_gamepad keep the ports the devices claim.

     keyboard-first  the keyboard came first, and the gamepad is pressed first
     gamepad-first   the gamepad came first, and a key is tapped first
     same            the gamepad came first, and is pressed first
     away            the gamepad is pressed for another program, then a key here
     alone           the keyboard plays by itself, and a gamepad comes long after
     gone            the gamepad came first, and is pulled out before any press
     unknown         the gamepad comes with start held, unknown to the game yet */

#include "test.h"
#include "test_root.h"
#include "host_input.h"

enum { START = 0x10, BACK = 0x20 }; /* bits of a gamepad's buttons */

static const BYTE g_none[8] = {0};
static int g_keyboard, g_gamepad;  /* their ports */
static WORD g_keys;                /* the keys held, as the gamepad they stand for */
static HANDLE g_open[4];           /* the game's four gamepads, */
static WORD g_read[4];             /* and the buttons it read last */
static DWORD g_came, g_went;

/* the window's call before each read of its port */
static void PORT_HOST_CALL give_keys(int port)
{
	port_gamepad_lend(port, g_keys, g_none, 0, 0, 0, 0);
}

static void plug_keyboard_in()
{
	g_keyboard = port_gamepad_claim();
	port_gamepad_port_calls(g_keyboard, give_keys);
	give_keys(g_keyboard);
}

static void plug_gamepad_in()
{
	g_gamepad = port_gamepad_claim();
	port_gamepad_device(g_gamepad);
}

static void gamepad_is(WORD buttons)
{
	port_gamepad_set_state(g_gamepad, buttons, g_none, 0, 0, 0, 0);
}

/* Reads the four ports as the game does once a picture, which is one frame.
   g_came and g_went get who came and who went, a bit for each of the game's
   ports. g_read gets the buttons of each port */
static void picture()
{
	g_came = g_went = 0;
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_came, &g_went);
	for (DWORD i = 0; i < 4; i++)
	{
		XINPUT_STATE state;
		if (g_went >> i & 1 && g_open[i])
		{
			XInputClose(g_open[i]);
			g_open[i] = NULL;
		}
		if (g_came >> i & 1)
			g_open[i] = XInputOpen(XDEVICE_TYPE_GAMEPAD, i, XDEVICE_NO_SLOT, NULL);
		g_read[i] = g_open[i] && SUCCEEDED(XInputGetState(g_open[i], &state)) ? state.Gamepad.wButtons : 0;
	}
}

/* whether the game's last picture had these buttons down, and nothing else */
static bool reads_are(WORD first, WORD second)
{
	return g_read[0] == first && g_read[1] == second && !g_read[2] && !g_read[3];
}

static bool next_reads_are(WORD first, WORD second)
{
	picture();
	return reads_are(first, second);
}

static void test_keyboard_first()
{
	XINPUT_FEEDBACK feedback = {0};
	WORD left = 0, right = 0;
	plug_keyboard_in();
	picture();
	plug_gamepad_in();
	gamepad_is(BACK);
	picture();
	TEST_CHECK("XGetDeviceChanges", "the keyboard is first, and a gamepad that comes later second",
		g_keyboard == 0 && g_gamepad == 1 && g_came == (1u << 1));
	bool good = reads_are(0, 0) && next_reads_are(0, 0) && port_gamepad_seat(g_gamepad) == 1;
	g_keys = BACK;
	good = next_reads_are(BACK, 0) && good;
	g_keys = 0;
	gamepad_is(0);
	TEST_CHECK("XInputGetState", "a button that does not open the title chooses nothing", good && next_reads_are(0, 0) && port_gamepad_seat(g_gamepad) == 1);
	gamepad_is(START);
	TEST_CHECK("XInputGetState", "its start is the first press: the game reads it from its first gamepad, and nothing from before", next_reads_are(START, 0) &&
		port_gamepad_seat(g_gamepad) == 0 && port_gamepad_seat(g_keyboard) == 1);
	gamepad_is(0);
	good = next_reads_are(0, 0);
	g_keys = BACK;
	TEST_CHECK("XInputGetState", "and a key from its second", good && next_reads_are(0, BACK));
	g_keys = 0;
	feedback.Rumble.wLeftMotorSpeed = 700;
	XInputSetState(g_open[0], &feedback);
	port_gamepad_rumble(g_gamepad, &left, &right);
	TEST_CHECK("XInputSetState", "the first one's motors are that gamepad's", left == 700 && right == 0);
	port_gamepad_disconnect(g_gamepad);
	picture();
	TEST_CHECK("XGetDeviceChanges", "pulled out it is the first one that is gone", g_went == (1u << 0) && !g_came);
	plug_gamepad_in();
	picture();
	TEST_CHECK("XGetDeviceChanges", "and it comes back there", g_came == (1u << 0) && !g_went && g_gamepad == 1);
	const int third = port_gamepad_claim();
	if (third == 2)
		picture();
	TEST_CHECK("XGetDeviceChanges", "a further gamepad is the third", third == 2 && g_came == (1u << 2));
}

static void test_gamepad_first()
{
	plug_gamepad_in();
	plug_keyboard_in();
	picture();
	TEST_CHECK("XGetDeviceChanges", "a gamepad that was there before the keyboard is first",
		g_gamepad == 0 && g_keyboard == 1 && g_came == ((1u << 0) | (1u << 1)));
	port_gamepad_set_state(g_gamepad, 0, g_none, 30000, 0, 0, 0);
	port_gamepad_film(1);
	g_keys = START;
	TEST_CHECK("port_gamepad_film", "a press while a film is shown reaches the game where it is", next_reads_are(0, START));
	g_keys = 0;
	bool good = next_reads_are(0, 0);
	port_gamepad_film(0);
	TEST_CHECK("port_gamepad_film", "and chooses nothing, nor does a stick", good && next_reads_are(0, 0) && port_gamepad_seat(g_gamepad) == 0);
	/* (a tap that is over before the game reads) */
	port_gamepad_lend(g_keyboard, START, g_none, 0, 0, 0, 0);
	port_gamepad_lend(g_keyboard, 0, g_none, 0, 0, 0, 0);
	good = next_reads_are(START, 0);
	TEST_CHECK("XInputGetState", "a key's tap is the first press, and the game reads it once, from its first gamepad", good && next_reads_are(0, 0));
	gamepad_is(START);
	TEST_CHECK("XInputGetState", "the gamepad is the second from then on", next_reads_are(0, START) && port_gamepad_seat(g_gamepad) == 1);
}

static void test_first_gamepad_stays_first()
{
	plug_gamepad_in();
	plug_keyboard_in();
	gamepad_is(START); /* (it is down before the game knows of anybody) */
	picture();
	bool good = reads_are(START, 0);
	gamepad_is(0);
	good = next_reads_are(0, 0) && good;
	g_keys = START;
	TEST_CHECK("XInputGetState", "whoever is first and presses first stays it", good && next_reads_are(0, START) && port_gamepad_seat(g_gamepad) == 0);
}

static void test_away()
{
	plug_keyboard_in();
	plug_gamepad_in();
	picture();
	port_gamepad_away(1u << g_gamepad);
	gamepad_is(START);
	bool good = next_reads_are(0, 0) && next_reads_are(0, 0);
	port_gamepad_away(0);
	good = next_reads_are(0, 0) && good;
	TEST_CHECK("port_gamepad_away", "a press for another program chooses nothing", good && port_gamepad_seat(g_gamepad) == 1);
	gamepad_is(0);
	picture();
	g_keys = START;
	good = next_reads_are(START, 0);
	g_keys = 0;
	picture();
	gamepad_is(START);
	TEST_CHECK("XInputGetState", "a key after it does", good && next_reads_are(0, START));
}

static void test_alone()
{
	plug_keyboard_in();
	picture();
	g_keys = START;
	bool good = next_reads_are(START, 0);
	g_keys = 0;
	picture();
	plug_gamepad_in();
	picture();
	gamepad_is(START);
	TEST_CHECK("XInputGetState", "a gamepad that comes to a player who has begun is the second", good && next_reads_are(0, START) &&
		port_gamepad_seat(g_keyboard) == 0);
}

static void test_gone()
{
	plug_gamepad_in();
	plug_keyboard_in();
	picture();
	port_gamepad_disconnect(g_gamepad);
	picture();
	g_keys = START;
	bool good = next_reads_are(0, START);
	g_keys = 0;
	picture();
	plug_gamepad_in();
	picture();
	gamepad_is(START);
	TEST_CHECK("XInputGetState", "the keyboard plays where it is, and the gamepad has its place when it is back", good && next_reads_are(START, 0));
}

/* it comes, with start held, right after the game was told who is there */
static void test_unknown()
{
	XINPUT_STATE state;
	plug_keyboard_in();
	picture();
	XGetDeviceChanges(XDEVICE_TYPE_GAMEPAD, &g_came, &g_went);
	plug_gamepad_in();
	gamepad_is(START);
	bool good = SUCCEEDED(XInputGetState(g_open[0], &state)) && !state.Gamepad.wButtons && port_gamepad_seat(g_gamepad) == 1;
	picture();
	good = good && g_came == (1u << 1);
	TEST_CHECK("XGetDeviceChanges", "one that the game does not know yet is made known first, and then has the first place", good &&
		(reads_are(START, 0) || next_reads_are(START, 0)) && port_gamepad_seat(g_keyboard) == 1 && g_open[1]);
}

int main()
{
	const char *mode = getenv("HALO2_PORT_TEST_MODE");
	test_own_root();
	if (!mode || test_same(mode, "keyboard-first"))
		test_keyboard_first();
	else if (test_same(mode, "gamepad-first"))
		test_gamepad_first();
	else if (test_same(mode, "same"))
		test_first_gamepad_stays_first();
	else if (test_same(mode, "away"))
		test_away();
	else if (test_same(mode, "alone"))
		test_alone();
	else if (test_same(mode, "gone"))
		test_gone();
	else if (test_same(mode, "unknown"))
		test_unknown();
	else
		TEST_CHECK("XInputGetState", "HALO2_PORT_TEST_MODE names one of the starts above", false);
	printf("done %s\n", test_failures ? "with failures" : "ok");
	return test_failures != 0;
}
