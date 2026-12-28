/* Starts, pauses and stops the game inside an app. app.h declares the calls.
   Start with port_start, then follow start_monitor to run_game. The monitor thread loads
   the game below 4 GB, runs it and unloads it. It owns the game's image from load to unload.
   Status and log readers use only the session, which stays alive after the image is gone.
   The Android calls at the end handle gamepads, taps during films and controller vibration. */
#define _GNU_SOURCE
#include "app_internal.h"
#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __ANDROID__
#include <android/log.h>
#endif

static struct port_session app = {
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
	.input = PTHREAD_MUTEX_INITIALIZER, .show = port_android_show, .driver_answers = port_android_screen_driver,
#endif
	.lock = PTHREAD_MUTEX_INITIALIZER, .changed = PTHREAD_COND_INITIALIZER
};
static pthread_t monitor;
static int started;
static jmp_buf failed;

_Noreturn void port_load_failed(const char *why)
{
	pthread_mutex_lock(&app.lock);
	snprintf(app.last, sizeof(app.last), "port loader: %s", why);
	pthread_mutex_unlock(&app.lock);
#ifdef __ANDROID__
	__android_log_print(ANDROID_LOG_ERROR, "halo2-port", "port loader: %s", why);
#endif
	longjmp(failed, 1);
}

#ifdef __ANDROID__
/* Records a display error and asks the game to stop at the normal frame boundary.
   Otherwise a permanent display failure leaves the game running behind a black screen. */
void port_surface_error(const char *what, int code)
{
	pthread_mutex_lock(&app.lock);
	char line[256];
	size_t length = strlen(app.last);
	snprintf(line, sizeof(line), "\nwindow: %s (%d)\n", what, code);
	size_t keep = sizeof(app.last) - strlen(line) - 1;
	if (length > keep)
		memmove(app.last, app.last + length - keep, keep + 1);
	strcat(app.last, line);
	app.progress.result = PORT_APP_DISPLAY_FAILURE;
	app.stop = 1;
	pthread_cond_broadcast(&app.changed);
	pthread_mutex_unlock(&app.lock);
}
#endif

static void clear_settings(void)
{
	if (app.settings)
		for (size_t i = 0; app.settings[i]; i++)
			free(app.settings[i]);
	free(app.settings);
	app.settings = NULL;
}

static int launch(void)
{
	port_init *starts;
	size_t count;
	if (setjmp(failed))
		return PORT_APP_FAILURE;
	port_entry run = port_load(&starts, &count);
	return run(&app, starts, count);
}

static void *run_game(void *unused)
{
	int result = launch();
	port_unload();
	clear_settings();
	pthread_mutex_lock(&app.lock);
	app.progress.result = result;
	app.progress.state = PORT_ENDED;
	pthread_cond_broadcast(&app.changed);
	pthread_mutex_unlock(&app.lock);
	return unused;
}

/* Build a null-terminated environment for the new image. On failure
   clear_settings can free the partially filled array. */
static int copy_settings(const struct port_setting_pair *settings, size_t count)
{
	app.settings = count < SIZE_MAX / sizeof(char *) ? calloc(count + 1, sizeof(char *)) : NULL;
	if (!app.settings || (count && !settings))
		return 0;
	for (size_t i = 0; i < count; i++)
	{
		const char *name = settings[i].name;
		char *line;
		if (!name || !*name || strchr(name, '=') || !settings[i].value ||
			asprintf(&line, "%s=%s", name, settings[i].value) < 0)
			return 0;
		app.settings[i] = line;
	}
	return 1;
}

/* Returns true if it copies the game's settings and starts the monitor thread.
   The thread loads the game separately. The caller holds the lock. */
static int start_monitor(const struct port_setting_pair *settings, size_t count)
{
	if (!copy_settings(settings, count))
		return 0;
	app.progress = (struct port_progress){.state = PORT_STARTING};
	app.last[0] = app.kept.sound[0] = app.kept.films[0] = app.kept.packs[0] = 0;
	app.pause = app.stop = app.worker_failed = 0;
	app.began = port_monotonic_ns();
	app.pause_start = app.paused_duration = 0;
	return !pthread_create(&monitor, NULL, run_game, NULL);
}

int port_start(const struct port_setting_pair *settings, size_t count)
{
	int result = -1;
	pthread_mutex_lock(&app.lock);
	if (started)
		snprintf(app.last, sizeof(app.last), "port app: call port_stop before another start");
	else if (start_monitor(settings, count))
	{
		started = 1;
		result = 0;
	}
	else
	{
		clear_settings();
		snprintf(app.last, sizeof(app.last), "port app: invalid settings or no room for a start");
		app.progress = (struct port_progress){.state = PORT_ENDED, .result = PORT_APP_FAILURE};
	}
#ifdef __ANDROID__
	if (result)
		__android_log_print(ANDROID_LOG_ERROR, "halo2-port", "%s", app.last);
#endif
	pthread_mutex_unlock(&app.lock);
	return result;
}

struct port_progress port_status(void)
{
	pthread_mutex_lock(&app.lock);
	struct port_progress progress = app.progress;
	if (progress.state != PORT_IDLE && progress.state != PORT_ENDED)
		progress.nanoseconds = (app.pause_start ? app.pause_start : port_monotonic_ns()) - app.began - app.paused_duration;
	pthread_mutex_unlock(&app.lock);
	return progress;
}

#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
/* Forgets the phone's turn, so that none from before a pause or in it moves the view afterwards.
   The game asks for the next one itself. */
static void forget_tilt(void)
{
	pthread_mutex_lock(&app.input);
	app.tilt = (struct port_tilt_turn){0};
	pthread_mutex_unlock(&app.input);
}
#else
/* Only a phone is turned. */
static void forget_tilt(void) {}
#endif

/* Requests a pause or a resume and returns zero when the game reaches the requested state.
   Returns -1 if the game has not started, a stop is requested or the game ends.
   The game acknowledges a pause at a frame boundary. The host serializes control calls. */
static int set_paused(int pause)
{
	if (!pause)
		forget_tilt();
	pthread_mutex_lock(&app.lock);
	if (!started || app.stop || app.progress.state == PORT_ENDED)
	{
		pthread_mutex_unlock(&app.lock);
		return -1;
	}
	app.pause = pause;
	pthread_cond_broadcast(&app.changed);
	while (!app.stop && app.progress.state != PORT_ENDED && (app.progress.state == PORT_PAUSED) != pause)
		pthread_cond_wait(&app.changed, &app.lock);
	int result = app.stop || app.progress.state == PORT_ENDED ? -1 : 0;
	pthread_mutex_unlock(&app.lock);
	if (pause)
		forget_tilt();
	return result;
}

int port_pause(void) { return set_paused(1); }
int port_resume(void) { return set_paused(0); }

int port_stop(void)
{
	if (started)
	{
		pthread_mutex_lock(&app.lock);
		app.stop = 1;
		pthread_cond_broadcast(&app.changed);
		while (!app.worker_failed && app.progress.state != PORT_ENDED)
			pthread_cond_wait(&app.changed, &app.lock);
		if (app.worker_failed)
		{
			/* A failed worker can strand a mutex. Never unload live code. */
			struct timespec until = port_monotonic_time();
			enum { shutdown_timeout_seconds = 3 };
			until.tv_sec += shutdown_timeout_seconds;
			while (app.progress.state != PORT_ENDED)
				if (pthread_cond_clockwait(&app.changed, &app.lock, CLOCK_MONOTONIC, &until))
				{
					pthread_mutex_unlock(&app.lock);
					return -1;
				}
		}
		pthread_mutex_unlock(&app.lock);
		if (pthread_join(monitor, NULL))
			return -1;
#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
		port_window(NULL);
		forget_tilt();
		pthread_mutex_lock(&app.input);
		memset(app.pads, 0, sizeof(app.pads));
		app.film = app.tap = 0;
		pthread_mutex_unlock(&app.input);
#endif
		started = 0;
	}
	return 0;
}

void port_last(char *text, size_t size)
{
	const char *parts[] = {app.kept.sound, app.kept.films, app.kept.packs, app.last};
	pthread_mutex_lock(&app.lock);
	if (size)
	{
		size_t skip = 0;
		for (size_t i = 0; i < sizeof(parts) / sizeof(*parts); i++)
			skip += strlen(parts[i]);
		skip = skip < size ? 0 : skip - size + 1;
		for (size_t i = 0; i < sizeof(parts) / sizeof(*parts); i++)
		{
			size_t length = strlen(parts[i]);
			size_t bytes_to_skip_in_part = skip < length ? skip : length;
			size_t copied = length - bytes_to_skip_in_part;
			memcpy(text, parts[i] + bytes_to_skip_in_part, copied);
			text += copied;
			skip -= bytes_to_skip_in_part;
		}
		*text = 0;
	}
	pthread_mutex_unlock(&app.lock);
}

#if defined(__ANDROID__) || defined(PORT_ANDROID_TEST)
void port_pad(unsigned slot, const struct port_pad_state *state)
{
	if (slot >= 4)
		return;
	pthread_mutex_lock(&app.input);
	if (state)
	{
		app.pads[slot].connected = 1;
		app.pads[slot].state = *state;
	}
	else
		app.pads[slot] = (struct port_pad_slot){0};
	pthread_mutex_unlock(&app.input);
}

int port_film(int tap)
{
	pthread_mutex_lock(&app.input);
	int film = app.film;
	if (tap && film)
		app.tap = 1;
	pthread_mutex_unlock(&app.input);
	return film;
}

/* The game stopped asking for the phone's turn when it has not done so for this long: it shows a menu or a film,
   or loads a level. */
#define TILT_WANTED_NS 500000000u

int port_tilt(float right, float down)
{
	uint64_t now = port_monotonic_ns();
	pthread_mutex_lock(&app.input);
	if (app.tilt.asked)
		app.tilt.asked_at = now;
	app.tilt.asked = 0;
	int wanted = app.tilt.asked_at && now - app.tilt.asked_at <= TILT_WANTED_NS;
	if (wanted && isfinite(right) && isfinite(down))
	{
		app.tilt.right += right;
		app.tilt.down += down;
	}
	pthread_mutex_unlock(&app.input);
	return wanted;
}

struct port_motors port_rumble(unsigned slot)
{
	struct port_motors result = {0};
	if (slot < 4 && port_status().state == PORT_RUNNING)
	{
		pthread_mutex_lock(&app.input);
		result = app.pads[slot].motors;
		pthread_mutex_unlock(&app.input);
	}
	return result;
}
#endif
