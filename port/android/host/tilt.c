/* Aiming by tilting the phone, the game's side. The app hands on how far the phone was turned (port_tilt in app.h).
   Each read of the first player's pad takes what came since the read before, as a mouse's motion is taken
   (port/window/window_player.c), and mouse_look.cpp adds it to the turn of that picture, once. So the angle does not
   depend on the frame rate, and what came in a menu is gone.
   port_android_tilt also tells the app whether the first player can look around, even with tilting off. */
#include "app_internal.h"
#include "tilt.h"
#include "../../runtime/host_settings.h"
#include <stdio.h>
#include <string.h>

/* The longest time between two reads that still counts as one slow picture. After a longer one the game was loading or
   stood still, and the turn from that time is dropped: it would make the view jump. */
#define LONGEST_PICTURE_NS 250000000u

static enum { TILT_OFF, TILT_ALWAYS, TILT_ZOOMED } mode;
static float right_scale, down_scale;     /* The player's speed, negative for a direction that is turned around. */
static float turn_right, turn_down;       /* The last read's turn until the game takes it, in radians. */
static uint64_t last_read;

/* Returns the player's tilt speed, or 1 if the setting is missing or empty.
   If a nonempty setting is not a number from 0.1 through 10, log a warning and return 1. */
static float speed_setting(void)
{
	const char *text = port_setting("HALO2_PORT_TILT_AIM_SPEED");
	if (!text)
		return 1;
	char *end;
	double speed = strtod(text, &end);
	if (!*end && speed >= 0.1 && speed <= 10)
		return speed;
	fprintf(stderr, "port app: HALO2_PORT_TILT_AIM_SPEED is not a number from 0.1 to 10; the speed is 1\n");
	return 1;
}

void port_android_tilt_settings(void)
{
	const char *wish = port_setting("HALO2_PORT_TILT_AIM");
	float speed = speed_setting();
	mode = !wish ? TILT_OFF : !strcmp(wish, "always") ? TILT_ALWAYS : !strcmp(wish, "zoomed") ? TILT_ZOOMED : TILT_OFF;
	if (wish && mode == TILT_OFF && strcmp(wish, "off"))
		fprintf(stderr, "port app: HALO2_PORT_TILT_AIM is not off, always or zoomed; it is off\n");
	right_scale = port_setting_on("HALO2_PORT_TILT_AIM_INVERT_HORIZONTAL") ? -speed : speed;
	down_scale = port_setting_on("HALO2_PORT_TILT_AIM_INVERT_VERTICAL") ? -speed : speed;
	pthread_mutex_lock(&session->input);
	session->tilt = (struct port_tilt_turn){0};
	pthread_mutex_unlock(&session->input);
	if (mode != TILT_OFF)
		fprintf(stderr, "port app: tilting aims %s, speed %g%s%s\n", mode == TILT_ALWAYS ? "always" : "while zoomed in",
			speed, right_scale < 0 ? ", left and right swapped" : "", down_scale < 0 ? ", up and down swapped" : "");
}

void port_android_tilt_read(void)
{
	if (mode == TILT_OFF)
		return;
	uint64_t now = port_monotonic_ns();
	pthread_mutex_lock(&session->input);
	struct port_tilt_turn *tilt = &session->tilt;
	int in_time = now - last_read <= LONGEST_PICTURE_NS;
	turn_right = in_time ? tilt->right * right_scale : 0;
	turn_down = in_time ? tilt->down * down_scale : 0;
	tilt->right = tilt->down = 0;
	last_read = now;
	pthread_mutex_unlock(&session->input);
}

/* Gives the turn of the game's last read of the first player's pad, once, and returns whether there is one.
   may_turn is 0 in a pause, in a menu and while a script holds the view: the turn is lost then, and the app soon lets
   the gyroscope rest. While the player is not zoomed in it stays on, ready for the zoom.
   Whatever the settings say, the app learns here whether the player can look around (may_look in app.h). */
int port_android_tilt(int may_turn, int zoomed, float *right, float *down)
{
	pthread_mutex_lock(&session->input);
	int turns = may_turn && (mode == TILT_ALWAYS || (mode == TILT_ZOOMED && zoomed));
	*right = turns ? turn_right : 0;
	*down = turns ? turn_down : 0;
	turn_right = turn_down = 0;
	session->tilt.may_look = may_turn;
	if (may_turn)
	{
		session->tilt.played = 1;
		session->tilt.wanted = mode != TILT_OFF;
	}
	pthread_mutex_unlock(&session->input);
	return *right != 0 || *down != 0;
}
