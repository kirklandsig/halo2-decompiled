/* port/window/window_test_system_made_up.h: what the two made-up Windows have in
   common, that of window_test_system.c and that of window_test_walk.c: the
   system's numbers, the message queue of the window's thread, and the calls
   whose answer is always the same. Each of the two has its own window, displays,
   pointer and keyboard. A function my_... stands for a call of Windows or Wine.
   The table in made_up_call, in each test, has the Windows names. Each test
   looks up wine_get_version separately.
   A test includes this after the backend's own files. */

/* ---- the system's numbers ---- */

/* They are written here again from Windows's public documentation, and not taken
   from the backend's files, so that a wrong one there is found. */
enum
{
	/* the kind of a size message */
	SIZE_RESTORED = 0, SIZE_MINIMIZED = 1, SIZE_MAXIMIZED = 2,
	/* how a window is shown, in its placement */
	SHOWN_NORMAL = 1, SHOWN_MINIMIZED = 2, SHOWN_MAXIMIZED = 3,
	/* flags for SetWindowPos */
	KEEP_SIZE = 0x1, KEEP_PLACE = 0x2, FRAME_CHANGED = 0x20,
	/* for SystemParametersInfo: the main display less its task bar; then the
	   	   keyboard's three accessibility features (here: the helps), each asked for and set */
	WORK_AREA = 0x30, GET_FILTER_KEYS = 0x32, SET_FILTER_KEYS = 0x33, GET_TOGGLE_KEYS = 0x34, SET_TOGGLE_KEYS = 0x35,
	GET_STICKY_KEYS = 0x3a, SET_STICKY_KEYS = 0x3b,
	/* the flags of a help: the player uses it; its shortcut works */
	HELP_ON = 0x1, HELP_SHORTCUT = 0x4,
	/* keys as a key's message has them: the virtual key, and the scan code */
	SHIFT = 0x10, CONTROL = 0x11, ESCAPE = 0x1b,
	ESCAPE_SCAN = 0x01, LEFT_CONTROL_SCAN = 0x1d, LEFT_SHIFT_SCAN = 0x2a, RIGHT_SHIFT_SCAN = 0x36
};
/* the styles of a window: it is maximized; it has a title bar */
#define MAXIMIZED 0x01000000u
#define TITLED 0x00c00000u

/* ---- the one window ---- */

#define THE_WINDOW ((void *)(uintptr_t)0x10)
/* its border and its title bar, in pixels on a display of the usual density */
#define FRAME 8
#define FRAME_TOP 31

/* ---- the message queue of the window's thread ---- */

/* a message whose sender waits for the answer (my_send) */
struct sent
{
	uint32_t message;
	uintptr_t wparam;
	intptr_t lparam, answer;
	int done, abandoned;
	struct sent *next;
};

#define QUEUE_ROOM 256
static struct
{
	pthread_mutex_t lock;
	pthread_cond_t told; /* something below has changed */
	struct port_system_message posted[QUEUE_ROOM];
	int count, waiting; /* the messages posted; the window's thread stands in its wait for one */
	struct sent *sent, **sent_end; /* the messages sent, oldest first; where the next is linked in, NULL while there are none */
	/* the thread that opened the window; the messages sent that were not answered in
	   time, and those posted for which there was no room */
	unsigned long owner, late, full;
} queue = {.lock = PTHREAD_MUTEX_INITIALIZER, .told = PTHREAD_COND_INITIALIZER};

static struct sent *new_message(uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	struct sent *one = calloc(1, sizeof(*one));
	one->message = message;
	one->wparam = wparam;
	one->lparam = lparam;
	return one;
}

/* Queue the message and wait for its answer. Enter with the queue locked.
   On timeout, leave the message for the receiver to free if it finishes
   handling it. Only a completed send has an answer to copy. */
static int send_and_wait(struct sent *one, const struct timespec *until, uintptr_t *result)
{
	if (queue.sent)
		*queue.sent_end = one;
	else
		queue.sent = one;
	queue.sent_end = &one->next;
	pthread_cond_broadcast(&queue.told);
	while (!one->done)
		if (pthread_cond_timedwait(&queue.told, &queue.lock, until) != 0)
			break;
	if (!one->done)
	{
		queue.late++;
		one->abandoned = 1;
		pthread_mutex_unlock(&queue.lock);
		return 0;
	}
	*result = (uintptr_t)one->answer;
	pthread_mutex_unlock(&queue.lock);
	free(one);
	return 1;
}

/* Publish the answer under the queue lock, unless the sender has left. */
static void answer_sent(struct sent *one, intptr_t answer)
{
	if (one->abandoned)
	{
		free(one);
		return;
	}
	one->answer = answer;
	one->done = 1;
	pthread_cond_broadcast(&queue.told);
}

/* Handle the sent messages in order, even if a sender has stopped waiting.
   Both my_wait and my_peek do this before looking for a posted message.
   Each test supplies its own run_sent. The caller holds the queue lock.
   run_sent releases it while handling each message and holds it again
   when it returns. */
static void run_sent(void);

/* Copies the first posted message in the range FIRST through LAST and returns 1.
   Returns 0 if none matches. Two zeros match any message. The message stays in
   the queue unless REMOVE is nonzero. The caller holds the queue lock. */
static int take_posted(struct port_system_message *message, uint32_t first, uint32_t last, int remove)
{
	int i;
	for (i = 0; i < queue.count; i++)
	{
		if ((first || last) && (queue.posted[i].message < first || queue.posted[i].message > last))
			continue;
		*message = queue.posted[i];
		if (remove)
		{
			queue.count--;
			memmove(&queue.posted[i], &queue.posted[i + 1], (size_t)(queue.count - i) * sizeof(queue.posted[0]));
		}
		return 1;
	}
	return 0;
}

static int PORT_SYSTEM_CALL my_wait(struct port_system_message *message, void *window, uint32_t first, uint32_t last)
{
	pthread_mutex_lock(&queue.lock);
	for (;;)
	{
		run_sent();
		if (take_posted(message, first, last, 1))
			break;
		queue.waiting = 1;
		pthread_cond_broadcast(&queue.told);
		pthread_cond_wait(&queue.told, &queue.lock);
		queue.waiting = 0;
	}
	pthread_mutex_unlock(&queue.lock);
	return 1;
}

static int PORT_SYSTEM_CALL my_peek(struct port_system_message *message, void *window, uint32_t first, uint32_t last,
	uint32_t remove)
{
	int taken;
	pthread_mutex_lock(&queue.lock);
	run_sent();
	taken = take_posted(message, first, last, (int)(remove & 1u));
	pthread_mutex_unlock(&queue.lock);
	return taken;
}

static int PORT_SYSTEM_CALL my_post(void *window, uint32_t message, uintptr_t wparam, intptr_t lparam)
{
	int posted;
	pthread_mutex_lock(&queue.lock);
	posted = queue.count < QUEUE_ROOM;
	if (posted)
	{
		struct port_system_message *one = &queue.posted[queue.count++];
		memset(one, 0, sizeof(*one));
		one->window = window;
		one->message = message;
		one->wparam = wparam;
		one->lparam = lparam;
	}
	else
		queue.full++;
	pthread_cond_broadcast(&queue.told);
	pthread_mutex_unlock(&queue.lock);
	return posted;
}

/* ---- the calls whose answer is always the same ---- */

/* The handles 1, 2 and 3 mean nothing. They are only not NULL and not THE_WINDOW. */

static void *made_up_open(const char *name, int flags)
{
	return (void *)(uintptr_t)1;
}
static int made_up_close(void *library)
{
	return 0;
}
static void *PORT_SYSTEM_CALL my_module(const char *name)
{
	return (void *)(uintptr_t)1;
}
static void *PORT_SYSTEM_CALL my_cursor(void *instance, const char *name)
{
	return NULL;
}
static void *PORT_SYSTEM_CALL my_icon(void *instance, const char *name)
{
	(void)instance;
	(void)name;
	return NULL;
}
static void *PORT_SYSTEM_CALL my_desktop(void)
{
	return (void *)(uintptr_t)2;
}
static void *PORT_SYSTEM_CALL my_dc(void *window)
{
	return (void *)(uintptr_t)3;
}
static int PORT_SYSTEM_CALL my_release(void *window, void *dc)
{
	return 1;
}
static int PORT_SYSTEM_CALL my_stretch_mode(void *dc, int mode)
{
	return 1;
}
static int PORT_SYSTEM_CALL my_fill(void *dc, int x, int y, int width, int height, uint32_t operation)
{
	return 1;
}
static int PORT_SYSTEM_CALL my_title(void *window, const char *text)
{
	return 1;
}
static int PORT_SYSTEM_CALL my_raw(const struct port_system_raw_device *devices, uint32_t count, uint32_t size)
{
	return 1;
}
static int PORT_SYSTEM_CALL my_plain_aware(void)
{
	return 1;
}
static void PORT_SYSTEM_CALL my_no_ghost(void) {}
static int PORT_SYSTEM_CALL my_no_editor(uint32_t thread)
{
	return 1;
}
/* Report pending messages whenever the presenting thread checks the queue. */
static uint32_t PORT_SYSTEM_CALL my_queue_status(uint32_t kinds)
{
	return 0xffffffffu;
}
/* the program has no text window here (mode_text_window in window_test_windows_pc.h makes one up) */
static void *PORT_SYSTEM_CALL my_text_window(void)
{
	return NULL;
}
