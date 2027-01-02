/* port/runtime/gamepad_reports_send.c sends motor speeds, startup commands
   and lamp settings to the pads that gamepad_reports.c reads.
   Start at port_report_pads_send for normal play and normal shutdown,
   port_report_pads_off for emergency shutdown and port_report_send_no_more
   for a pad that leaves.

   It goes through a second opening of the pad, for writing: a write through the
   one that waits in a read would wait for the read. One thread sends to every
   pad and looks for new ones, so no report is waited for there: the system is
   given it and says later what became of it, and a pad that is still busy with
   one gets no other. (A pad without a cable that goes out of reach keeps a
   report for seconds, and the other players' motors would run on for as long.)
   At the program's end each report gets a tenth of a second, and on closing a
   pad a second. */

#ifdef _WIN32

#include "host_windows_calls.h"
#include "monotonic.h"

#include "runtime.h"
#include "gamepad_reports.h"

#define PORT_REPORT_REFUSED_REST_MS 3000 /* rest between motor retries after repeated refusals */
#define PORT_REPORT_LATER 0x40000000ul /* opened so that a write does not wait, */
#define PORT_REPORT_PENDING 997      /* the system's error for a write that goes on */
#define PORT_REPORT_GOES_ON 0x103ul  /* the status in the write's record until it ends; then 0 for success, or an error */
#define PORT_REPORT_LAST_MS 100      /* how long the last reports are waited for */
#define PORT_REPORT_LONGEST_MS 2000  /* after this long, ask to cancel if possible */
#define PORT_REPORT_LEAVE (-1)       /* in the place of two speeds: the report that leaves the pad */

/* opens the pad a second time, for writing; the sending lock held */
static void port_report_open_out(struct port_report_pad *pad)
{
	pad->out = port_report_calls.write ? port_report_open_file(pad->name, PORT_ACCESS_WRITE, PORT_REPORT_LATER) : NULL;
	if (pad->out)
		return;
	__atomic_store_n(&pad->refused, PORT_REPORT_REFUSED_MOST, __ATOMIC_RELAXED);
	fprintf(stderr, "port runtime: gamepads: the %s (%04lx:%04lx) takes nothing for its motors, since another program "
		"keeps them; it does not rumble\n", pad->kind->name, pad->model >> 16, pad->model & 0xffff);
}

/* the report for two speeds, or the one that leaves the pad (PORT_REPORT_LEAVE), in
   the pad's record: its bytes, or 0 */
static unsigned long port_report_make(struct port_report_pad *pad, int speeds)
{
	if (pad->out_length > PORT_REPORT_MOST)
		return 0;
	/* (the system wants the longest report's length, whichever it is) */
	memset(pad->report, 0, pad->out_length);
	if (speeds >= 0)
		return pad->kind->motors(pad, (unsigned)speeds, pad->report);
	return pad->kind->leave ? pad->kind->leave(pad, pad->report) : 0;
}

/* gives the pad the report in its record: 1 when it took it or has it to
   take, 0 when it refuses it */
static int port_report_send(struct port_report_pad *pad, unsigned long length)
{
	unsigned long put = 0;
	memset(&pad->pending_write, 0, sizeof(pad->pending_write));
	if (port_report_calls.write(pad->out, pad->report, length, &put, &pad->pending_write))
		return 1;
	pad->waits = port_host_last_error() == PORT_REPORT_PENDING;
	pad->waits_since = port_monotonic_ms();
	return pad->waits;
}

/* whether the pad is still busy with a report. Once it is not, *TAKEN says
   whether it took it */
static int port_report_busy(struct port_report_pad *pad, int *taken)
{
	const unsigned long became = pad->pending_write.status;
	*taken = 1;
	if (!pad->waits)
		return 0;
	if (became == PORT_REPORT_GOES_ON)
		return 1;
	pad->waits = 0;
	*taken = became == 0;
	return 0;
}

/* Waits for the pad's pending write to finish or for the deadline MILLISECONDS
   away to pass and returns 1 if it is still busy. Uses the clock because a
   sleep of a millisecond can take sixteen. */
static int port_report_busy_for(struct port_report_pad *pad, int milliseconds)
{
	const struct timespec step = {0, 1000000L};
	const long long until = port_monotonic_ms() + milliseconds;
	int taken;
	while (port_report_busy(pad, &taken) && port_monotonic_ms() < until)
		nanosleep(&step, NULL);
	return pad->waits;
}

/* Send a fresh report at shutdown and return 1 if the write is still pending after the wait. */
static int port_report_send_final(struct port_report_pad *pad, int speeds)
{
	unsigned long length = port_report_make(pad, speeds);
	if (length)
		port_report_send(pad, length);
	return port_report_busy_for(pad, PORT_REPORT_LAST_MS);
}

/* At shutdown try to stop the motors and restore the pad's report format. */
static void port_report_pad_off(struct port_report_pad *pad)
{
	int i;
	if (!__atomic_load_n(&pad->out, __ATOMIC_ACQUIRE) || port_report_busy_for(pad, PORT_REPORT_LAST_MS))
		return;
	if (__atomic_load_n(&pad->sent, __ATOMIC_RELAXED) || pad->stops)
	{
		/* Build each stop anew because some pads number their reports. */
		for (i = 0; i <= pad->kind->stops; i++)
			if (port_report_send_final(pad, 0))
				return;
	}
	port_report_send_final(pad, PORT_REPORT_LEAVE);
}

/* Count a failed motor report. At the limit the writes rest for a while
   (port_report_send_speeds). Shutdown can still send final reports. */
static void port_report_refused(struct port_report_pad *pad)
{
	pad->sent_at = port_monotonic_ms();
	if (pad->refused < PORT_REPORT_REFUSED_MOST && __atomic_add_fetch(&pad->refused, 1, __ATOMIC_RELAXED) == PORT_REPORT_REFUSED_MOST)
		fprintf(stderr, "port runtime: gamepads: the %s (%04lx:%04lx) refuses what its motors are sent. They are tried again "
			"every few seconds.\n",
			pad->kind->name, pad->model >> 16, pad->model & 0xffff);
}

/* Send the next startup or lamp report if it is ready. Return 1 if
   the pad needs this turn for startup or lamps, even if it has to wait.
   Return 0 if the caller can send motor speeds. */
static int port_report_begin(struct port_report_pad *pad, int port, long long now)
{
	long length;
	if (!pad->kind->begin || pad->out_length > PORT_REPORT_MOST)
		return 0;
	memset(pad->report, 0, pad->out_length);
	length = pad->kind->begin(pad, port, now, pad->report);
	if (length > 0 && !pad->out)
		port_report_open_out(pad);
	/* A failed write gets no answer. The kind's file decides whether
	   to try again. */
	if (length > 0 && pad->out)
	{
		pad->waits_motors = 0;
		port_report_send(pad, (unsigned long)length);
	}
	return length >= 0;
}

/* Check the last write and return 1 if no write remains pending, even
   if the write failed. A failed motor write restores the previous speeds
   in the record and counts as a refusal. If cancellation is available,
   request it when the pad is silent or the write takes too long.
   Return 0 while it remains pending. The caller holds the sending lock. */
static int port_report_settled(struct port_report_pad *pad, int silent, long long now)
{
	const int waited = pad->waits;
	int taken;
	if (port_report_busy(pad, &taken))
	{
		if ((silent || now - pad->waits_since > PORT_REPORT_LONGEST_MS) && port_report_calls.cancel)
			port_report_calls.cancel(pad->out, &pad->pending_write);
		return 0;
	}
	if (pad->waits_motors && !taken)
	{
		__atomic_store_n(&pad->sent, pad->sent_before, __ATOMIC_RELAXED);
		port_report_refused(pad);
	}
	else if (pad->waits_motors && waited)
		pad->refused = 0;
	return 1;
}

/* Send the pad the motor speeds that the game wants at PORT. With PORT -1 the
   pad has no port, and both speeds are zero. Send changed high bytes.
   Repeat a running speed or a pending stop after at least held_ms.
   A stop gets its own attempts even if earlier speed changes failed.
   The caller holds the sending lock. */
static void port_report_send_speeds(struct port_report_pad *pad, int port, long long now)
{
	unsigned short strong = 0, weak = 0;
	unsigned long length;
	int speeds;
	if (port >= 0)
		port_gamepad_rumble(port, &strong, &weak);
	speeds = (strong >> 8) << 8 | weak >> 8;
	if (pad->refused >= PORT_REPORT_REFUSED_MOST && (speeds || !pad->sent || pad->stop_tries >= PORT_REPORT_REFUSED_MOST) &&
		now - pad->sent_at < PORT_REPORT_REFUSED_REST_MS)
		return;
	if (speeds == (int)pad->sent && ((!speeds && !pad->stops) || now - pad->sent_at < pad->kind->held_ms))
		return;
	if (!pad->out)
		port_report_open_out(pad);
	length = pad->out ? port_report_make(pad, speeds) : 0;
	pad->waits_motors = 1;
	pad->sent_before = pad->sent;
	if (speeds)
		pad->stop_tries = 0;
	else if (pad->stop_tries < PORT_REPORT_REFUSED_MOST)
		pad->stop_tries++;
	if (length && port_report_send(pad, length))
	{
		pad->stops = speeds ? pad->kind->stops : pad->stops ? pad->stops - 1 : 0;
		pad->sent_at = now;
		__atomic_store_n(&pad->sent, (unsigned)speeds, __ATOMIC_RELAXED);
		if (!pad->waits)
			pad->refused = 0;
	}
	else if (pad->out)
		port_report_refused(pad);
}

/* what one pad has to be sent now; the sending lock held */
static void port_report_pad_send(struct port_report_pad *pad, long long now)
{
	int port, open, silent;
	pthread_mutex_lock(&port_report_lock);
	open = pad->open && !pad->ended;
	pthread_mutex_unlock(&port_report_lock);
	if (!open)
		return;
	if (port_gamepad_ending())
	{
		pad->ended = 1;
		port_report_pad_off(pad);
		return;
	}
	/* A reader in the middle of a report gets to finish first. */
	if (pthread_mutex_trylock(&port_report_turn_lock) != 0)
		return;
	silent = port_report_is_silent(pad, now);
	/* (a pad that reports only changes may send nothing more that would end the comparison of its press) */
	port_report_judge_press(pad);
	port = port_report_port(port_report_front(pad));
	pthread_mutex_unlock(&port_report_turn_lock);
	if (port_report_settled(pad, silent, now) && !silent && (pad->out || !pad->refused) &&
		!port_report_begin(pad, port_gamepad_seat(port), now))
		port_report_send_speeds(pad, port, now);
}

void port_report_pads_send(void)
{
	const long long now = port_monotonic_ms();
	int i;
	pthread_mutex_lock(&port_report_send_lock);
	for (i = 0; i < PORT_REPORT_PADS; i++)
		port_report_pad_send(&port_report_pads[i], now);
	pthread_mutex_unlock(&port_report_send_lock);
}

void port_report_pads_off(void)
{
	const struct timespec step = {0, 1000000L};
	const long long until = port_monotonic_ms() + PORT_REPORT_LAST_MS;
	int i, held;
	/* (the sender is let finish, but the thread that crashed may be the one
	   that has the lock) */
	while (!(held = pthread_mutex_trylock(&port_report_send_lock) == 0) && port_monotonic_ms() < until)
		nanosleep(&step, NULL);
	for (i = 0; i < PORT_REPORT_PADS; i++)
	{
		port_report_pads[i].ended = 1;
		if (port_report_pads[i].kind)
			port_report_pad_off(&port_report_pads[i]);
	}
	if (held)
		pthread_mutex_unlock(&port_report_send_lock);
}

void port_report_send_no_more(struct port_report_pad *pad)
{
	pthread_mutex_lock(&port_report_send_lock);
	pad->ended = 1;
	if (pad->out)
	{
		/* (give a report it still had a second to finish before its room is used again) */
		if (pad->waits && port_report_calls.cancel)
			port_report_calls.cancel(pad->out, &pad->pending_write);
		port_report_busy_for(pad, 10 * PORT_REPORT_LAST_MS);
		port_report_calls.close(pad->out);
	}
	pad->out = NULL;
	pad->waits = 0;
	pad->sent = 0;
	pad->stops = 0;
	pthread_mutex_unlock(&port_report_send_lock);
}

#endif
