/* port/checks/states_play_test.cpp: tests host/states_play.h: the gamepads that play by the tick, and the second random
   seed. states_test.py builds and runs it, and knows the seed's line by the words "second seed".
   A line for each question; the exit status is the number of wrong answers. */

#include "host/states_play.h"

#include <stdio.h>
#include <string.h>

static int wrong;

static void answer(int right, const char *what)
{
	printf("%s %s\n", right ? "right" : "WRONG", what);
	wrong += !right;
}

int main(void)
{
	enum { TICKS = 24000 };
	int same = 1, no_lists = 1, let_go = 1, apart = 0, pressed[10] = {0}, walked = 0, stood = 0, i;	/* pressed: the eight of states_held.analog, then crouch and zoom */
	unsigned tick, port;
	for (port = 0; port < 4; port++)
		for (tick = 0; tick < TICKS; tick++)
		{
			struct states_held held = states_hold(tick, port), again = states_hold(tick, port), other = states_hold(tick, (port + 1) % 4);
			same &= !memcmp(&held, &again, sizeof(held));
			apart += memcmp(&held, &other, sizeof(held)) != 0;
			no_lists &= !(held.buttons & ~(STATES_CROUCH | STATES_ZOOM));
			for (i = 0; i < 8; i++)
			{
				pressed[i] += held.analog[i] != 0;
				let_go &= tick % STATES_PIECE != STATES_PIECE - 1 || !held.analog[i];
			}
			let_go &= tick % STATES_PIECE != STATES_PIECE - 1 || !held.buttons;
			pressed[8] += held.buttons == STATES_CROUCH;
			pressed[9] += held.buttons == STATES_ZOOM;
			walked += held.left_x || held.left_y;
			stood += !held.left_x && !held.left_y;
		}
	answer(same, "a tick has the same buttons whenever it is asked");
	answer(no_lists, "neither start nor back is pressed");
	answer(let_go, "every button is let go before its piece ends");
	answer(apart > 4 * TICKS / 2, "two gamepads play differently");
	/* (black, the fifth, has no use in play but the light's, which white has) */
	for (i = 0; i < 10; i++)
		if (i != 4 && !pressed[i])
			break;
	answer(i == 10 && !pressed[4], "every button of play comes, and none beside them");
	/* 100000 is what each new beginning adds to the tick's number (STATES_BEGINNING in host/states.cpp) */
	for (tick = 0, same = 1, apart = 0; tick < TICKS; tick++)
	{
		same &= states_second_seed(tick, 7) == states_second_seed(tick, 7);
		apart += states_second_seed(tick, 7) != states_second_seed(tick + 1, 7) && states_second_seed(tick, 7) != states_second_seed(tick, 8) &&
			states_second_seed(tick, 7) != states_second_seed(tick + 100000, 7);
	}
	answer(same && apart == TICKS, "a part of a tick has the same second seed whenever it is asked, and another one than the ticks and parts round it");
	answer(walked > stood && stood > 0, "a gamepad walks more than it stands");
	return wrong;
}
