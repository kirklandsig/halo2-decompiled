#include "app.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static struct port_progress status;
static int connected;

int port_start(const struct port_setting_pair *files, size_t count)
{
	assert(count == 3);
	assert(!strcmp(files[0].name, "HALO2_PORT_DRIVE_D") && !strcmp(files[0].value, "/game/🎮"));
	assert(!strcmp(files[1].name, "HALO2_PORT_ROOT") && !strcmp(files[1].value, "/saves"));
	assert(!strcmp(files[2].value, "off"));
	status.state = PORT_RUNNING;
	return 0;
}

struct port_progress port_status(void) { return status; }
int port_film(int tap) { assert(tap == 1); return status.state == PORT_RUNNING; }
int port_pause(void) { assert(status.state == PORT_RUNNING); status.state = PORT_PAUSED; return 0; }
int port_resume(void) { assert(status.state == PORT_PAUSED); status.state = PORT_RUNNING; return 0; }
int port_stop(void)
{
	assert(status.state == PORT_RUNNING);
	status.state = PORT_ENDED;
	status.result = 2;
	return 0;
}

void port_pad(unsigned slot, const struct port_pad_state *pad)
{
	assert(slot == 2);
	connected = pad != NULL;
	if (pad)
	{
		assert(pad->buttons == 5 && pad->analog[0] == 255 && pad->analog[4] == 255);
		assert(pad->analog[6] == 128 && pad->analog[7] == 255);
		assert(!pad->left_x && pad->left_y == 32767 && pad->right_x == -32768 && pad->right_y == -32768);
	}
}

struct port_motors port_rumble(unsigned slot)
{
	assert(slot == 2);
	return (struct port_motors){0, connected ? 65535 : 0};
}

void port_last(char *text, size_t size)
{
	snprintf(text, size, "Private user\nport link: game data: /Private user/maps\ngraphics: /Private/file\n"
		"sound: Private" "\x40" "example.org\nport app: no room for fixed place 0x1+2 (/Private file)\n"
		"low map (hex start+bytes) 123+abc\nport app: ended with status 2\n");
}
