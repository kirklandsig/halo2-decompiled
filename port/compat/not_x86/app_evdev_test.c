/* A concurrent gamepad read must see either the live stream or no pad. */
#include "app_calls.h"
#include "../../runtime/gamepad_evdev.c"
#include <assert.h>

static int disconnected;

void port_gamepad_disconnect(int port)
{
	assert(port == 2 && pthread_mutex_trylock(&port_evdev_lock) == EBUSY);
	disconnected++;
}

/* gamepad_evdev_halves.c's: this pad is a whole one */
void port_evdev_part(struct port_evdev_pad *pad)
{
	(void)pad;
}

int main(void)
{
	for (int i = 0; i < PORT_EVDEV_MAX; i++)
		port_evdev_pads[i].fd = -1;
	assert(!pipe(port_evdev_wake));
	int fd = dup(port_evdev_wake[0]);
	assert(fd >= 0);
	struct port_evdev_pad *pad = port_evdev_pads;
	pad->fd = fd;
	pad->port = 2;
	pad->binds = malloc(sizeof(*pad->binds));
	port_evdev_close();
	assert(fcntl(fd, F_GETFD) < 0 && pad->fd == -1 && !pad->binds && disconnected == 1);
	assert(port_evdev_wake[0] == -1 && port_evdev_wake[1] == -1);
	puts("PASS pad removed under lock and wake pipe cleared");
	return 0;
}
