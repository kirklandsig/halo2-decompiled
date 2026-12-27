/* Both walk tests compare the gamepad with the keys and mouse button
   the game should see. Each test supplies its key indices, pad and broken(). */

#define MIN_RUNNING_STICK 32000 /* allow a little less than the full travel of 32767 */
#define PAD_A 0             /* of the eight analog buttons */
#define PAD_RIGHT_TRIGGER 7
#define PAD_START 0x10      /* bits of the others */
#define PAD_LEFT_STICK 0x40 /* the left stick pressed */

/* Return 1 if all six controls match, or report the first difference. */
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
