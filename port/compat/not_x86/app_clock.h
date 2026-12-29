/* The app's pause, stop and close at a frame boundary, and the game clocks and waits that account for a pause.
   The game's wall and elapsed clocks stand still during a pause.
   The host's wait functions need absolute deadlines expressed in system time when waits are absolute.
   Part of app_image.c. */
#include "../../runtime/host_paths.h"
extern void sound_lock_and_mix(void), sound_unlock(void);
static unsigned outputs_in_progress;

/* Express a clock reading or deadline as an unsigned count of nanoseconds. */
static inline __attribute__((always_inline)) uint64_t timespec_to_ns(struct timespec time)
{
	return (uint64_t)time.tv_sec * 1000000000 + time.tv_nsec;
}

/* Split nanoseconds into whole seconds and the remaining fraction. */
static inline __attribute__((always_inline)) struct timespec timespec_from_ns(uint64_t ns)
{
	return (struct timespec){ns / 1000000000, ns % 1000000000};
}

/* File timestamps use the host's wall clock, which keeps running during a pause. */
struct timespec port_wall_time(void)
{
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	return now;
}

int port_app_clock_gettime(clockid_t clock, struct timespec *at)
{
	if (clock != CLOCK_MONOTONIC && clock != CLOCK_REALTIME)
		return clock_gettime(clock, at);
	struct port_session *const current = session;
	pthread_mutex_lock(&current->lock);
	int error = clock_gettime(clock, at);
	if (!error)
	{
		uint64_t ns = timespec_to_ns(*at);
		if (current->pause_start)
			ns = clock == CLOCK_MONOTONIC ? current->pause_start : current->paused_wall_time;
		ns -= current->paused_duration;
		*at = timespec_from_ns(ns);
	}
	pthread_mutex_unlock(&current->lock);
	return error;
}

time_t port_app_time(time_t *out)
{
	struct timespec now;
	port_app_clock_gettime(CLOCK_REALTIME, &now);
	if (out)
		*out = now.tv_sec;
	return now.tv_sec;
}

/* Convert an absolute game deadline to host time by adding the duration
   of completed pauses. Relative waits need no conversion. */
static struct timespec host_deadline(const struct timespec *when)
{
	pthread_mutex_lock(&session->lock);
	uint64_t ns = timespec_to_ns(*when) + session->paused_duration;
	pthread_mutex_unlock(&session->lock);
	return timespec_from_ns(ns);
}

int port_app_pthread_mutex_clocklock(pthread_mutex_t *lock, clockid_t clock, const struct timespec *until)
{
	struct timespec end = host_deadline(until);
	return pthread_mutex_clocklock(lock, clock, &end);
}

int port_app_pthread_cond_clockwait(pthread_cond_t *cond, pthread_mutex_t *lock,
                                    clockid_t clock, const struct timespec *until)
{
	struct timespec end = host_deadline(until);
	return pthread_cond_clockwait(cond, lock, clock, &end);
}

/* Waits for the game to resume or for a stop request.
   The caller holds the session lock on entry and again on return. */
static void wait_for_resume(void)
{
	while (session->pause_start && !session->stop)
		pthread_cond_wait(&session->changed, &session->lock);
}

/* Wait out a pause unless the host requests a stop. Leave the current
   worker or callback if the game is finishing. */
void port_app_wait(void)
{
	pthread_mutex_lock(&session->lock);
	wait_for_resume();
	int done = finishing;
	pthread_mutex_unlock(&session->lock);
	if (done)
		port_leave();
}

int port_app_clock_nanosleep(clockid_t clock, int flags, const struct timespec *when, struct timespec *left)
{
	struct timespec end = flags & TIMER_ABSTIME ? host_deadline(when) : *when;
	int error = clock_nanosleep(clock, flags, &end, left);
	port_app_wait();
	return error;
}

/* Sound and voice writers bracket each device write with begin and end.
   A pause blocks new writes and waits for the current ones to finish. */
void port_app_output_begin(void)
{
	pthread_mutex_lock(&session->lock);
	wait_for_resume();
	outputs_in_progress++;
	pthread_mutex_unlock(&session->lock);
}

void port_app_output_end(void)
{
	pthread_mutex_lock(&session->lock);
	outputs_in_progress--;
	pthread_cond_broadcast(&session->changed);
	pthread_mutex_unlock(&session->lock);
}

/* A save may span several files. Allow a quiet interval after the last
   write before pausing, but go on at the time UNTIL. A negative result
   from port_host_saves_rest means there has been no save. */
enum { save_quiet_ms = 250, save_poll_ns = 5000000 };
/* Waits for save writes to fall quiet unless the deadline passes or the host requests a stop. */
static void wait_for_saves(int64_t until)
{
	while (port_monotonic_ms() < until)
	{
		int rest = port_host_saves_rest();
		if (rest < 0 || rest >= save_quiet_ms)
			break;
		pthread_mutex_lock(&session->lock);
		int stop = session->stop;
		pthread_mutex_unlock(&session->lock);
		if (stop)
			break;
		nanosleep(&(struct timespec){0, save_poll_ns}, NULL);
	}
}

int port_app_closing(void)
{
	pthread_mutex_lock(&session->lock);
	int closing = session->close;
	pthread_mutex_unlock(&session->lock);
	return closing;
}

/* Hands the app's close on to the window's code, once in a run. That ends the game now, or asks it to leave a campaign
   level and ends it some seconds later (port/window/window_room.c). The end is a stop request like the app's own.
   A second call would count as the player's second close, which ends the game without waiting for the save.
   Each start loads a fresh image, in which told is 0 again. */
static void close_once(void)
{
	static int told;
	if (told || !port_app_closing())
		return;
	told = 1;
	port_window_on_close();
}

/* Freeze both clocks after draining the frame. Let outstanding output
   finish before telling the host it can suspend the game. Then act on
   the app's stop or close. */
void port_app_frame(void)
{
	pthread_mutex_lock(&session->lock);
	session->progress.frames++;
	if (session->pause && !session->stop)
	{
		pthread_mutex_unlock(&session->lock);
		/* Saves can continue while drawing finishes. Set the deadline now so both waits share one time limit. */
		int64_t until = port_monotonic_ms() + PORT_APP_PAUSE_MS;
		port_app_drain();
		wait_for_saves(until);
		sound_lock_and_mix();
		pthread_mutex_lock(&session->lock);
		struct timespec wall;
		clock_gettime(CLOCK_REALTIME, &wall);
		session->paused_wall_time = timespec_to_ns(wall);
		session->pause_start = port_monotonic_ns();
		sound_unlock();

		/* pause_start blocks new writes. Tell the host when the last active write ends. */
		while (outputs_in_progress)
			pthread_cond_wait(&session->changed, &session->lock);
		session->progress.state = PORT_PAUSED;
		pthread_cond_broadcast(&session->changed);
		while (session->pause && !session->stop)
			pthread_cond_wait(&session->changed, &session->lock);

		/* Charge both game clocks for the same elapsed pause before waking workers. */
		session->paused_duration += port_monotonic_ns() - session->pause_start;
		session->pause_start = 0;
		session->progress.state = PORT_RUNNING;
		pthread_cond_broadcast(&session->changed);
	}
	int stop = session->stop;
	pthread_mutex_unlock(&session->lock);
	if (stop)
		port_app_exit(0);
	close_once();
}
