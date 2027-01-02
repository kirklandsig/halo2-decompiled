/* The host and the game image share one session. The host keeps
   the session alive so it can read the final status and log after
   unloading the image. On Android the input lock also guards pending drags and tilt. */
#ifndef PORT_APP_INTERNAL_H
#define PORT_APP_INTERNAL_H
#include "app.h"
#include "app_calls.h"
#include "app_space.h"
#include "../../runtime/monotonic.h"
#include <pthread.h>
#include <sys/types.h>
#include <time.h>

#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
#include "../../android/host/screen.h"
enum { PORT_PAD_SLOTS = 4 };
struct port_pad_slot
{
	int connected;
	struct port_pad_state state;
	struct port_motors motors;
};
/* A drag waits for a read, then for aim assist. A controller taking over clears both. */
struct port_drag { float right, down; };
/* How far the phone was turned since the game's last read of the first
   pad, in radians, and whether the first player can look around.
   may_look is 1 if the last picture let the player turn the view, or 2 when
   touch Fire fires both weapons. Each picture that lets the player turn the
   view sets played. The app's side clears it and notes the time in
   played_at (in_play in app.c), since the game's clocks stop in a pause.
   wanted is 1 if the player's settings ask for tilting. */
struct port_tilt_turn
{
	float right, down;
	struct port_drag pending_drag, read_drag;
	int may_look, played, wanted;
	uint64_t played_at;
};
#endif

enum { PORT_APP_FAILURE = 125, PORT_APP_DISPLAY_FAILURE = 126 };
enum { PORT_LOG_TAIL_BYTES = 4096, PORT_KEPT_SOUND_BYTES = 512, PORT_KEPT_FILMS_BYTES = 2560,
	PORT_KEPT_PACKS_BYTES = PORT_LAST_BYTES - PORT_LOG_TAIL_BYTES - PORT_KEPT_SOUND_BYTES - PORT_KEPT_FILMS_BYTES };

struct port_session
{
	pthread_mutex_t lock; /* Progress, pause, close and stop requests, clocks and log. */
	pthread_cond_t changed;
	struct port_progress progress;
	int pause, close, stop, worker_failed; /* close: asked for once, and it stays */
	/* All times are in nanoseconds. A zero pause_start means the clocks are not frozen. */
	uint64_t began, pause_start, paused_wall_time, paused_duration;
	char last[PORT_LOG_TAIL_BYTES]; /* the end of the game's log */
	struct port_kept_lines /* its lines that are to stay (port_app_keep) */
	{
		char sound[PORT_KEPT_SOUND_BYTES], films[PORT_KEPT_FILMS_BYTES], packs[PORT_KEPT_PACKS_BYTES];
	} kept;
	char **settings;
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
	port_show *show;
	port_driver_answers *driver_answers;
	pthread_mutex_t input; /* Pads, motors, taps during films and the phone's turn. */
	struct port_pad_slot pads[PORT_PAD_SLOTS];
	int film, tap;
	struct port_tilt_turn tilt;
#endif
};

typedef void (*port_init)(int, char **, char **);
typedef int (*port_entry)(struct port_session *, port_init *, size_t);
port_entry port_load(port_init **starts, size_t *count);
void port_unload(void);
_Noreturn void port_load_failed(const char *why);

extern struct port_session *session;
extern int finishing;
extern uintptr_t port_app_heap;
extern size_t port_stack_peak;
extern size_t port_heap_bytes;
void *port_app_mmap(void *, size_t, int, int, int, off_t);
int port_app_munmap(void *, size_t);
int port_app_mprotect(void *, size_t, int);
void port_request_end(int status);
_Noreturn void port_leave(void);
int port_run(void *(*start)(void *));
int port_app_pthread_create(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
void *port_app_malloc(size_t);
void port_app_free(void *);
#endif
