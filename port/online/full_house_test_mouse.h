/* port: a player who aims with the mouse itself, in the full house
   (port/window/docs/mouse_aim.md, "Aiming with the mouse itself").
   full_house_test.cpp includes this file and nothing else does.

   full_house_test.py --mouse gives a copy the settings of a PC whose first
   player has the mouse, and a window that nobody sees: the library's
   off-screen driver has it, or Wine without a display for a Windows copy.
   The test shows that window an empty picture each frame and
   moves its mouse; the port turns the view by that motion, and the game gives
   that player no help with the aim. Whether the other copies give none either
   is what the meetings of full_house_test_hits.h show. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_MOUSE_H
#define PORT_ONLINE_FULL_HOUSE_TEST_MOUSE_H

#include "../window/window.h"

/* the window library's events, as port/window's backends hand them on */
extern "C" void PORT_WINDOW_CALL port_window_on_focus(int gained);
extern "C" void PORT_WINDOW_CALL port_window_on_motion(int right, int down);

static const real MOUSE_STEP = 0.05f * 3.14159265f / 180.0f;	/* what one step of the mouse turns the view by, at the speed it has unless set */

/* Presents a black picture each frame in the map when a window is requested.
   The first picture opens the window. The test gives it focus and checks
   that the first player aims with the mouse. */
static void mouse_frame(void)
{
	enum { WIDTH = 64, HEIGHT = 48 };
	static const dword black[WIDTH * HEIGHT] = {0};
	static bool open;
	if (!port_window_wanted())
		return;
	bool shown = port_window_present(black, WIDTH, HEIGHT, WIDTH * sizeof(black[0]), PORT_WINDOW_FORMAT_LINEAR_ARGB8888) != 0;
	if (open)
		return;
	open = true;
	port_window_on_focus(1);	/* the off-screen driver gives none, and the mouse of a window without it moves nothing */
	check(shown && port_window_mouse_aims(0), "this copy's first player aims with the mouse, in a window that nobody sees");
}

/* a local player looks along a unit vector: if it aims with the mouse
   itself, the turn waits for the game's next read of the motion */
static void look_along(long local, vector3f const *along)
{
	if (!port_window_mouse_aims((int)local))
	{
		player_control_point_view(local, along);
		return;
	}
	const s_player_control_view *view = &g_player_control_globals->entries[local];
	real left = (real)atan2(along->j, along->i) - view->yaw, up = (real)asin(along->k) - view->pitch;
	left -= 6.2831853f * (real)floor(left / 6.2831853f + 0.5f);		/* the short way round */
	port_window_on_motion((int)floor(-left / MOUSE_STEP + 0.5f), (int)floor(-up / MOUSE_STEP + 0.5f));
}

#endif
