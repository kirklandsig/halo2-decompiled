/* port/graphics/graphics_calls.c: every call the game makes of the device comes through this file and
   graphics_calls_after.c, under the name the game's objects have for it (the push buffer's own calls
   aside, graphics_push.c, which stay on the game's thread). Each goes on to the device's function at
   once; or, with a second thread for the drawing (graphics_second.h), it is one of these:

   - It is queued. The queue copies arguments the game may change right after
     the call, just as the console's device takes those words at the call.
     For data the device reads only when it draws, the queue keeps the game's
     addresses and copies changed pieces before each draw, as described below.
   - Swap closes the queue with a present. The game paces the picture
     and can run its next tick before taking the device back.
   - It is a question the queue's side can answer: a state read back, a count of pixels that is there.
   - It has to find the device's work done: the game asks for memory it is about to write, creates,
     releases or locks (graphics_calls_after.c). The queue is emptied first, and the
     device is then the game's thread's, as without the second thread.

   Start at port_call_room for an ordinary call and port_draw_call_room for a draw.
   port_calls_queued decides whether to queue the call. port_calls_give hands the device
   to the drawing thread. port_calls_finish waits for the queued calls and takes it back.

   What the device looks at in the game's memory only when it draws are the headers of the textures, the
   palettes, the targets and the vertex buffers, the vertices' layout and the stipple pattern. A picture's
   queued draws find copies of them: before each draw the game's thread compares them with those it sent
   last, and sends the ones that changed (port_calls_look). Vertex buffers and texels are not copied: the game
   asks before it writes over what a draw may still read, and gives no block of its caches away in the
   picture that used it. HALO2_PORT_SECOND_THREAD=check looks for changes to the memory while calls
   are queued (graphics_calls_check.c). */

#define _GNU_SOURCE
#include <fenv.h>
#include <stddef.h>
#include <string.h>
#include <xmmintrin.h>

#include "graphics_calls_internal.h"
#include "graphics_shapes.h"
#include "graphics_target.h"
#include "graphics_thread_id.h"
#include "graphics_visibility.h"
#include "graphics_vulkan.h"

/* the calls below that are written out, by the names the game has for them */
PORT_CALL_NAMED(D3DDevice_SetRenderState, "_D3DDevice_SetRenderState@8");
PORT_CALL_NAMED(D3DDevice_SetRenderStateNotInline, "_D3DDevice_SetRenderStateNotInline@8");
PORT_CALL_NAMED(D3DDevice_SetRenderState_Simple, "_D3DDevice_SetRenderState_Simple@8");
PORT_CALL_NAMED(D3DDevice_SetRenderState_ZEnable, "_D3DDevice_SetRenderState_ZEnable@4");
PORT_CALL_NAMED(D3DDevice_GetRenderState, "_D3DDevice_GetRenderState@8");
PORT_CALL_NAMED(D3DDevice_SetTextureStageState, "_D3DDevice_SetTextureStageState@12");
PORT_CALL_NAMED(D3DDevice_GetTextureStageState, "_D3DDevice_GetTextureStageState@12");
PORT_CALL_NAMED(D3DDevice_SetViewport, "_D3DDevice_SetViewport@4");
PORT_CALL_NAMED(D3DDevice_GetViewport, "_D3DDevice_GetViewport@4");
PORT_CALL_NAMED(D3DDevice_SetPixelShaderProgram, "_D3DDevice_SetPixelShaderProgram@4");
PORT_CALL_NAMED(D3DDevice_SetVertexShaderConstant, "_D3DDevice_SetVertexShaderConstant@12");
PORT_CALL_NAMED(D3DDevice_SetVertexShaderConstantFast, "_D3DDevice_SetVertexShaderConstantFast@12");
PORT_CALL_NAMED(D3DDevice_LoadVertexShaderProgram, "_D3DDevice_LoadVertexShaderProgram@8");
PORT_CALL_NAMED(D3DDevice_SelectVertexShaderDirect, "_D3DDevice_SelectVertexShaderDirect@8");
PORT_CALL_NAMED(D3DDevice_SetVertexShaderInputDirect, "_D3DDevice_SetVertexShaderInputDirect@12");
PORT_CALL_NAMED(D3DDevice_SetTexture, "_D3DDevice_SetTexture@8");
PORT_CALL_NAMED(D3DDevice_SetPalette, "_D3DDevice_SetPalette@8");
PORT_CALL_NAMED(D3DDevice_SetRenderTarget, "_D3DDevice_SetRenderTarget@8");
PORT_CALL_NAMED(D3DDevice_SetRenderTargetFast, "_D3DDevice_SetRenderTargetFast@12");
PORT_CALL_NAMED(D3DDevice_SetStipple, "_D3DDevice_SetStipple@4");
PORT_CALL_NAMED(D3DDevice_Begin, "_D3DDevice_Begin@4");
PORT_CALL_NAMED(D3DDevice_End, "_D3DDevice_End@0");
PORT_CALL_NAMED(D3DDevice_DrawVertices, "_D3DDevice_DrawVertices@12");
PORT_CALL_NAMED(D3DDevice_DrawIndexedVertices, "_D3DDevice_DrawIndexedVertices@12");
PORT_CALL_NAMED(D3DDevice_Clear, "_D3DDevice_Clear@24");
PORT_CALL_NAMED(D3DDevice_EndVisibilityTest, "_D3DDevice_EndVisibilityTest@4");
PORT_CALL_NAMED(D3DDevice_GetVisibilityTestResult, "_D3DDevice_GetVisibilityTestResult@12");

int port_calls_open, port_calls_away;
/* the thread whose calls are queued: the game's main one, which draws */
static port_thread_id port_calls_thread;

/* ---- what the device looks at when it draws ---- */

/* port_pieces: where each piece starts in struct port_looked_at and how many bytes it has. The entries stand in
   the order of enum port_piece (graphics_calls_internal.h), which gives a piece its number here. */
#define PORT_PIECE(member) { offsetof(struct port_looked_at, member), sizeof(((struct port_looked_at *)0)->member) }
#define PORT_PIECE_FOUR(member, first) \
	PORT_PIECE(member[first]), PORT_PIECE(member[first + 1]), PORT_PIECE(member[first + 2]), PORT_PIECE(member[first + 3])
static struct
{
	unsigned short at, bytes;
} const port_pieces[PORT_PIECES] = {
	PORT_PIECE_FOUR(textures, 0), PORT_PIECE_FOUR(palettes, 0), PORT_PIECE(target), PORT_PIECE(depth), PORT_PIECE(table),
	PORT_PIECE(pattern), PORT_PIECE_FOUR(streams, 0), PORT_PIECE_FOUR(streams, 4), PORT_PIECE_FOUR(streams, 8),
	PORT_PIECE_FOUR(streams, 12)
};

void const *port_game_piece_addresses[PORT_PIECES];
DWORD port_looked_streams[PORT_CALL_STREAMS][PORT_STREAM_WORDS];
/* the pieces as they were sent last */
static struct port_looked_at port_looked_sent;
/* the device's: the copies its draws read, and the textures' headers they stand for */
static struct port_looked_at port_looked_copy;
static struct D3DBaseTexture *port_looked_textures[PORT_TEXTURE_STAGES];

/* what the device is given in place of a piece of the game's: the copy, or none */
static void *port_piece_copy(unsigned piece, void const *original)
{
	return original ? (unsigned char *)&port_looked_copy + port_pieces[piece].at : NULL;
}

void const *port_calls_header_of(void const *header)
{
	size_t const at = (size_t)((unsigned char const *)header - (unsigned char const *)port_looked_copy.textures);
	return at < sizeof(port_looked_copy.textures) ? port_looked_textures[at / sizeof(port_looked_copy.textures[0])] : header;
}

/* Keeps a stream's three words as the game gave them, and replaces the address of its buffer's header in WORDS
   with the copy's. The first word is that address. Below PORT_STREAM_HEADER_MIN it names nothing the device
   can read: the word stays as it is, and the stream has no piece to copy. */
static void port_calls_stream(unsigned stream, DWORD words[PORT_STREAM_WORDS])
{
	DWORD const address = words[PORT_STREAM_BUFFER];
	void const *header = address < PORT_STREAM_HEADER_MIN ? NULL : (void const *)PORT_LOAD(void const *, address);
	memcpy(port_looked_streams[stream], words, sizeof(port_looked_streams[stream]));
	port_game_piece_addresses[PORT_PIECE_STREAM + stream] = header;
	if (header)
		words[PORT_STREAM_BUFFER] = (DWORD)PORT_STORE(port_piece_copy(PORT_PIECE_STREAM + stream, header));
}

struct port_call_piece
{
	unsigned piece;
	unsigned char words[];
};

static void port_run_piece(void const *at)
{
	struct port_call_piece const *call = at;
	memcpy((unsigned char *)&port_looked_copy + port_pieces[call->piece].at, call->words, port_pieces[call->piece].bytes);
}

#define PORT_SSE_EXCEPTION_FLAGS 0x3fu

/* the second thread rounds as the game's does */
struct port_call_rounding
{
	fenv_t environment;
	unsigned sse;
};
static unsigned port_rounding_sent[2];   /* both units' control words, as they were sent last */

static void port_run_rounding(void const *at)
{
	struct port_call_rounding const *call = at;
	fesetenv(&call->environment);
	_mm_setcsr(call->sse);
}

static void port_calls_round(void)
{
	/* Ignore the SSE exception flags when comparing rounding controls. */
	unsigned const now[2] = { _mm_getcsr() & ~PORT_SSE_EXCEPTION_FLAGS, port_raster_x87_control() };
	struct port_call_rounding *call;
	if (!memcmp(now, port_rounding_sent, sizeof(now)))
		return;
	memcpy(port_rounding_sent, now, sizeof(now));
	call = port_second_call(port_run_rounding, sizeof(*call));
	fegetenv(&call->environment);
	call->sse = now[0];
}

/* Queues changes to the rounding controls and the data the device reads
   at draw time. Compares each piece with the last copy sent. */
static void port_calls_look(void)
{
	unsigned piece;
	port_calls_round();
	for (piece = 0; piece < PORT_PIECES; piece++)
	{
		void const *original = port_game_piece_addresses[piece];
		unsigned char *sent = (unsigned char *)&port_looked_sent + port_pieces[piece].at;
		size_t const bytes = port_pieces[piece].bytes;
		struct port_call_piece *call;
		if (!original || !memcmp(sent, original, bytes))
			continue;
		memcpy(sent, original, bytes);
		call = port_second_call(port_run_piece, sizeof(*call) + bytes);
		call->piece = piece;
		memcpy(call->words, sent, bytes);
	}
}

/* ---- the device given to the second thread, and taken back ----

   port_calls_give runs pending push words and saves the states the game
   can read back. It saves the game's pointers and points the device at
   its own copies. port_calls_look queues the contents of those copies
   before a draw needs them. port_calls_finish waits for the queued calls
   and restores the game's pointers, including changes made while queuing. */

/* what the game reads back of the states it set: the tables as they are once every queued call has run */
static struct
{
	DWORD render[PORT_RENDER_STATE_COUNT];
	DWORD stage[PORT_TEXTURE_STAGES][PORT_TEXTURE_STATE_COUNT];
	D3DVIEWPORT8 viewport;
} port_calls_states;
/* the visibility tests ended in calls that may still be queued, a bit each */
static DWORD port_calls_tests[PORT_VISIBILITY_TESTS / 32];

static void port_calls_give(void)
{
	unsigned i;
	port_push_run();
	memcpy(port_calls_states.render, D3D__RenderState, sizeof(port_calls_states.render));
	memcpy(port_calls_states.stage, D3D__TextureState, sizeof(port_calls_states.stage));
	port_calls_states.viewport = port_graphics.viewport;
	memset(port_calls_tests, 0, sizeof(port_calls_tests));
	memset(port_game_piece_addresses, 0, sizeof(port_game_piece_addresses));
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		port_game_piece_addresses[PORT_PIECE_TEXTURE + i] = port_looked_textures[i] = port_graphics.textures[i];
		port_graphics.textures[i] = port_piece_copy(PORT_PIECE_TEXTURE + i, port_graphics.textures[i]);
		port_game_piece_addresses[PORT_PIECE_PALETTE + i] = port_graphics.palettes[i];
		port_graphics.palettes[i] = port_piece_copy(PORT_PIECE_PALETTE + i, port_graphics.palettes[i]);
	}
	port_game_piece_addresses[PORT_PIECE_TARGET] = port_graphics.render_target;
	port_graphics.render_target = port_piece_copy(PORT_PIECE_TARGET, port_graphics.render_target);
	port_game_piece_addresses[PORT_PIECE_DEPTH] = port_graphics.depth_target;
	port_graphics.depth_target = port_piece_copy(PORT_PIECE_DEPTH, port_graphics.depth_target);
	port_game_piece_addresses[PORT_PIECE_TABLE] = port_attributes;
	port_attributes = port_piece_copy(PORT_PIECE_TABLE, port_attributes);
	port_game_piece_addresses[PORT_PIECE_PATTERN] = port_graphics.stipple;
	port_graphics.stipple = port_piece_copy(PORT_PIECE_PATTERN, port_graphics.stipple);
	for (i = 0; i < port_graphics.stream_count; i++)
		port_calls_stream(i, port_graphics.streams[i]);
	if (port_second_mode() == PORT_SECOND_CHECK)
	{
		port_calls_check_target(port_game_piece_addresses[PORT_PIECE_TARGET]);
		port_calls_check_target(port_game_piece_addresses[PORT_PIECE_DEPTH]);
	}
	port_calls_away = 1;
	/* no control words are like this, so port_calls_round sends the real ones */
	memset(port_rounding_sent, 0xff, sizeof(port_rounding_sent));
	port_calls_round();
}

void port_calls_finish(void)
{
	unsigned i;
	if (!port_calls_away)
		return;
	if (!port_same_thread(port_calls_thread, port_this_thread()))
	{
		/* (it could not wait: the queue has one writer. No thread of the game's but the main one was
		   seen to ask) */
		port_graphics_note("graphics: another thread of the game's than the one that draws asked the device while a second "
			"thread draws: not waited for");
		return;
	}
	port_second_wait();
	port_calls_away = 0;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		port_graphics.textures[i] = (struct D3DBaseTexture *)port_game_piece_addresses[PORT_PIECE_TEXTURE + i];
		port_graphics.palettes[i] = (struct D3DPalette *)port_game_piece_addresses[PORT_PIECE_PALETTE + i];
	}
	port_graphics.render_target = (struct D3DSurface *)port_game_piece_addresses[PORT_PIECE_TARGET];
	port_graphics.depth_target = (struct D3DSurface *)port_game_piece_addresses[PORT_PIECE_DEPTH];
	port_attributes = port_game_piece_addresses[PORT_PIECE_TABLE];
	port_graphics.stipple = (DWORD *)port_game_piece_addresses[PORT_PIECE_PATTERN];
	for (i = 0; i < port_graphics.stream_count; i++)
		if (port_game_piece_addresses[PORT_PIECE_STREAM + i])
			port_graphics.streams[i][PORT_STREAM_BUFFER] =
				(DWORD)PORT_STORE(port_game_piece_addresses[PORT_PIECE_STREAM + i]);
	if (port_second_mode() == PORT_SECOND_CHECK)
		port_calls_check_done();
	if (!port_calls_open)
		port_swap_finish(1);
}

/* The poll immediately after bink_render_movie_quad can return the loan
   before Swap. Keep the whole film picture on the game's thread.
   Tests that omit the runtime have no film player. */
extern int port_gamepad_film_shown(void) __attribute__((weak));

static int port_calls_film(void)
{
	return port_gamepad_film_shown && port_gamepad_film_shown();
}

/* Records the game's drawing thread and decides whether it can queue calls
   after a clear on that thread. The first clear stays on the game's thread
   because it owns the window and prepares a new level's shapes.
   Only Vulkan uses the second thread. Software drawing has its own threads.
   Recording also keeps calls on the game's thread because the recorder
   needs to identify the game functions that write the push words. */
static void port_calls_begin(void)
{
	port_calls_thread = port_this_thread();
	port_calls_open = port_second_mode() != PORT_SECOND_OFF && port_vulkan_on() &&
		!port_record_active() && !port_calls_film() && port_second_ready();
}

/* Prepares to queue a call and returns 1 if queuing is open, or 0 otherwise.
   On success, hands the device to the second thread if needed and processes
   the game's pending push words. Those words have run or are in the queue
   before this call goes in. */
static int port_calls_queued(void)
{
	if (!port_calls_open)
		return 0;
	if (!port_calls_away)
		port_calls_give();
	port_push_run();
	/* An oversized block of push words takes the device back. */
	return port_calls_away;
}

PORT_GFX_CALL(D3DDevice_Swap);
static void port_run_swap(void const *at)
{
	port_D3DDevice_Swap(*(DWORD const *)at);
}

int port_calls_swap(DWORD flags)
{
	DWORD *call;
	if (!port_calls_open || port_calls_film())
		return 0;
	/* Include even the words the game wrote directly after its last draw.
	   Nothing from the next picture may follow this entry before the flip. */
	if (!port_calls_queued())
		return 0;
	port_calls_round();
	call = port_second_call(port_run_swap, sizeof(*call));
	*call = flags;
	port_calls_open = 0;
	port_swap_pace();
	return 1;
}

/* room in the queue for a call; NULL where the call is made at once, the device being this thread's then */
static void *port_call_room(void (*run)(void const *call), size_t bytes)
{
	void *room = port_calls_queued() ? port_second_call(run, bytes) : NULL;
	if (!room)
		port_calls_finish();
	return room;
}

/* Reserves room for a draw after queuing changes to the rounding controls
   and the data the device reads at draw time. Returns NULL if the game's
   thread must make the call itself. In that case it has the device back.
   The caller fills the room and then calls port_second_go. Begin leaves
   that call to port_game_D3DDevice_End. In late mode the second thread
   waits until the game needs room or waits for queued calls to finish.
   In other modes port_second_go lets the second thread run the draw. */
static void *port_draw_call_room(void (*run)(void const *call), size_t bytes)
{
	void *room = NULL;
	if (port_calls_queued())
	{
		port_calls_look();
		room = port_second_call(run, bytes);
	}
	if (!room)
		port_calls_finish();
	return room;
}

/* ---- calls queued with their words alone ----

   PORT_CALL_QUEUED_n(Name, "_Name@N", type, ...): a call of n words. It makes struct port_call_<Name>, which
   holds the words, port_run_<Name>, which makes the device's call from them, and port_game_<Name>, which queues
   them or makes the device's call at once.

   PORT_CALL_QUEUED takes the same written out: PARAMETERS in their parentheses, WORDS as the struct's members,
   LIST as the parameters' names in parentheses, and ARGUMENTS as the device's call reads them from CALL.
   PORT_CALL_LIST takes the parentheses off LIST so PORT_CALL_VALUE can initialize the argument record. */

#define PORT_CALL_LIST(...) __VA_ARGS__
#define PORT_CALL_VALUE(name, list) ((struct port_call_##name){ PORT_CALL_LIST list })
#define PORT_CALL_QUEUED(name, symbol, parameters, words, list, arguments) \
	PORT_CALL_NAMED(name, symbol); \
	struct port_call_##name \
	{ \
		words \
	}; \
	static inline __attribute__((always_inline)) void port_run_##name(void const *at) \
	{ \
		struct port_call_##name const *call = at; \
		port_##name arguments; \
	} \
	void WINAPI port_game_##name parameters \
	{ \
		struct port_call_##name *room = port_call_room(port_run_##name, sizeof(*room)); \
		if (room) \
			*room = PORT_CALL_VALUE(name, list); \
		else \
			port_run_##name(&PORT_CALL_VALUE(name, list)); \
	}
#define PORT_CALL_QUEUED_1(name, symbol, A) PORT_CALL_QUEUED(name, symbol, (A a), A a;, (a), (call->a))
#define PORT_CALL_QUEUED_2(name, symbol, A, B) \
	PORT_CALL_QUEUED(name, symbol, (A a, B b), A a; B b;, (a, b), (call->a, call->b))
#define PORT_CALL_QUEUED_3(name, symbol, A, B, C) \
	PORT_CALL_QUEUED(name, symbol, (A a, B b, C c), A a; B b; C c;, (a, b, c), (call->a, call->b, call->c))
#define PORT_CALL_QUEUED_5(name, symbol, A, B, C, D, E) \
	PORT_CALL_QUEUED(name, symbol, (A a, B b, C c, D d, E e), A a; B b; C c; D d; E e;, (a, b, c, d, e), \
		(call->a, call->b, call->c, call->d, call->e))

PORT_CALL_QUEUED_3(D3DDevice_SetVertexData2f, "_D3DDevice_SetVertexData2f@12", int, float, float)
PORT_CALL_QUEUED_3(D3DDevice_SetVertexData2s, "_D3DDevice_SetVertexData2s@12", int, short, short)
PORT_CALL_QUEUED_5(D3DDevice_SetVertexData4f, "_D3DDevice_SetVertexData4f@20", int, float, float, float, float)
PORT_CALL_QUEUED_5(D3DDevice_SetVertexData4ub, "_D3DDevice_SetVertexData4ub@20", int, BYTE, BYTE, BYTE, BYTE)
PORT_CALL_QUEUED_2(D3DDevice_SetVertexDataColor, "_D3DDevice_SetVertexDataColor@8", int, D3DCOLOR)
PORT_CALL_QUEUED_1(D3DDevice_SetShaderConstantMode, "_D3DDevice_SetShaderConstantMode@4", DWORD)
PORT_CALL_QUEUED_1(D3DDevice_SetPixelShader, "_D3DDevice_SetPixelShader@4", DWORD)
PORT_CALL_QUEUED_3(D3DDevice_SetDepthClipPlanes, "_D3DDevice_SetDepthClipPlanes@12", float, float, DWORD)
/* (the game gives no rectangles and no index buffer, and the device looks at neither) */
PORT_CALL_QUEUED_3(D3DDevice_SetScissors, "_D3DDevice_SetScissors@12", DWORD, BOOL, void const *)
PORT_CALL_QUEUED_2(D3DDevice_SetIndices, "_D3DDevice_SetIndices@8", struct D3DResource *, UINT)

/* ---- the states, which the game reads back ---- */

struct port_call_state
{
	DWORD state, value;
};

static void port_run_state(void const *at)
{
	struct port_call_state const *call = at;
	port_D3DDevice_SetRenderState((D3DRENDERSTATETYPE)call->state, call->value);
}

static void port_game_state(DWORD state, DWORD value)
{
	struct port_call_state *room = port_call_room(port_run_state, sizeof(*room));
	if (!room)
	{
		port_D3DDevice_SetRenderState((D3DRENDERSTATETYPE)state, value);
		return;
	}
	room->state = state;
	room->value = value;
	if (state < PORT_RENDER_STATE_COUNT)
		port_calls_states.render[state] = value;
}

void WINAPI port_game_D3DDevice_SetRenderState(D3DRENDERSTATETYPE state, DWORD value)
{
	port_game_state((DWORD)state, value);
}

void WINAPI port_game_D3DDevice_SetRenderStateNotInline(D3DRENDERSTATETYPE state, DWORD value)
{
	port_game_state((DWORD)state, value);
}

void WINAPI port_game_D3DDevice_SetRenderState_Simple(DWORD method, DWORD value)
{
	int const state = port_simple_state(method);
	if (state >= 0)
		port_game_state((DWORD)state, value);
}

void WINAPI port_game_D3DDevice_SetRenderState_ZEnable(DWORD value)
{
	port_game_state(D3DRS_ZENABLE, value);
}

void WINAPI port_game_D3DDevice_GetRenderState(D3DRENDERSTATETYPE state, DWORD *value)
{
	if (!port_calls_away)
		port_D3DDevice_GetRenderState(state, value);
	else if (value)
		*value = (DWORD)state < PORT_RENDER_STATE_COUNT ? port_calls_states.render[state] : 0;
}

struct port_call_stage_state
{
	DWORD stage, state, value;
};

static void port_run_stage_state(void const *at)
{
	struct port_call_stage_state const *call = at;
	port_D3DDevice_SetTextureStageState(call->stage, (D3DTEXTURESTAGESTATETYPE)call->state, call->value);
}

void WINAPI port_game_D3DDevice_SetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE state, DWORD value)
{
	struct port_call_stage_state *room = port_call_room(port_run_stage_state, sizeof(*room));
	if (!room)
	{
		port_D3DDevice_SetTextureStageState(stage, state, value);
		return;
	}
	room->stage = stage;
	room->state = (DWORD)state;
	room->value = value;
	if (stage < PORT_TEXTURE_STAGES && (DWORD)state < PORT_TEXTURE_STATE_COUNT)
		port_calls_states.stage[stage][state] = value;
}

void WINAPI port_game_D3DDevice_GetTextureStageState(DWORD stage, D3DTEXTURESTAGESTATETYPE state, DWORD *value)
{
	if (!port_calls_away)
		port_D3DDevice_GetTextureStageState(stage, state, value);
	else if (value)
		*value = stage < PORT_TEXTURE_STAGES && (DWORD)state < PORT_TEXTURE_STATE_COUNT ?
			port_calls_states.stage[stage][state] : 0;
}

static void port_run_viewport(void const *at)
{
	port_D3DDevice_SetViewport(at);
}

void WINAPI port_game_D3DDevice_SetViewport(D3DVIEWPORT8 const *viewport)
{
	D3DVIEWPORT8 *room = viewport ? port_call_room(port_run_viewport, sizeof(*room)) : NULL;
	if (!viewport)
		return;
	if (room)
		*room = port_calls_states.viewport = *viewport;
	else
		port_D3DDevice_SetViewport(viewport);
}

void WINAPI port_game_D3DDevice_GetViewport(D3DVIEWPORT8 *viewport)
{
	if (!port_calls_away)
		port_D3DDevice_GetViewport(viewport);
	else if (viewport)
		*viewport = port_calls_states.viewport;
}

/* ---- the programs and their constants ---- */

static void port_run_pixel_program(void const *at)
{
	port_D3DDevice_SetPixelShaderProgram(at);
}

static void port_run_no_pixel_program(void const *at)
{
	(void)at;
	port_D3DDevice_SetPixelShaderProgram(NULL);
}

void WINAPI port_game_D3DDevice_SetPixelShaderProgram(D3DPIXELSHADERDEF const *program)
{
	void *room = port_call_room(program ? port_run_pixel_program : port_run_no_pixel_program, program ? sizeof(*program) : 0);
	if (!room)
		port_D3DDevice_SetPixelShaderProgram(program);
	else if (program)
		memcpy(room, program, sizeof(*program));
}

struct port_call_constants
{
	int address;
	DWORD count;
	float values[][4];
};

static void port_run_constants(void const *at)
{
	struct port_call_constants const *call = at;
	port_D3DDevice_SetVertexShaderConstant(call->address, call->values, call->count);
}

static void port_game_constants(int address, void const *data, DWORD count)
{
	struct port_call_constants *room = NULL;
	if (data && count <= PORT_VERTEX_CONSTANTS)
		room = port_call_room(port_run_constants, sizeof(*room) + count * sizeof(room->values[0]));
	else
		port_calls_finish();
	if (!room)
	{
		port_D3DDevice_SetVertexShaderConstant(address, data, count);
		return;
	}
	room->address = address;
	room->count = count;
	memcpy(room->values, data, count * sizeof(room->values[0]));
}

void WINAPI port_game_D3DDevice_SetVertexShaderConstant(int address, void const *data, DWORD count)
{
	port_game_constants(address, data, count);
}

void WINAPI port_game_D3DDevice_SetVertexShaderConstantFast(int address, void const *data, DWORD count)
{
	port_game_constants(address, data, count);
}

struct port_call_load
{
	DWORD address;
	DWORD program[];
};

static void port_run_load(void const *at)
{
	struct port_call_load const *call = at;
	port_D3DDevice_LoadVertexShaderProgram(call->program, call->address);
}

void WINAPI port_game_D3DDevice_LoadVertexShaderProgram(DWORD const *program, DWORD address)
{
	size_t const bytes = program ? port_program_bytes(program) : 0;
	struct port_call_load *room = bytes ? port_call_room(port_run_load, sizeof(*room) + bytes) : NULL;
	if (!room)
	{
		port_calls_finish();
		port_D3DDevice_LoadVertexShaderProgram(program, address);
		return;
	}
	room->address = address;
	memcpy(room->program, program, bytes);
}

/* the vertices' layout: the device gets its copy, which port_calls_look brings up to date */
static D3DVERTEXATTRIBUTEFORMAT *port_game_table(D3DVERTEXATTRIBUTEFORMAT const *attributes)
{
	if (attributes)
		port_game_piece_addresses[PORT_PIECE_TABLE] = attributes;
	return port_piece_copy(PORT_PIECE_TABLE, attributes);
}

struct port_call_select
{
	D3DVERTEXATTRIBUTEFORMAT *table;
	DWORD address;
};

static void port_run_select(void const *at)
{
	struct port_call_select const *call = at;
	port_D3DDevice_SelectVertexShaderDirect(call->table, call->address);
}

void WINAPI port_game_D3DDevice_SelectVertexShaderDirect(D3DVERTEXATTRIBUTEFORMAT *attributes, DWORD address)
{
	struct port_call_select *room = port_call_room(port_run_select, sizeof(*room));
	if (!room)
	{
		port_D3DDevice_SelectVertexShaderDirect(attributes, address);
		return;
	}
	room->table = port_game_table(attributes);
	room->address = address;
}

struct port_call_streams
{
	D3DVERTEXATTRIBUTEFORMAT *table;
	UINT count;
	DWORD streams[][PORT_STREAM_WORDS];
};

static void port_run_streams(void const *at)
{
	struct port_call_streams const *call = at;
	port_D3DDevice_SetVertexShaderInputDirect(call->table, call->count, call->count ? (D3DSTREAM_INPUT *)call->streams : NULL);
}

void WINAPI port_game_D3DDevice_SetVertexShaderInputDirect(D3DVERTEXATTRIBUTEFORMAT *attributes, UINT count,
	D3DSTREAM_INPUT *streams)
{
	UINT const given = !streams ? 0 : count < PORT_CALL_STREAMS ? count : PORT_CALL_STREAMS;
	struct port_call_streams *room = port_call_room(port_run_streams, sizeof(*room) + given * sizeof(room->streams[0]));
	UINT i;
	if (!room)
	{
		port_D3DDevice_SetVertexShaderInputDirect(attributes, count, streams);
		return;
	}
	room->table = port_game_table(attributes);
	room->count = given;
	if (given)
		memcpy(room->streams, streams, given * sizeof(room->streams[0]));
	for (i = 0; i < given; i++)
		port_calls_stream(i, room->streams[i]);
	for (; given && i < PORT_CALL_STREAMS; i++)
		port_game_piece_addresses[PORT_PIECE_STREAM + i] = NULL;
}

/* ---- textures, palettes, targets, the stipple ---- */

struct port_call_texture
{
	DWORD stage;
	void *header;
};

/* Sets a stage's texture on the second thread. The device is given the stage's copy, which has one address for
   every texture, and port_looked_textures keeps the game's own header for port_calls_header_of. When the game
   has released the old texture, the change does not come here: port_game_stage leaves it to the game's thread,
   where port_resource_unset can free the texture. */
static void port_run_texture(void const *at)
{
	struct port_call_texture const *call = at;
	port_graphics.textures[call->stage] = port_piece_copy(PORT_PIECE_TEXTURE + call->stage, call->header);
	port_looked_textures[call->stage] = call->header;
}

static void port_run_palette(void const *at)
{
	struct port_call_texture const *call = at;
	port_graphics.palettes[call->stage] = port_piece_copy(PORT_PIECE_PALETTE + call->stage, call->header);
}

/* Sets up a texture or palette change for a stage. Returns 1 if the change
   is queued or queuing is open and the stage already has this texture or palette. Returns 0
   if the caller must make the change directly on the game thread.
   This includes changes where the game has already released the old
   resource and the device must unset it (port_resource_unset). */
static int port_game_stage(unsigned first, DWORD stage, void *header, void (*run)(void const *call))
{
	struct D3DResource const *before;
	struct port_call_texture *room;
	if (stage >= PORT_TEXTURE_STAGES || !port_calls_queued())
	{
		port_calls_finish();
		return 0;
	}
	before = port_game_piece_addresses[first + stage];
	if (before == header)
		return 1;
	if (before && !(before->Common & PORT_COMMON_REFCOUNT_MASK))
	{
		port_calls_finish();
		return 0;
	}
	room = port_second_call(run, sizeof(*room));
	room->stage = stage;
	room->header = header;
	port_game_piece_addresses[first + stage] = header;
	return 1;
}

void WINAPI port_game_D3DDevice_SetTexture(DWORD stage, struct D3DBaseTexture *texture)
{
	if (!port_game_stage(PORT_PIECE_TEXTURE, stage, texture, port_run_texture))
		port_D3DDevice_SetTexture(stage, texture);
}

void WINAPI port_game_D3DDevice_SetPalette(DWORD stage, struct D3DPalette *palette)
{
	if (!port_game_stage(PORT_PIECE_PALETTE, stage, palette, port_run_palette))
		port_D3DDevice_SetPalette(stage, palette);
}

struct port_call_targets
{
	struct D3DSurface *target, *depth;
};

static void port_run_targets(void const *at)
{
	struct port_call_targets const *call = at;
	port_D3DDevice_SetRenderTarget(call->target, call->depth);
}

static void port_game_targets(struct D3DSurface *target, struct D3DSurface *depth)
{
	struct port_call_targets *room = port_call_room(port_run_targets, sizeof(*room));
	if (!room)
	{
		port_D3DDevice_SetRenderTarget(target, depth);
		return;
	}
	port_game_piece_addresses[PORT_PIECE_TARGET] = target;
	port_game_piece_addresses[PORT_PIECE_DEPTH] = depth;
	if (port_second_mode() == PORT_SECOND_CHECK)
	{
		port_calls_check_target((struct D3DPixelContainer const *)target);
		port_calls_check_target((struct D3DPixelContainer const *)depth);
	}
	room->target = port_piece_copy(PORT_PIECE_TARGET, target);
	room->depth = port_piece_copy(PORT_PIECE_DEPTH, depth);
}

void WINAPI port_game_D3DDevice_SetRenderTarget(struct D3DSurface *target, struct D3DSurface *depth)
{
	port_game_targets(target, depth);
}

void WINAPI port_game_D3DDevice_SetRenderTargetFast(struct D3DSurface *target, struct D3DSurface *depth, DWORD flags)
{
	(void)flags;
	port_game_targets(target, depth);
}

static void port_run_stipple(void const *at)
{
	port_D3DDevice_SetStipple(*(DWORD *const *)at);
}

void WINAPI port_game_D3DDevice_SetStipple(DWORD *pattern)
{
	DWORD **room = port_call_room(port_run_stipple, sizeof(*room));
	if (!room)
	{
		port_D3DDevice_SetStipple(pattern);
		return;
	}
	port_game_piece_addresses[PORT_PIECE_PATTERN] = pattern;
	*room = port_piece_copy(PORT_PIECE_PATTERN, pattern);
}

/* ---- the draws ---- */

static void port_run_begin(void const *at)
{
	port_D3DDevice_Begin(*(D3DPRIMITIVETYPE const *)at);
}

void WINAPI port_game_D3DDevice_Begin(D3DPRIMITIVETYPE primitive)
{
	D3DPRIMITIVETYPE *room = port_draw_call_room(port_run_begin, sizeof(*room));
	if (room)
		*room = primitive;
	else
		port_D3DDevice_Begin(primitive);
}

static void port_run_end(void const *at)
{
	(void)at;
	port_D3DDevice_End();
}

void WINAPI port_game_D3DDevice_End(void)
{
	if (!port_draw_call_room(port_run_end, 0))
	{
		port_D3DDevice_End();
		return;
	}
	port_calls_check_draw(0, 0, NULL);
	port_second_go();
}

struct port_call_draw
{
	D3DPRIMITIVETYPE primitive;
	UINT start, count;
	WORD indices[];
};

static void port_run_draw(void const *at)
{
	struct port_call_draw const *call = at;
	port_D3DDevice_DrawVertices(call->primitive, call->start, call->count);
}

static void port_run_indexed_draw(void const *at)
{
	struct port_call_draw const *call = at;
	port_D3DDevice_DrawIndexedVertices(call->primitive, call->count, call->indices);
}

/* Return 1 if the draw was queued, or 0 if the caller must draw it on the game thread. */
static int port_game_draw(D3DPRIMITIVETYPE primitive, UINT start, UINT count, WORD const *indices)
{
	size_t const bytes = indices ? count * sizeof(*indices) : 0;
	struct port_call_draw *room = port_draw_call_room(indices ? port_run_indexed_draw : port_run_draw, sizeof(*room) + bytes);
	if (!room)
		return 0;
	room->primitive = primitive;
	room->start = start;
	room->count = count;
	if (indices)
		memcpy(room->indices, indices, bytes);
	port_calls_check_draw(start, count, indices);
	port_second_go();
	return 1;
}

void WINAPI port_game_D3DDevice_DrawVertices(D3DPRIMITIVETYPE primitive, UINT start, UINT count)
{
	if (!port_game_draw(primitive, start, count, NULL))
		port_D3DDevice_DrawVertices(primitive, start, count);
}

void WINAPI port_game_D3DDevice_DrawIndexedVertices(D3DPRIMITIVETYPE primitive, UINT count, void const *indices)
{
	if (!indices)
		port_calls_finish();
	if (!indices || !port_game_draw(primitive, 0, count, indices))
		port_D3DDevice_DrawIndexedVertices(primitive, count, indices);
}

struct port_call_clear
{
	DWORD flags;
	D3DCOLOR color;
	float z;
	DWORD stencil;
};

static void port_run_clear(void const *at)
{
	struct port_call_clear const *call = at;
	port_D3DDevice_Clear(0, NULL, call->flags, call->color, call->z, call->stencil);
}

void WINAPI port_game_D3DDevice_Clear(DWORD count, void const *rectangles, DWORD flags, D3DCOLOR color, float z, DWORD stencil)
{
	struct port_call_clear *room = NULL;
	if (count || rectangles)
		port_calls_finish();
	else
		room = port_draw_call_room(port_run_clear, sizeof(*room));
	if (room)
	{
		room->flags = flags;
		room->color = color;
		room->z = z;
		room->stencil = stencil;
		port_second_go();
		return;
	}
	port_D3DDevice_Clear(count, rectangles, flags, color, z, stencil);
	port_calls_begin();
}

static void port_run_words(void const *at)
{
	DWORD const *words = at;
	port_push_words(words + 1, words[0]);
}

void port_calls_words(DWORD const *words, DWORD count)
{
	DWORD *room;
	if (!port_calls_open)
	{
		port_calls_finish();
		port_push_words(words, count);
		return;
	}
	port_calls_look();
	room = port_second_call(port_run_words, (1 + (size_t)count) * sizeof(*words));
	if (!room)
	{
		port_calls_finish();
		port_push_words(words, count);
		return;
	}
	room[0] = count;
	memcpy(room + 1, words, count * sizeof(*words));
	port_calls_check_draw(0, 0, NULL);
	port_second_go();
}

static void port_run_vertex_anew(void const *at)
{
	(void)at;
	port_push_vertex_anew();
}

void port_calls_vertex_anew(void)
{
	if (!port_calls_open)
	{
		port_calls_finish();
		port_push_vertex_anew();
		return;
	}
	port_second_call(port_run_vertex_anew, 0);
}

/* ---- the visibility tests ---- */

static void port_run_test_end(void const *at)
{
	port_D3DDevice_EndVisibilityTest(*(DWORD const *)at);
}

HRESULT WINAPI port_game_D3DDevice_EndVisibilityTest(DWORD index)
{
	DWORD *room = NULL;
	if (index < PORT_VISIBILITY_TESTS)
		room = port_call_room(port_run_test_end, sizeof(*room));
	else
		port_calls_finish();
	if (!room)
		return port_D3DDevice_EndVisibilityTest(index);
	*room = index;
	port_calls_tests[index / 32] |= 1u << index % 32;
	return S_OK;
}

/* Gets the result of a visibility test. Returns S_OK on success or
   E_FAIL for an invalid index. On success it writes the pixel count
   to PIXELS and the timestamp to TIMESTAMP if those pointers are nonnull.
   The game reads results from earlier pictures. While the second thread
   owns the device, the game can read a completed test's count directly
   if it has not ended that test since the handoff and neither Vulkan
   checking nor visibility logging is active. Otherwise it waits for
   the queued calls and asks the device for the result. */
HRESULT WINAPI port_game_D3DDevice_GetVisibilityTestResult(DWORD index, UINT *pixels, ULONGLONG *timestamp)
{
	if (port_calls_open && port_calls_away && index < PORT_VISIBILITY_TESTS &&
		!(port_calls_tests[index / 32] >> index % 32 & 1) && port_visibility_counted(index, pixels, timestamp))
		return S_OK;
	port_calls_finish();
	return port_D3DDevice_GetVisibilityTestResult(index, pixels, timestamp);
}
