/* port/checks/host/states_play.h: what a tick brings from outside, the same in every run: what a gamepad holds when
   nobody plays (states.cpp, states.py's --play), and the second random seed.

   It is worked out from the tick and the gamepad's number and from nothing else, so that every run and every build has
   the same buttons on the same ticks. A piece of play is 24 ticks long, and a number made of the piece's and the
   gamepad's says what it is: a walk one of six ways (forward the most often) or none, a turn of the view, and one thing done with a button.
   A button is let go again before its piece ends, so the next piece can press it anew. No start and no back button is
   pressed: they open the game's lists. Nothing here asks for a game, so states_play_test.cpp can look at it alone. */

#ifndef PORT_CHECKS_STATES_PLAY_H
#define PORT_CHECKS_STATES_PLAY_H

struct states_held
{
	unsigned short buttons;	/* STATES_CROUCH: the left stick pressed in; STATES_ZOOM: the right one */
	unsigned char analog[8];	/* A, B, X, Y, black, white, the left and the right trigger */
	short left_x, left_y, right_x, right_y;
};

enum { STATES_PIECE = 24, STATES_CROUCH = 0x40, STATES_ZOOM = 0x80 };

/* The game's second random seed for one part of a tick: another number for each tick and each part. The part is 0 for the
   tick's beginning, else the number that states.cpp gives it: an object's, an animation's, a sound's or a player's, or one
   of its own for the shots, the effects, the particles and the marks on the ground. */
static unsigned states_second_seed(unsigned tick, unsigned part)
{
	unsigned seed = tick * 2654435761u + part * 2246822519u;
	return seed ^ seed >> 15 ^ 0x9abcdef0u;
}

/* What the gamepad in a port (from 0) holds on a tick. The tick is the first column of states.cpp's lines, which has
   100,000 more for each beginning of a level. presses has places in analog, the right trigger four times so that it comes
   most often, and -1 for a button that is no analog one but a bit of buttons: STATES_CROUCH or STATES_ZOOM. The right
   stick, which turns the view, has one of eight positions across and one of eight up or down. */
static struct states_held states_hold(unsigned tick, unsigned port)
{
	static const short walks[10][2] = {{0, 32767}, {0, 32767}, {0, 32767}, {23000, 23000}, {-23000, 23000}, {32767, 0},
		{-32767, 0}, {0, -32767}, {0, 0}, {0, 0}};
	static const signed char presses[12] = {7, 7, 7, 7, 6, 1, 2, 3, 0, 5, -1, -1};
	struct states_held held = {0, {0, 0, 0, 0, 0, 0, 0, 0}, 0, 0, 0, 0};
	unsigned at = tick % STATES_PIECE, draw = (tick / STATES_PIECE) * 2654435761u + port * 40503u;
	int press;
	draw = (draw ^ draw >> 15) * 2246822519u;
	draw ^= draw >> 13;
	press = presses[draw % 12];
	if (press == 7)		/* the right trigger: fire, three pulls */
		held.analog[7] = at % 8 < 5 ? 255 : 0;
	else if (press == 2)	/* X: held, as a seat or a weapon asks */
		held.analog[2] = at < STATES_PIECE - 4 ? 255 : 0;
	else if (press >= 0)
		held.analog[press] = at < 6 ? 255 : 0;
	else if (at < STATES_PIECE / 2)
		held.buttons = draw >> 20 & 1 ? STATES_CROUCH : STATES_ZOOM;
	held.left_x = walks[draw / 12 % 10][0];
	held.left_y = walks[draw / 12 % 10][1];
	held.right_x = (short)((int)(draw >> 21 & 7) * 5000 - 17500);
	held.right_y = (short)((int)(draw >> 24 & 7) * 1500 - 5250);
	return held;
}

#endif
