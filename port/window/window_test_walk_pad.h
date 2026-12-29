/* port/window/window_test_walk_pad.h: the gamepad check that the two random
   walks share, window_test_walk.c and window_test_library_walk.c. It compares
   the gamepad with the keys and mouse button the game should see. Before it
   includes this file, each test supplies its key indices (WALK_ON, JUMP, SLOW,
   CROUCH, START), pad and broken(). */

#define MIN_RUNNING_STICK 32000 /* allow a little less than the full travel of 32767 */
#define PAD_A 0             /* of the eight analog buttons */
#define PAD_RIGHT_TRIGGER 7
#define PAD_START 0x10      /* bits of the others */
#define PAD_LEFT_STICK 0x40 /* the left stick pressed */

/* Return 1 if the gamepad matches the expected input, or report the first
   difference and return 0. Check the walk key only when the game should
   see forward movement.
   expected has 1 for each key the game should see, by its index. fire is 1 if the
   game should see the left mouse button. speed_error is the text to report when
   the stick's travel does not fit the walk key. */
static int check_walk_pad(const int *expected, int fire, const char *speed_error)
{
	if ((pad.left_y > 0) != expected[WALK_ON])
		return broken(expected[WALK_ON] ? "W is held and the game does not walk" : "W is up and the game walks on");
	if (expected[WALK_ON] && (pad.left_y < MIN_RUNNING_STICK) != expected[SLOW])
		return broken(speed_error);
	if ((pad.analog[PAD_A] == 255) != expected[JUMP])
		return broken("space and the game's A differ");
	if (((pad.buttons & PAD_LEFT_STICK) != 0) != expected[CROUCH])
		return broken("control and the left stick's press differ");
	if (((pad.buttons & PAD_START) != 0) != expected[START])
		return broken("escape and the game's start differ");
	if ((pad.analog[PAD_RIGHT_TRIGGER] == 255) != fire)
		return broken(fire ? "the left button is held and nothing shoots" :
			"the left button is up and the game shoots on");
	return 1;
}
