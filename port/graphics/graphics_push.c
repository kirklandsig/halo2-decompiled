/* port/graphics/graphics_push.c: the headless device's push buffer: the
   device pointer the game writes through, the buffer's size and segment
   size, the space requests, fences, callbacks and kicks (the visibility
   tests are graphics_visibility.c's). Before each space request the
   words the game wrote are run (the ones that draw and the visibility
   tests' pixel count; graphics_draw.c, port_push_run), and the reading goes
   on from the room handed out; what is not run is dropped when the
   buffer wraps, as if the graphics unit had read it at once.
   With the push recorder on (graphics_record.c, HALO2_PORT_PUSH_RECORD),
   the three space requests go through it instead, with the address the
   game called from.

   Each call says above it what its callers rely on. */

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>

#include "graphics.h"

/* the device pointer: the game reads the push pointer +0 and the limit +4
   and the flag word +8 through it (immediate_primitive_end, immediate_draw_line_strip,
   push_buffer_reserve, render_filters_and_visibility.cpp's visibility tests); NULL until the
   device is created */
PORT_ADDRESS(void *) D3D__pDevice;

/* the segment size the game reads back when it asks for space itself
   (push_buffer_reserve and render_filters_and_visibility.cpp halve it for the fallback);
   set by Direct3D_SetPushBufferSize, 0x8000 before that (the value
   render_device_initialize passes) */
DWORD port_push_segment_size = 0x8000;

/* the buffer's size before Direct3D_SetPushBufferSize: render_device_initialize's
   0x100000 (render_device_create_basic creates the first device before that call) */
#define PORT_PUSH_DEFAULT_SIZE 0x100000u

/* ---- the buffer ---- */

int port_push_create(void)
{
	DWORD size = port_graphics.push_buffer_size ? port_graphics.push_buffer_size : PORT_PUSH_DEFAULT_SIZE;
	DWORD words = size / 4;
	struct port_device_words *device = port_device_words();
	/* at least two segments and the slack past the limit */
	if (words < 2 * (port_push_segment_size / 4) + 4 * PORT_PUSH_SLACK_WORDS)
		words = 2 * (port_push_segment_size / 4) + 4 * PORT_PUSH_SLACK_WORDS;
	port_graphics.push_start = calloc(words, sizeof(DWORD));
	if (!port_graphics.push_start)
		return 0;
	port_graphics.push_words = words;
	device->push = PORT_STORE(port_graphics.push_start);
	device->push_limit = PORT_STORE(port_graphics.push_start + words - 2 * PORT_PUSH_SLACK_WORDS);
	port_record_open();
	port_record_start();
	port_push_resync();
	return 1;
}

void port_push_destroy(void)
{
	port_record_close();
	free(port_graphics.push_start);
	port_graphics.push_start = NULL;
	port_graphics.push_words = 0;
}

/* room for that many words at the push pointer: when the words up to the
   end (with the slack the game may write past the limit) do not fit, the
   buffer starts again from the top, its contents dropped */
DWORD *port_push_reserve(DWORD words)
{
	struct port_device_words *device = port_device_words();
	DWORD *end;
	if (!device || !port_graphics.push_start)
		return NULL;
	end = port_graphics.push_start + port_graphics.push_words - PORT_PUSH_SLACK_WORDS;
	if (PORT_LOAD(DWORD *, device->push) < port_graphics.push_start || PORT_LOAD(DWORD *, device->push) > end)
		device->push = PORT_STORE(port_graphics.push_start);
	if (words + 1 > (DWORD)(end - PORT_LOAD(DWORD *, device->push)) || PORT_LOAD(DWORD *, device->push) >= PORT_LOAD(DWORD *, device->push_limit))
	{
		if (words + 1 + PORT_PUSH_SLACK_WORDS > port_graphics.push_words)
		{
			/* a request larger than the buffer: a larger buffer (nothing in
			   the old one is still needed: the game has handed it over) */
			DWORD grown = words + 4 * PORT_PUSH_SLACK_WORDS;
			DWORD *bigger = calloc(grown, sizeof(DWORD));
			if (!bigger)
				return NULL;
			free(port_graphics.push_start);
			port_graphics.push_start = bigger;
			port_graphics.push_words = grown;
			device->push_limit = PORT_STORE(bigger + grown - 2 * PORT_PUSH_SLACK_WORDS);
		}
		device->push = PORT_STORE(port_graphics.push_start);
		port_graphics.push_wraps++;
	}
	return PORT_LOAD(DWORD *, device->push);
}

/* Direct3D_SetPushBufferSize(size, segment size): render_device_initialize, once,
   with 0x100000 and 0x8000 before it creates the device. The game reads
   the segment size back (D3D::CDevice::m_PushSegmentSize) and needs
   nothing else; the buffer of the next device created gets the size. */
PORT_GFX_EXPORT(Direct3D_SetPushBufferSize, "_Direct3D_SetPushBufferSize@8");
void WINAPI port_Direct3D_SetPushBufferSize(DWORD size, DWORD segment_size)
{
	port_graphics.push_buffer_size = size;
	if (segment_size)
		port_push_segment_size = segment_size;
}

/* D3DDevice_MakeSpace(): immediate_primitive_end and immediate_draw_line_strip call it when
   the push pointer has reached the limit, write two words at the pointer
   it returns and store the pointer past them back into the device. So it
   returns room for at least a segment's words. */
PORT_GFX_EXPORT(D3DDevice_MakeSpace, "_D3DDevice_MakeSpace@0");
DWORD *WINAPI port_D3DDevice_MakeSpace(void)
{
	DWORD *room;
	port_push_run();
	if (port_record_active())
		room = port_record_reserve(__builtin_return_address(0), port_push_segment_size / 4);
	else
		room = port_push_reserve(port_push_segment_size / 4);
	port_push_resync();
	return room;
}

/* D3D::MakeRequestedSpace(fallback size, requested size): push_buffer_reserve
   (requested = count * 4 + 0x208 bytes, count < 0x800, the fallback half
   a segment or more) and the visibility tests (half a segment and a
   segment) write at the pointer it returns and store the pointer past
   what they wrote. So it returns room for the requested bytes. */
DWORD volatile *__stdcall port_MakeRequestedSpace(DWORD fallback_size, DWORD requested_size)
{
	DWORD bytes = requested_size > fallback_size ? requested_size : fallback_size;
	DWORD *room;
	port_push_run();
	if (port_record_active())
		room = port_record_reserve(__builtin_return_address(0), (bytes + 3) / 4);
	else
		room = port_push_reserve((bytes + 3) / 4);
	port_push_resync();
	return room;
}

/* D3DDevice_BeginPush(count): push_buffer_draw_vertices asks for count words (fewer
   than 2048: the begin, the primitive, the inline array's method word,
   its words and the end), writes them at the pointer it returns and hands
   back the pointer past them with D3DDevice_EndPush. */
PORT_GFX_EXPORT(D3DDevice_BeginPush, "_D3DDevice_BeginPush@4");
DWORD *WINAPI port_D3DDevice_BeginPush(DWORD count)
{
	DWORD *room;
	port_push_run();
	if (port_record_active())
		room = port_record_reserve(__builtin_return_address(0), count);
	else
		room = port_push_reserve(count);
	port_push_resync();
	return room;
}

/* D3DDevice_EndPush(pointer): the pointer past the words written since
   D3DDevice_BeginPush (push_buffer_draw_vertices; effect_sprite_draw_quad after its own
   space check). */
PORT_GFX_EXPORT(D3DDevice_EndPush, "_D3DDevice_EndPush@4");
void WINAPI port_D3DDevice_EndPush(DWORD *push)
{
	struct port_device_words *device = port_device_words();
	if (device && push)
		device->push = PORT_STORE(push);
	/* the block is whole: its words are run now */
	port_push_run();
}

/* D3D::SetFence(flags): immediate_primitive_end asks for one (flags 1) when the
   device's flag word had 0x1000 set; no caller reads the result. A fence
   is a number that grows by one each time. */
DWORD __stdcall port_SetFence(DWORD flags)
{
	(void)flags;
	return ++port_graphics.fence;
}

/* D3D::CDevice::LazySetStateVB(0): push_buffer_reserve calls it through the
   device pointer before it writes vertices, so the device sends the
   states set since the last draw. A device that executes nothing has
   none to send. */
void __thiscall port_LazySetStateVB(void *device, DWORD value)
{
	(void)device;
	(void)value;
}

/* D3DDevice_KickPushBuffer(): 13 game files call it after a batch to make
   the graphics unit start on it; nothing reads a result. */
PORT_GFX_EXPORT(D3DDevice_KickPushBuffer, "_D3DDevice_KickPushBuffer@0");
void WINAPI port_D3DDevice_KickPushBuffer(void)
{
}

/* D3DDevice_IsBusy(): called for its side effect of updating the device's
   read position (13 files); no caller reads the result, declared void. */
PORT_GFX_EXPORT(D3DDevice_IsBusy, "_D3DDevice_IsBusy@0");
void WINAPI port_D3DDevice_IsBusy(void)
{
	/* round 354: the device has caught up with every queued software draw */
	port_raster_wait(PORT_STEP_DEVICE);
	port_memory_changes();   /* round 357 (graphics.h) */
}

/* D3DDevice_FlushVertexCache(): decal_vertex_cache_get_vertices calls it before it hands
   out vertex memory it will overwrite; nothing to flush. */
PORT_GFX_EXPORT(D3DDevice_FlushVertexCache, "_D3DDevice_FlushVertexCache@0");
void WINAPI port_D3DDevice_FlushVertexCache(void)
{
}

/* D3DDevice_InsertCallback(type, callback, context): exposure_update
   queues exposure_histogram_read_back (a C call that reads the histogram texture back,
   with the floating-point state saved as in an interrupt's deferred call)
   to run when the graphics unit reaches that point of the push buffer.
   This device has reached it at once, so the callback runs now, on the
   caller's thread, with the context it was given. */
PORT_GFX_EXPORT(D3DDevice_InsertCallback, "_D3DDevice_InsertCallback@12");
#ifdef PORT_APP
struct port_insert
{
	D3DCALLBACK callback;
	DWORD context;
};

static void port_app_insert(void *argument)
{
	struct port_insert *call = argument;
	call->callback(call->context);
}
#endif
void WINAPI port_D3DDevice_InsertCallback(port_d3dcallbacktype type, D3DCALLBACK callback, DWORD context)
{
	(void)type;
	if (callback)
	{
		/* round 354: the callback reads what the draws before it drew */
		port_raster_wait(PORT_STEP_CALLBACK);
		port_graphics.callbacks++;
#ifdef PORT_APP
		struct port_insert call = {callback, context};
		port_app_callback(port_app_insert, &call);
#else
		callback(context);
#endif
		/* round 357: the callback may have written the memory (graphics.h) */
		port_memory_changes();
	}
}
