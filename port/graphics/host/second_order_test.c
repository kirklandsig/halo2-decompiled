/* Turning on the second thread must give the same picture and the same
   answers. Each request counts once, in order, even when the game reuses
   its memory straight away. A slow draw can leave one picture to finish.
   If the host refuses a thread, the game draws alone. Closing must finish
   the last picture and leave no work or thread behind.

   Run with python3 -B port/small_tests.py second_order_test or with the layer headers ready.

   out=build/port/graphics
   clang --target=x86_64-linux-gnu -std=gnu99 -O2 -Wno-ignored-attributes -Wno-pointer-to-int-cast \
       -Wno-int-to-pointer-cast -I$out/layer/platform -ffunction-sections -fdata-sections \
       port/graphics/host/second_order_test.c -Wl,--gc-sections -lpthread -lm \
       -o build/second_order_test && build/second_order_test
*/
#define _GNU_SOURCE
#include <pthread.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <xmmintrin.h>

enum step
{
	clear, state, draw, push, words, lock, vertices, read_picture, end_query, query, swap, catch_up, pause_reader,
	no_thread, full, too_big, lose_card, close_window, level, rounding, quit
};
static char const *const names[] = {
	"clear", "state", "draw", "push", "end push", "lock", "vertices", "read picture", "end query", "query",
	"swap", "catch up", "pause",
	"no thread", "full", "too big", "lose card", "close window", "level", "rounding", "quit"
};

/* Orders left for a decision                   Why
   clear, reader never starts                   A successful start can be delayed by sleep.
   clear, draw, reader never wakes, lock        A phone can sleep for minutes and still have a working reader.
   clear, quit, reader never wakes              The reader must finish before the queue can be reused.
   clear, draw, driver never returns, lock      A second attempt could repeat a draw already made.
   clear, swap, game never takes window         The window owns the pixels until the game returns them.
   clear, reader stops holding the lock, quit   Another thread cannot unlock its mutex.
   clear, quit, host stops inside join          The host alone can finish removing a thread after its last instruction. */
enum { depth = 6 };
struct path { unsigned char n, steps[depth]; };
static struct path trial;
static int releasing;

/* Every shorter nonempty prefix of this trial has already passed. */
static void require(int good, char const *rule)
{
	if (good)
		return;
	fprintf(stderr, "FAIL %s:", rule);
	for (unsigned i = 0; i < trial.n; i++)
		fprintf(stderr, " %s%s", i ? "-> " : "", names[trial.steps[i]]);
	fprintf(stderr, "%s\n", releasing ? " -> quit" : "");
	exit(1);
}

/* Give the real reader a turn at a time. At its first idle poll it yields
   to the game. The next turn starts at the byte count it published.
   A game wait can instead expire a few times before the reader runs.
   Use the window handoff of host/threads_test.c with two simulated IDs
   on one host thread. */
#include "../graphics_thread_id.h"
static int reader, live, refused, failed_start, paused, ticks, threaded;
static unsigned reader_sse;
static jmp_buf idle;
static void turn(void);
static void poll_queue(void);
static int wait_for_reader(pthread_mutex_t *lock);
static int wait_for_game(pthread_mutex_t *lock);
static int start(void *(*routine)(void *));
static void *(*worker)(void *);
static int join(void);
#define port_this_thread() ((port_thread_id)(1 + reader))
#define pthread_create(t, a, f, p) start(f)
#define pthread_join(t, p) join()
#define pthread_cond_clockwait(c, m, clock, until) wait_for_reader(m)
#define pthread_cond_wait(c, m) wait_for_game(m)
#define _mm_pause() poll_queue()
#include "../graphics_second.c"
#undef _mm_pause
#define port_second_mode() (threaded ? port_second_mode() : PORT_SECOND_OFF)
#include "../graphics_calls.c"
#include "../graphics_calls_after.c"
#include "../graphics_push.c"

/* Reenter at the published cursor after yielding at the idle poll. */
static void turn(void)
{
	if (!live)
		return;
	unsigned game_sse = _mm_getcsr();
	_mm_setcsr(reader_sse);
	reader = 1;
	if (!setjmp(idle))
		worker(NULL);
	else
		require(!port_second_ending, "reader still waiting at shutdown");
	reader = 0;
	reader_sse = _mm_getcsr();
	_mm_setcsr(game_sse);
}

/* A waiting game can run the reader immediately or after several timeouts. */
static void poll_queue(void)
{
	if (reader)
		longjmp(idle, 1);
	if (!paused)
		turn();
}

/* Start the reader immediately unless the host refuses the request. */
static int start(void *(*routine)(void *))
{
	worker = routine;
	if (refused)
	{
		require(!failed_start, "retry after the host refused the drawing thread");
		failed_start = 1;
		return EAGAIN;
	}
	live = 1;
	reader_sse = _mm_getcsr();
	turn();
	return 0;
}

/* Give the reader its last turn after the game signals the end. */
static int join(void)
{
	require(live && port_second_ending, "join after stop");
	turn();
	live = 0;
	return 0;
}

/* Give each clock wait a fixed cost and a chance to run the other side. */
static int wait_for_reader(pthread_mutex_t *lock)
{
	require(++ticks <= 200, "no progress");
	pthread_mutex_unlock(lock);
	if (paused)
		paused--;
	else
		turn();
	pthread_mutex_lock(lock);
	return ETIMEDOUT;
}

/* The game returns the window loan before the reader can continue. */
static int wait_for_game(pthread_mutex_t *lock)
{
	require(reader && port_second_window_waiting(), "reader waits for a picture");
	pthread_mutex_unlock(lock);
	reader = 0;
	port_second_take_window();
	reader = 1;
	pthread_mutex_lock(lock);
	return 0;
}

/* A device with a single pixel. Record the first and last indices,
   depth setting and rounding mode at each indexed draw and the pixel
   at each lock. */
struct record
{
	unsigned pixel, result, swaps, shown, n;
	unsigned event[3 * depth + 2];
};
static struct record device;
static int window, card;
static unsigned pictures;
static UINT answers[depth];
static struct port_device_words pointer;
static DWORD buffer[2 * depth];
struct port_graphics_state port_graphics;
DWORD D3D__RenderState[PORT_RENDER_STATE_COUNT];
DWORD D3D__TextureState[PORT_TEXTURE_STAGES][PORT_TEXTURE_STATE_COUNT];

/* Record the side effect when the call actually runs. */
static void note(enum step what, unsigned data)
{
	require(device.n < sizeof(device.event) / sizeof(*device.event), "extra calls");
	device.event[device.n++] = (what << 24) | data;
}

void WINAPI port_D3DDevice_SetRenderState(D3DRENDERSTATETYPE key, DWORD value)
{
	port_push_run();
	D3D__RenderState[key] = value;
	note(state, value);
}

void WINAPI port_D3DDevice_GetRenderState(D3DRENDERSTATETYPE key, DWORD *value)
{
	*value = D3D__RenderState[key];
}

void WINAPI port_D3DDevice_Clear(DWORD count, void const *rect, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
	port_push_run();
	note(clear, device.pixel = color);
}

void WINAPI port_D3DDevice_DrawVertices(D3DPRIMITIVETYPE kind, UINT first, UINT n)
{
	require(0, "indexed draw lost its indices");
}

void WINAPI port_D3DDevice_DrawIndexedVertices(D3DPRIMITIVETYPE kind, UINT n, void const *data)
{
	WORD const *indices = data;
	port_push_run();
	device.pixel = indices[0] + 16 * indices[n - 1] + 256 * D3D__RenderState[D3DRS_ZENABLE];
	note(draw, device.pixel | (_mm_getcsr() & 0x6000));
}

void port_draw_begin(D3DPRIMITIVETYPE kind) {}
void port_draw_end(void) { note(push, ++device.pixel); }
void port_vertex_end(void) {}
void port_visibility_clear(DWORD value) {}
void port_visibility_enable(DWORD value) {}

void WINAPI port_D3DTexture_LockRect(struct D3DTexture *t, UINT level, D3DLOCKED_RECT *out, void const *r, DWORD flags)
{
	note(lock, device.pixel);
}

void WINAPI port_D3DSurface_LockRect(struct D3DSurface *surface, D3DLOCKED_RECT *out, void const *r, DWORD flags)
{
	note(read_picture, device.pixel);
}

BOOL WINAPI port_D3DResource_IsBusy(struct D3DResource *resource)
{
	note(vertices, device.pixel);
	return 0;
}

HRESULT WINAPI port_D3DDevice_EndVisibilityTest(DWORD index)
{
	port_push_run();
	note(end_query, device.result = device.pixel);
	return S_OK;
}

HRESULT WINAPI port_D3DDevice_GetVisibilityTestResult(DWORD index, UINT *pixels, ULONGLONG *time)
{
	*pixels = device.result;
	return S_OK;
}

int port_visibility_counted(DWORD index, UINT *pixels, ULONGLONG *time)
{
	*pixels = device.result;
	return 1;
}

static void show(void *picture)
{
	require(!reader && *(unsigned *)picture == device.pixel, "picture on the game thread");
	device.shown++;
}

void WINAPI port_D3DDevice_Swap(DWORD flags)
{
	port_push_run();
	if (window && card)
	{
		if (port_second_here())
			port_second_show_window(show, &device.pixel);
		else
			show(&device.pixel);
	}
	note(swap, device.pixel);
	device.swaps++;
}

void WINAPI port_D3DDevice_Reset(D3DPRESENT_PARAMETERS *p) { note(level, device.pixel); }
void WINAPI port_D3DDevice_Release(void) { port_push_run(); note(quit, device.pixel); }
void port_swap_pace(void) { port_second_go(); }
void port_swap_finish(int queued) {}
void port_pace_wake(void) {}
int port_vulkan_on(void) { return card; }
int port_film_on_screen(void) { return 0; }
int port_record_active(void) { return 0; }
void port_stop_begin(void) {}
void port_stop_end(void) {}
void port_cores_second(void) {}
void port_cores_picture(int second) {}
void port_time_enter(int part) {}
void port_time_leave(void) {}
void port_time_second_thread(void) {}
void port_target_window_answer(void) {}
int port_host_fault_stack(void) { return 0; }
void port_graphics_note(char const *message) {}
long port_raster_processors(void) { return 2; }
unsigned short port_raster_x87_control(void) { return 0; }
void port_calls_check_done(void) {}
void port_calls_check_target(struct D3DPixelContainer const *target) {}
void port_calls_check_draw(UINT first, UINT count, WORD const *indices) {}

/* The large calls fill nearly all the ring. Check both ends of each
   reservation, including the first call after a wrap. */
enum { block_words = (PORT_SECOND_LARGEST - 2 * sizeof(struct port_second_head)) / sizeof(unsigned) };
static unsigned blocks, completed;
static void check_block(void const *at)
{
	unsigned const *data = at;
	completed++;
	require(data[0] == completed && data[block_words - 1] == ~completed, "overwritten or reordered block");
}

/* The step number distinguishes consecutive uses of the same memory. */
static void play(enum step action, unsigned value)
{
	static WORD indices[PORT_SECOND_LARGEST / sizeof(WORD)];
	UINT pixels;
	switch (action)
	{
	case clear:
		port_game_D3DDevice_Clear(0, NULL, 0, value, 1, 0);
		break;
	case state:
		port_game_D3DDevice_SetRenderState(D3DRS_ZENABLE, value);
		break;
	case draw:
	case too_big:
	{
		unsigned n = action == draw ? 128 : sizeof(indices) / sizeof(*indices);
		indices[0] = value;
		indices[n - 1] = value + 1;
		port_game_D3DDevice_DrawIndexedVertices(D3DPT_TRIANGLESTRIP, n, indices);
		indices[0] = indices[n - 1] = 99;
		break;
	}
	case push:
	case words:
		*pointer.push++ = D3DPUSH_ENCODE(D3DPUSH_SET_BEGIN_END, 1);
		*pointer.push++ = 0;
		if (action == words)
		{
			port_D3DDevice_EndPush(pointer.push);
			pointer.push[-2] = 0;
		}
		break;
	case lock:
		port_game_D3DTexture_LockRect(NULL, 0, NULL, NULL, 0);
		require(port_push_read == pointer.push, "lock before push words");
		break;
	case vertices:
		port_game_D3DResource_IsBusy(NULL);
		require(port_push_read == pointer.push, "vertex reuse before push words");
		break;
	case read_picture:
		port_game_D3DSurface_LockRect(NULL, NULL, NULL, 0);
		require(port_push_read == pointer.push, "picture read before push words");
		break;
	case end_query:
		port_game_D3DDevice_EndVisibilityTest(3);
		break;
	case query:
		port_game_D3DDevice_GetVisibilityTestResult(3, &pixels, NULL);
		if (threaded)
			require(pixels == answers[value - 1], "query answer");
		else
			answers[value - 1] = pixels;
		break;
	case swap:
		port_game_D3DDevice_Swap(0);
		pictures++;
		break;
	case catch_up: paused = 0; turn(); break;
	case pause_reader: paused = 3; break;
	case no_thread: refused = 1; break;
	case full:
		if (live && port_calls_queued())
			for (int i = 0; i < 4; i++)
			{
				unsigned *data = port_second_call(check_block, block_words * sizeof(*data));
				require(data != NULL, "large call refused");
				data[0] = ++blocks;
				data[block_words - 1] = ~blocks;
			}
		break;
	case lose_card:
	case close_window:
		/* A present still waiting for the reader can no longer reach
		   the old display. A reset restores only the card. */
		device.shown = 0;
		if (action == lose_card)
			card = 0;
		else
			window = 0;
		break;
	case level:
		port_game_D3DDevice_Reset(NULL);
		card = 1;
		break;
	case rounding:
		_mm_setcsr(_mm_getcsr() ^ 0x2000);
		break;
	case quit:
		port_game_D3DDevice_Release();
		break;
	}
}

/* Keep the unfinished calls and the state left by finished ones.
   Keep the positions too, since the same calls can need a pad at one
   position and none at another. All paths start close to the end of
   the byte counter. */
struct key
{
	unsigned filled, written, read, flags, raw, pixel, result, setting, game_round, reader_round;
	unsigned sent, tests, outstanding, large;
	unsigned pending[depth * 3 + 2];
};
static struct record plain;
static unsigned setting, initial_sse;

/* Compare the effects already visible, then force the rest out with release. */
static struct key replay(int second)
{
	struct key key = {0};
	DWORD value;
	threaded = second;
	_mm_setcsr(initial_sse);
	device = (struct record){0};
	D3D__RenderState[D3DRS_ZENABLE] = pictures = 0;
	port_graphics.device = (void *)&pointer;
	port_graphics.push_start = port_push_read = pointer.push = buffer;
	port_graphics.push_words = sizeof(buffer) / sizeof(*buffer);
	card = window = 1;
	blocks = completed = releasing = 0;
	refused = failed_start = paused = ticks = port_second_failed = 0;
	port_second_read = port_second_filled = port_second_written = 0u - 192;
	for (unsigned i = 0; i < trial.n; i++)
	{
		play(trial.steps[i], i + 1);
		require(pictures - device.swaps <= 1, "more than one picture behind");
		require(live || port_second_read == port_second_filled, "work left for a stopped reader");
	}
	port_game_D3DDevice_GetRenderState(D3DRS_ZENABLE, &value);
	if (second)
	{
		require(value == setting, "state read");
		require(device.n <= plain.n && !memcmp(device.event, plain.event, device.n * sizeof(unsigned)), "call order");
		key.filled = port_second_filled;
		key.read = port_second_read;
		key.written = port_second_written;
		key.flags = port_calls_open | port_calls_away << 1 | live << 2 | refused << 3 |
			window << 4 | card << 5 | paused << 6 | failed_start << 8;
		key.raw = pointer.push - port_push_read;
		key.game_round = _mm_getcsr();
		key.reader_round = live ? reader_sse : 0;
		key.sent = port_calls_away ? port_rounding_sent[0] : 0;
		key.tests = port_calls_away ? port_calls_tests[0] : 0;
		key.outstanding = pictures - device.swaps;
		key.large = blocks - completed;
		key.pixel = device.pixel;
		key.result = device.result;
		key.setting = D3D__RenderState[D3DRS_ZENABLE];
		memcpy(key.pending, plain.event + device.n, (plain.n - device.n) * sizeof(unsigned));
	}
	else
		setting = value;
	unsigned const before = _mm_getcsr();
	releasing = trial.steps[trial.n - 1] != quit;
	if (releasing)
		play(quit, 0);
	require(blocks == completed, "lost large call");
	require(before == _mm_getcsr(), "drawing changed the game's rounding");
	require(port_push_read == pointer.push, "push words left at shutdown");
	require(!live && !port_calls_away && !port_calls_open && !port_second_window_waiting() &&
		port_second_read == port_second_filled && port_second_written == port_second_read, "shutdown");
	if (second)
		require(!memcmp(&device, &plain, sizeof(device)), "device differs from plain drawing");
	else
		plain = device;
	return key;
}

enum { slots = 1 << 18 };
static struct key seen[slots];
static struct path paths[slots];
static unsigned used[slots], searches;

/* Compare the keys in full, even when two positions in the table coincide. */
static int novel(struct key const *key)
{
	unsigned h = 0;
	unsigned char const *p = (void const *)key;
	for (unsigned i = 0; i < sizeof(*key); i++)
		h = 31 * h + p[i];
	for (h %= slots; used[h]; h = (h + 1) % slots)
		if (!memcmp(&seen[h], key, sizeof(*key)))
			return 0;
	used[h] = 1;
	seen[h] = *key;
	return 1;
}

/* Breadth first. Each order ends with release, including orders that
   were still in the middle of a picture. */
int main(void)
{
	unsigned n = 1;
	initial_sse = _mm_getcsr();
	setenv("HALO2_PORT_SECOND_THREAD", "1", 1);
	for (unsigned i = 0; i < n; i++)
		for (enum step action = clear; action <= quit; action++)
		{
			trial = paths[i];
			trial.steps[trial.n++] = action;
			replay(0);
			struct key key = replay(1);
			searches++;
			if (action != quit && trial.n < depth && novel(&key))
			{
				require(n < slots, "room for the search");
				paths[n++] = trial;
			}
		}
	require(searches && trial.n == depth, "orders reach the requested depth");
	printf("PASS %u orders through %d steps, %u states expanded\n", searches, depth, n);
	return 0;
}
