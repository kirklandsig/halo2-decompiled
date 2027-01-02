/* port/window/window_test_library_calls.h checks how the window handles
   missing and failing SDL 2 calls. It uses the simulated library and clock
   of window_test_library.c.

   Start at test_every_call() for the loop over calls and ways of drawing.
   check_one_case() runs in each child. The part_ functions come first and cover
   logging, long-running counters, drawing and loading failures.
   Start at threads() for calls from three threads at once. */

#include <errno.h>

/* Send more distinct notes than the window remembers (32 in window.c).
   A repeated note must still appear just once. */

static void part_notes(void)
{
	static char texts[40][24];
	int i;
	for (i = 0; i < 40; i++)
	{
		snprintf(texts[i], sizeof(texts[i]), "word %02d is unknown", i);
		port_window_note(texts[i]);
	}
	for (i = 0; i < 100; i++)
		port_window_note("said for each frame");
	check("notes", "40 different lines are all said", said("is unknown") == 40);
	check("notes", "and a line said for each of 100 frames after them is said once", said("said for each frame") == 1);
}

/* Advance the simulated clock by 2000 seconds per frame. Check that the
   low 32 bits of the microsecond counter wrap and keep advancing. */
static void part_hours(void)
{
	struct port_window_status status;
	unsigned expected, before;
	library.no_renderer = 1;
	present();
	port_window_read_status(&status);
	before = (unsigned)status.show_microseconds;
	library.show_takes = 2000;
	present();
	port_window_read_status(&status);
	check("hours", "2000 seconds of showing are counted in microseconds",
		(unsigned)status.show_microseconds - before - 2000000000u < 1000u);
	present();
	present();
	library.show_takes = 1;
	port_window_read_status(&status);
	expected = (unsigned)(6000000000ull & 0xffffffffu);
	check("hours", "6000 seconds go round 2 to the 32nd as whole numbers do, and do not stand still at one number",
		(unsigned)status.show_microseconds - before - expected < 1000u);
	before = (unsigned)status.show_microseconds;
	present();
	port_window_read_status(&status);
	check("hours", "so a second more is a second more", (unsigned)status.show_microseconds - before - 1000000u < 1000u);
}

/* ---- the picture ---- */

/* Present the requested frames and count the handovers to the display, including redraws. */
static int shown_of(int frames)
{
	unsigned long before = library.handed;
	while (frames-- > 0)
		present();
	return (int)(library.handed - before);
}

static void part_no_size(void)
{
	library.fails = "SDL_GetRendererOutputSize";
	check("picture", "a renderer that never tells its size: the window's surface shows every frame",
		shown_of(30) == 30 && port_window_library_renderer() == NULL);
	check("picture", "and one line says so", said("could not tell the window's size") == 1);
}

static void part_no_size_later(void)
{
	library.fails = "SDL_GetRendererOutputSize";
	library.fails_after = 20;
	check("picture", "a renderer that stops telling its size is given up after some seconds, and the surface shows "
		"every frame then", shown_of(20) == 20 && shown_of(60) == 0 && shown_of(300) > 100 && shown_of(30) == 30 &&
		said("could not tell the window's size") == 1);
}

static void part_no_surface(void)
{
	library.no_renderer = 1;
	library.fails = "SDL_UpdateWindowSurface";
	library.fails_after = 5;
	library.fails_for = 300;
	check("picture", "a surface that takes no frame for half a second: nothing said yet",
		shown_of(5) == 5 && shown_of(30) == 0 && said("has taken no frame") == 0);
	check("picture", "for five seconds: one line says that the window shows none, and why",
		shown_of(270) == 0 && said("has taken no frame for a second (the made-up library's reason)") == 1);
	check("picture", "and it shows again when it can", shown_of(30) == 30 && said("has taken no frame") == 1);
}

/* Fail the first sharp texture after the frame texture has worked once. */
static void part_sharp_texture(void)
{
	setenv("HALO2_PORT_WINDOW_FILTER", "sharp", 1);
	setenv("HALO2_PORT_WINDOW_SCALE", "1", 1);
	library.fails = "SDL_CreateTexture";
	library.fails_after = 1;
	library.fails_for = 1;
	check("picture", "the renderer draws at the original size", present() && library.textures == 1);
	/* At 2.5 times the frame size the sharp filter needs a second texture. */
	library.width = 160;
	library.height = 120;
	check("picture", "a temporary failure to make the sharp texture skips just that frame",
		!present() && library.handed == 1 && port_window_library_renderer() != NULL);
	check("picture", "the next frame rebuilds both textures and draws without changing the filter",
		present() && library.handed == 2 && library.textures == 3 && !said("the sharp filter is linear"));
}

static void part_sharp_half(void)
{
	struct place whole;
	setenv("HALO2_PORT_WINDOW_FILTER", "sharp", 1);
	setenv("HALO2_PORT_WINDOW_SCALE", "1", 1);
	/* The first frame takes one copy. After the resize, each drawing takes
	   two, first into a texture and then into the window. Fail copy 42,
	   the first pass after 20 complete pairs, including the redraw. */
	library.fails = "SDL_RenderCopy";
	library.fails_after = 41;
	library.fails_for = 1;
	present();
	library.width = 160; /* the player's size: 2.5 times the frame */
	library.height = 120;
	push_window(SIZE_CHANGED);
	shown_of(10);
	whole = library.drawn;
	check("picture", "the sharp filter draws the frame over the window's 160 x 120", whole.width == 160 &&
		whole.height == 120);
	while (library.uses <= 41)
		present();
	memset(&library.drawn, 0, sizeof(library.drawn));
	present();
	check("picture", "its first pass failed once, half way: the next frame is drawn at its place in the window",
		memcmp(&library.drawn, &whole, sizeof(whole)) == 0 && !library.target);
	check("picture", "and every frame after it reaches the display", shown_of(30) == 30);
}

/* ---- the library's file ---- */

static void part_needs_another(void)
{
	struct port_window_status status;
	library.loader_says = "libmade-up-codec.so.4: cannot open shared object file: No such file or directory";
	present();
	port_window_read_status(&status);
	check("loading", "a library whose own needed library is missing: the line names that one, and not that the "
		"window library is not there", status.state == PORT_WINDOW_FAILED && said("no window (") == 1 &&
		said("libmade-up-codec.so.4") == 1 && said("is not there)") == 0 && no_promise_to_continue());
}

static void part_wrong_kind(void)
{
	library.loader_says = "libSDL2-2.0.so.0: wrong ELF class: ELFCLASS64";
	present();
	check("loading", "a library of another kind of program: the line gives the loader's reason",
		said("no window (the window library cannot be loaded (") == 1 && said("wrong ELF class") == 1 && no_promise_to_continue());
}

static void part_missing(void)
{
	library.loader_says = "libSDL2-2.0.so.0: cannot open shared object file: No such file or directory";
	present();
	check("loading", "no library at all: the line says it is not there",
		said("no window (the window library libSDL2-2.0.so.0 is not there)") == 1 && no_promise_to_continue());
}

/* the Mac's loader puts its own call in front of every reason */
static void part_missing_mac(void)
{
	library.loader_says = "dlopen(libSDL2-2.0.so.0, 0x0006): tried: 'libSDL2-2.0.so.0' (no such file)";
	present();
	check("loading", "a Mac without the library: the line gives the loader's reason and blames no other library",
		said("no window (the window library cannot be loaded (dlopen(libSDL2") == 1 && said("a library it needs") == 0);
}

static void part_needs_another_mac(void)
{
	library.loader_says = "dlopen(libSDL2-2.0.so.0, 0x0006): Library not loaded: @rpath/libmade-up.dylib";
	present();
	check("loading", "a Mac where the library needs one that is missing: the line says so",
		said("as a library it needs is not there or not right") == 1 && said("libmade-up.dylib") == 1);
}

static void part_system(void)
{
	setenv("HALO2_PORT_WINDOW_LIBRARY", "system", 1);
	present();
	check("loading", "the setting for Windows's own calls on this host: the line says it is for Windows",
		said("no window (HALO2_PORT_WINDOW_LIBRARY=system is for Windows alone)") == 1 && no_promise_to_continue());
}

/* The case under test, which the child process inherits. tested_call is an
   index into calls[], and tested_way is one of the four ways below.
   tested_surface requests the surface at 1 and sharp filtering at 0. */

enum { CALL_MISSING, FAIL_FROM_START, FAIL_AFTER_DELAY, FAIL_TEMPORARILY, FAILURE_MODES };
static int tested_call, tested_way, tested_surface;
static const char *const failure_names[] = {
	[CALL_MISSING] = "missing",
	[FAIL_FROM_START] = "failing from the start",
	[FAIL_AFTER_DELAY] = "failing from its 13th use",
	[FAIL_TEMPORARILY] = "failing 40 times from its 13th use"
};
enum
{
	EVERY_OPEN_CHECK_FAILED = 1, EVERY_SILENT = 2, EVERY_KEY = 4, EVERY_CLOSE = 8,
	EVERY_PROCESS_FAILED = 128 /* no usable exit status for the child */
};

/* Test one combination selected by tested_call, tested_way and tested_surface.
   Return zero on success or a mask of EVERY_* failures for the child's
   exit status. The delayed failures start after 12 calls pass through. */
static int check_one_case(void)
{
	const char *call_name = calls[tested_call].name;
	const int poll_fails = tested_way != CALL_MISSING && strcmp(call_name, "SDL_PollEvent") == 0;
	struct port_window_status status;
	int wrong = 0, late;
	if (tested_way == CALL_MISSING)
		library.lacks = call_name;
	else
	{
		library.fails = call_name;
		library.fails_after = tested_way == FAIL_FROM_START ? 0 : 12;
		library.fails_for = tested_way == FAIL_TEMPORARILY ? 40 : -1;
	}
	if (tested_surface)
		setenv("HALO2_PORT_WINDOW_RENDERER", "surface", 1);
	else
		setenv("HALO2_PORT_WINDOW_FILTER", "sharp", 1);
	setenv("HALO2_PORT_WINDOW_SCALE", "1", 1);
	present();
	library.width = 160;
	library.height = 120;
	push_window(SIZE_CHANGED);
	shown_of(400);
	late = shown_of(30);
	port_window_read_status(&status);
	if (!no_promise_to_continue())
		return EVERY_OPEN_CHECK_FAILED;
	/* A missing required call must prevent opening and be named in the reason. */
	if (tested_way == CALL_MISSING && calls[tested_call].required_to_open)
		return status.state != PORT_WINDOW_OPEN && said("no window (") == 1 && said(call_name) == 1 ? 0 :
			EVERY_OPEN_CHECK_FAILED;
	if (status.state != PORT_WINDOW_OPEN)
		return tested_way == FAIL_FROM_START && said("no window (") == 1 && said("no reason given") == 0 ?
			0 : EVERY_OPEN_CHECK_FAILED;
	/* Expect a warning if the handover count for the last 30 frames
	   differs from 30. SDL_RenderPresent returns no result to report a failure. */
	if (late != 30 && said("shows none until it does") == 0 && strcmp(call_name, "SDL_RenderPresent") != 0)
		wrong |= EVERY_SILENT;

	/* Check that input and close events still arrive. A failing
	   SDL_PollEvent can prevent the window from seeing either event. */
	push_key(KEY_D, 1);
	read_pad();
	if (pad.left_x != 32767 && !poll_fails)
		wrong |= EVERY_KEY;
	push_window(WINDOW_CLOSE);
	present();
	port_window_read_status(&status);
	if ((status.state != PORT_WINDOW_CLOSED || interrupts != 1) && !poll_fails)
		wrong |= EVERY_CLOSE;
	return wrong;
}

/* Return the child's failed checks, or EVERY_PROCESS_FAILED if we could
   not get a normal exit status or the child set the high exit bit. */
static int case_result(pid_t child)
{
	int status;
	pid_t waited;
	if (child <= 0)
		return EVERY_PROCESS_FAILED;
	do
		waited = waitpid(child, &status, 0);
	while (waited < 0 && errno == EINTR);
	if (waited != child || !WIFEXITED(status) || WEXITSTATUS(status) >= EVERY_PROCESS_FAILED)
		return EVERY_PROCESS_FAILED;
	return WEXITSTATUS(status);
}

static int run_case_in_child(void)
{
	pid_t child = fork();
	if (child == 0)
	{
		prepare_child();
		_exit(check_one_case());
	}
	return case_result(child);
}

/* Set up four failures per call, first with sharp filtering, then with
   the surface requested. Each case runs in a fresh child. One check
   reports the number of failed cases and lists as many as fit. */
static void test_every_call(void)
{
	char list[1200] = "";
	int runs = 0, wrong_runs = 0;
	/* Our own process cannot be one of our children. */
	check("every-call", "a failed wait cannot pass a case", case_result(getpid()) == EVERY_PROCESS_FAILED);
	for (tested_surface = 0; tested_surface < 2; tested_surface++)
		for (tested_way = CALL_MISSING; tested_way < FAILURE_MODES; tested_way++)
			for (tested_call = 0; tested_call < (int)CALLS; tested_call++)
			{
				int how = run_case_in_child();
				runs++;
				if (how)
				{
					size_t at = strlen(list);
					wrong_runs++;
					snprintf(list + at, sizeof(list) - at, "; %s %s (%s)%s%s%s%s%s", calls[tested_call].name,
						failure_names[tested_way], tested_surface ? "surface" : "renderer",
						how & EVERY_PROCESS_FAILED ? ", no usable exit status" : "",
						how & EVERY_OPEN_CHECK_FAILED ? ", window or reason wrong" : "",
						how & EVERY_SILENT ? ", no picture and nothing said" : "",
						how & EVERY_KEY ? ", key lost" : "",
						how & EVERY_CLOSE ? ", close lost" : "");
				}
			}
	{
		char line[1600];
		snprintf(line, sizeof(line), "each of the library's %u calls missing or failing, drawn by the renderer and by "
			"the surface (%d runs): the program lives, a window that does not open gives its reason and names a missing "
			"call, a picture that stays away is said, a key arrives and the close ends the run (%d wrong%s)",
			(unsigned)CALLS, runs, wrong_runs, list);
		check("every-call", line, runs == (int)CALLS * FAILURE_MODES * 2 && wrong_runs == 0);
	}
}

/* The first turn may be in progress. Wait for another complete turn. The alarm in threads()
   bounds the whole test, including a worker stuck inside a call. */
static int stop;
static unsigned reads_done, queries_done;

static void wait_for_workers(void)
{
	unsigned reads = __atomic_load_n(&reads_done, __ATOMIC_RELAXED);
	unsigned queries = __atomic_load_n(&queries_done, __ATOMIC_RELAXED);
	while (__atomic_load_n(&reads_done, __ATOMIC_RELAXED) - reads < 2 ||
		__atomic_load_n(&queries_done, __ATOMIC_RELAXED) - queries < 2)
		usleep(100);
}

static void *reader(void *unused)
{
	while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE))
	{
		read_pad();
		__atomic_add_fetch(&reads_done, 1, __ATOMIC_RELAXED);
		usleep(50);
	}
	return NULL;
}

static void *asker(void *unused)
{
	struct port_window_status status;
	while (!__atomic_load_n(&stop, __ATOMIC_ACQUIRE))
	{
		port_window_answer();
		port_window_read_status(&status);
		port_window_wanted();
		__atomic_add_fetch(&queries_done, 1, __ATOMIC_RELAXED);
		usleep(30);
	}
	return NULL;
}

/* Use the window from three threads at once. Return 1 if a check failed and
   0 otherwise. The main thread presents frames and queues random events. The
   other threads read the gamepad (reader) and query the window (asker).
   Slow down opening so both threads also run while the window opens. */
static int threads(void)
{
	struct port_window_status status;
	pthread_t first, second;
	unsigned seed = 1;
	int i, k;
	setenv("HALO2_PORT_WINDOW", "1", 1);
	setenv("HALO2_PORT_WINDOW_TITLE_RATE", "1", 1);
	setenv("HALO2_PORT_WINDOW_SCALE", "auto", 1);
	slow_window = 1;
	alarm(60);
	if (pthread_create(&first, NULL, reader, NULL) || pthread_create(&second, NULL, asker, NULL))
	{
		check("threads", "both workers start", 0);
		return 1;
	}
	wait_for_workers();
	for (i = 0; i < 1500; i++)
	{
		present();
		/* Keep both workers running throughout the frames. */
		if (i % 2 == 0)
			wait_for_workers();
		for (k = 0; k < 6; k++)
			switch (rand_r(&seed) % 6)
			{
			case 0:
				push_key(rand_r(&seed) % 600, rand_r(&seed) & 1);
				break;
			case 1:
				push_motion((int)(rand_r(&seed) % 100) - 50, (int)(rand_r(&seed) % 100) - 50);
				break;
			case 2:
				push_button((int)(rand_r(&seed) % 10), rand_r(&seed) & 1);
				break;
			case 3:
				push_wheel((int)(rand_r(&seed) % 9) - 4);
				break;
			case 4:
				push_focus(rand_r(&seed) & 1);
				break;
			default:
				push_window((int)(rand_r(&seed) % WINDOW_CLOSE));
				break;
			}
	}
	__atomic_store_n(&stop, 1, __ATOMIC_RELEASE);
	pthread_join(first, NULL);
	pthread_join(second, NULL);
	alarm(0);
	port_window_read_status(&status);
	check("threads", "1500 frames drawn while another thread reads the gamepad and a third asks for answers and the "
		"status", status.frames + status.undrawn == 1500 && status.reads > 500);
	printf("done %d\n", failures);
	return failures != 0;
}
