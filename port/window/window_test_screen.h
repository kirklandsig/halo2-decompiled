/* Simulate the front screen for the Linux, Windows and library tests.
   Start in play so tests can use the play map until they open a menu. */
#ifndef PORT_WINDOW_TEST_SCREEN_H
#define PORT_WINDOW_TEST_SCREEN_H

#include "window.h"

static int reported_screen = PORT_WINDOW_PLAY;

int PORT_WINDOW_CALL port_window_menu_screen(void)
{
	return reported_screen;
}

#endif
