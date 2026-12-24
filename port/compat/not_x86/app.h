/* The host owns the process. One game at a time, with a fresh image on
   each start. Serialize start, pause, resume and stop. Always stop before
   closing the library, even when the game ended on its own. */
#ifndef PORT_APP_H
#define PORT_APP_H

#include <stddef.h>
#include <stdint.h>

struct port_setting_pair
{
	const char *name, *value;
};

enum port_app_state
{
	PORT_IDLE, PORT_STARTING, PORT_RUNNING, PORT_PAUSED, PORT_STOPPING, PORT_ENDED
};

struct port_progress
{
	enum port_app_state state;
	int result;
	uint64_t frames, nanoseconds;
	unsigned stacks, mappings;
};

#ifdef __cplusplus
extern "C" {
#endif
#pragma GCC visibility push(default)
int port_start(const struct port_setting_pair *settings, size_t count);
struct port_progress port_status(void);
int port_pause(void);
int port_resume(void);
int port_stop(void);
void port_last(char *text, size_t size);
#pragma GCC visibility pop
#ifdef __cplusplus
}
#endif
#endif
