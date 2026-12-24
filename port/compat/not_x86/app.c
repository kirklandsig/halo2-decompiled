/* The part that dlopen sees. Only the monitor enters or removes the
   embedded link. A status or log reader never has to pin that link. */
#define _GNU_SOURCE
#include "app_internal.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct port_session app = {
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
	longjmp(failed, 1);
}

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
		return 125;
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

int port_start(const struct port_setting_pair *settings, size_t count)
{
	int result = -1;
	pthread_mutex_lock(&app.lock);
	if (started)
		snprintf(app.last, sizeof(app.last), "port app: call port_stop before another start");
	else
	{
		app.settings = count < SIZE_MAX / sizeof(char *) ? calloc(count + 1, sizeof(char *)) : NULL;
		if (!app.settings || (count && !settings))
			goto bad;
		for (size_t i = 0; i < count; i++)
		{
			const char *name = settings[i].name;
			char *line;
			if (!name || !*name || strchr(name, '=') || !settings[i].value ||
				asprintf(&line, "%s=%s", name, settings[i].value) < 0)
				goto bad;
			app.settings[i] = line;
		}
		app.progress = (struct port_progress){.state = PORT_STARTING};
		app.last[0] = 0;
		app.pause = app.stop = 0;
		app.began = port_now();
		app.paused = app.lost = 0;
		if (pthread_create(&monitor, NULL, run_game, NULL))
			goto bad;
		started = 1;
		result = 0;
	}
	pthread_mutex_unlock(&app.lock);
	return result;
bad:
	clear_settings();
	snprintf(app.last, sizeof(app.last), "port app: invalid settings or no room for a start");
	app.progress = (struct port_progress){.state = PORT_ENDED, .result = 125};
	pthread_mutex_unlock(&app.lock);
	return -1;
}

struct port_progress port_status(void)
{
	pthread_mutex_lock(&app.lock);
	struct port_progress progress = app.progress;
	if (progress.state != PORT_IDLE && progress.state != PORT_ENDED)
		progress.nanoseconds = (app.paused ? app.paused : port_now()) - app.began - app.lost;
	pthread_mutex_unlock(&app.lock);
	return progress;
}

static int change(int pause)
{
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
	return result;
}

int port_pause(void) { return change(1); }
int port_resume(void) { return change(0); }

int port_stop(void)
{
	if (started)
	{
		pthread_mutex_lock(&app.lock);
		app.stop = 1;
		pthread_cond_broadcast(&app.changed);
		pthread_mutex_unlock(&app.lock);
		if (pthread_join(monitor, NULL))
			return -1;
		started = 0;
	}
	return 0;
}

void port_last(char *text, size_t size)
{
	pthread_mutex_lock(&app.lock);
	if (size)
	{
		size_t length = strlen(app.last);
		size_t copy = length < size ? length : size - 1;
		memcpy(text, app.last + length - copy, copy + 1);
	}
	pthread_mutex_unlock(&app.lock);
}
