/* port/runtime/gamepad_evdev_rumble.c: the motors of a gamepad on Linux. The
   kernel plays an effect that is given to the device once and is changed,
   started and stopped from then on. */

#define _GNU_SOURCE
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "gamepad_evdev.h"
#include "monotonic.h"

#define PORT_EVDEV_EFFECT_LENGTH_MS 32767  /* linux/input.h leaves longer durations unspecified */
#define PORT_EVDEV_RUMBLE_REFRESH_MS 30000 /* a speed held so long is sent again, before the effect ends */
#define PORT_EVDEV_RUMBLE_REFUSALS 3       /* so many in a row, and the gamepad is left without rumble */

/* whether a stream takes rumble: open for writing (the start and stop of
   an effect are events written to the device) and a device that reports
   FF_RUMBLE */
int port_evdev_takes_rumble(int fd)
{
	unsigned char effects[FF_MAX / 8 + 1];
	int flags = fcntl(fd, F_GETFL);
	if (flags < 0 || (flags & O_ACCMODE) == O_RDONLY)
		return 0;
	memset(effects, 0, sizeof(effects));
	if (ioctl(fd, EVIOCGBIT(EV_FF, sizeof(effects)), effects) < 0)
		return 0;
	return port_bit(effects, FF_RUMBLE);
}

/* Starts the gamepad's effect at the two speeds, or stops it when both are 0:
   whether the device took it. Called with the lock */
static int port_evdev_effect(struct port_evdev_pad *pad, unsigned short left, unsigned short right)
{
	struct input_event play;
	if (left || right)
	{
		struct ff_effect effect;
		memset(&effect, 0, sizeof(effect));
		effect.type = FF_RUMBLE;
		effect.id = (short)pad->effect; /* -1: a new effect; else that one changed */
		effect.u.rumble.strong_magnitude = left;
		effect.u.rumble.weak_magnitude = right;
		effect.replay.length = PORT_EVDEV_EFFECT_LENGTH_MS;
		if (ioctl(pad->fd, EVIOCSFF, &effect) < 0)
		{
			if (pad->effect < 0)
				return 0;
			/* the kernel may no longer have that one: a new one */
			effect.id = -1;
			if (ioctl(pad->fd, EVIOCSFF, &effect) < 0)
				return 0;
		}
		pad->effect = effect.id;
	}
	else if (pad->effect < 0)
		return 1; /* nothing was started */
	memset(&play, 0, sizeof(play));
	play.type = EV_FF;
	play.code = (unsigned short)pad->effect;
	play.value = left || right;
	return write(pad->fd, &play, sizeof(play)) == (ssize_t)sizeof(play);
}

/* Sends each gamepad that takes rumble the motor speeds the game requests
   when they change or need refreshing before the effect ends. The backend's
   thread calls it. So does input.c, to stop every motor
   (port_gamepad_stop_rumble), and when the player goes to another program or
   comes back (port_gamepad_away). */
void PORT_HOST_CALL port_evdev_send_rumble(void)
{
	long long now = port_monotonic_ms();
	int i;
	pthread_mutex_lock(&port_evdev_lock);
	for (i = 0; i < PORT_EVDEV_MAX; i++)
	{
		struct port_evdev_pad *pad = &port_evdev_pads[i];
		unsigned short left = 0, right = 0;
		if (pad->fd < 0 || !pad->rumble)
			continue;
		port_gamepad_rumble(pad->port, &left, &right);
		if (left == pad->sent_left && right == pad->sent_right &&
			(!(left || right) || now - pad->sent_at < PORT_EVDEV_RUMBLE_REFRESH_MS))
			continue;
		if (port_evdev_effect(pad, left, right))
		{
			pad->sent_left = left;
			pad->sent_right = right;
			pad->sent_at = now;
			pad->refused = 0;
		}
		else if (++pad->refused >= PORT_EVDEV_RUMBLE_REFUSALS)
		{
			pad->rumble = 0;
			fprintf(stderr, "port runtime: gamepads: the gamepad in port %d refused its motor speeds %d times in a row; "
				"no rumble for it from now on\n", pad->port + 1, pad->refused);
		}
	}
	pthread_mutex_unlock(&port_evdev_lock);
}
