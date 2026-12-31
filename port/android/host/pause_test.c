/* A pause keeps our place. Repeating it must not need another frame.
   Returning wakes the same game, and ending wakes it even during a load.
   clang -O2 -DPORT_APP port/android/host/pause_test.c -pthread -o build/pause_test && build/pause_test */
#include "../../compat/not_x86/app.c"
#include <assert.h>
#include "../../window/window_test_search.h"

struct port_session *session = &app;
int finishing;
static jmp_buf ended;
static int loading, drained, closes;
static pthread_mutex_t gate = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t reached = PTHREAD_COND_INITIALIZER;

_Noreturn void port_leave(void) { abort(); }
_Noreturn void port_app_exit(int status) { longjmp(ended, 1); }
void port_window_on_close(void)
{
	pthread_mutex_lock(&gate);
	closes++;
	pthread_cond_signal(&reached);
	pthread_mutex_unlock(&gate);
}
void sound_lock_and_mix(void) {}
void sound_unlock(void) {}
int port_host_saves_rest(void) { return -1; }
void port_app_drain(void)
{
	pthread_mutex_lock(&gate);
	drained = 1;
	pthread_cond_signal(&reached);
	pthread_mutex_unlock(&gate);
}
#include "../../compat/not_x86/app_clock.h"

/* Stand in for the level loader, then run a real frame each time the
   control thread asks for a pause or stop. */
static int game(struct port_session *host, port_init *starts, size_t count)
{
	if (setjmp(ended))
		return 0;
	pthread_mutex_lock(&host->lock);
	while (loading && !host->stop)
		pthread_cond_wait(&host->changed, &host->lock);
	host->progress.state = PORT_RUNNING;
	pthread_cond_broadcast(&host->changed);
	for (;;)
	{
		while (!host->pause && !host->stop)
			pthread_cond_wait(&host->changed, &host->lock);
		pthread_mutex_unlock(&host->lock);
		port_app_frame();
		pthread_mutex_lock(&host->lock);
	}
}

port_entry port_load(port_init **starts, size_t *count)
{
	*starts = NULL;
	*count = 0;
	return game;
}
void port_unload(void) {}

static void finish_load(void)
{
	pthread_mutex_lock(&app.lock);
	loading = 0;
	pthread_cond_broadcast(&app.changed);
	while (app.progress.state == PORT_STARTING)
		pthread_cond_wait(&app.changed, &app.lock);
	pthread_mutex_unlock(&app.lock);
}

static void *two_pauses(void *unused)
{
	assert(!port_pause() && !port_pause());
	return unused;
}

/* Request a pause before loading ends. Keep a write in flight until
   the game reaches the drain. The UI queues another pause on the same
   control thread, just as Play serializes control calls. */
static void pause_during_load(void)
{
	pthread_t control;
	loading = 1;
	assert(!port_start(NULL, 0));
	port_app_output_begin();
	assert(!pthread_create(&control, NULL, two_pauses, NULL));
	pthread_mutex_lock(&app.lock);
	while (!app.pause)
		pthread_cond_wait(&app.changed, &app.lock);
	pthread_mutex_unlock(&app.lock);
	finish_load();
	pthread_mutex_lock(&gate);
	while (!drained)
		pthread_cond_wait(&reached, &gate);
	pthread_mutex_unlock(&gate);
	assert(port_status().state != PORT_PAUSED);
	port_app_output_end();
	assert(!pthread_join(control, NULL));
	assert(port_status().state == PORT_PAUSED && port_status().frames == 1);
	assert(!port_close());
	pthread_mutex_lock(&gate);
	while (!closes)
		pthread_cond_wait(&reached, &gate);
	pthread_mutex_unlock(&gate);
	assert(!port_stop() && closes == 1);
	puts("PASS two pause requests during a load, an active write and close while paused");
}

enum action { loaded, pause_game, resume_game, stop };
static const char *const names[] = {"loaded", "pause", "resume", "stop"};

static const char *replay(struct path p, unsigned *key)
{
	loading = 1;
	int paused = 0, stopped = 0;
	unsigned frames = 0;
	assert(!port_start(NULL, 0));
	for (int i = 0; i < p.length; i++)
	{
		int action = p.steps[i];
		if (action == stop)
		{
			stopped = 1;
			break;
		}
		if (loading && action == loaded)
			finish_load();
		else if (!loading && action == pause_game)
		{
			if (port_pause())
				return "pause refused";
			frames += !paused;
			paused = 1;
		}
		else if (!loading && action == resume_game)
		{
			if (port_resume())
				return "resume refused";
			paused = 0;
		}
		struct port_progress s = port_status();
		if (s.state != (loading ? PORT_STARTING : paused ? PORT_PAUSED : PORT_RUNNING) || s.frames != frames)
			return "game lost its place";
		if (paused && s.nanoseconds != port_status().nanoseconds)
			return "clock advanced during pause";
	}
	*key = stopped ? 100 : loading + 2 * paused + 4 * frames;
	if (port_stop() || port_status().state != PORT_ENDED)
		return "stop failed";
	return NULL;
}

int main(void)
{
	pause_during_load();
	return search(names, sizeof names / sizeof *names, 9, replay);
}
