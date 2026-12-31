/* Tests the evdev gamepad reader's cleanup at shutdown.
   The reader must hold its lock while disconnecting the pad and close both ends of the wake pipe. */
#include "app_calls.h"
#include "../../runtime/gamepad_evdev.c"
#include <assert.h>

static int disconnected;

void port_gamepad_disconnect(int port)
{
	assert(port == 2 && pthread_mutex_trylock(&port_evdev_lock) == EBUSY);
	disconnected++;
}

/* Stand-ins for the calls that a pad with a second half or a second link needs. The test pad has neither. */
void port_evdev_part(struct port_evdev_pad *pad)
{
	(void)pad;
}

void port_evdev_sync(struct port_evdev_pad *pad)
{
	assert(!pad);
}

void port_evdev_state(const struct port_evdev_pad *pad, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT],
	short sticks[4])
{
	assert(!pad);
}

void port_evdev_add_half(const struct port_evdev_pad *half, unsigned short *buttons, unsigned char analog[PORT_ANALOG_COUNT],
	short sticks[4])
{
	assert(!half);
}

int main(void)
{
	for (int i = 0; i < PORT_EVDEV_MAX; i++)
		port_evdev_pads[i].fd = -1;
	assert(!pipe(port_evdev_wake));
	/* Give the fake pad its own descriptor so closing the wake pipe cannot close it. */
	int fd = dup(port_evdev_wake[0]);
	assert(fd >= 0);
	struct port_evdev_pad *pad = port_evdev_pads;
	pad->fd = fd;
	pad->port = 2;
	pad->binds = malloc(sizeof(*pad->binds));
	assert(pad->binds);
	port_evdev_close();
	assert(fcntl(fd, F_GETFD) < 0 && pad->fd == -1 && !pad->binds && disconnected == 1);
	assert(port_evdev_wake[0] == -1 && port_evdev_wake[1] == -1);
	puts("PASS pad removed under lock and wake pipe cleared");
	return 0;
}
