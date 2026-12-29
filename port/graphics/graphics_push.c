/* port/graphics/graphics_push.c manages the push buffer and reads the commands the game writes into it.
   It also handles the device pointer, buffer and segment sizes, fences, callbacks and kicks.

   Start at port_push_request for the three ways the game asks for space. Before each request,
   port_push_run runs or queues the words already written. Reading resumes at the space handed out.
   When the buffer wraps, it drops any remaining contents as if the graphics unit had read them at once.
   With HALO2_PORT_PUSH_RECORD on, all three requests go through the recorder in graphics_record.c
   with the address the game calls from. The comments above the calls describe what their callers rely on.

   Start at port_push_words to see how the reader decodes drawing commands and the commands
   that control the pixel count for visibility tests. */

#define _GNU_SOURCE
#include <stdlib.h>
#include <string.h>

#include "graphics_draw_internal.h"
#include "graphics_second.h"
#include "graphics_target.h"
#include "graphics_visibility.h"
#include "graphics_time.h"

/* the device pointer: the game reads the push pointer +0 and the limit +4 and the flag
   word +8 through it (immediate_primitive_end, immediate_draw_line_strip,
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

/* The game can write one slack region past push_limit. Keep a second
   region beyond that, outside the space port_push_reserve hands out. */
#define PORT_PUSH_LIMIT_GAP (2 * PORT_PUSH_SLACK_WORDS)
#define PORT_PUSH_EXTRA_WORDS (4 * PORT_PUSH_SLACK_WORDS)   /* on top of the smallest buffer, and of a request that needs a larger one */
#define PORT_PUSH_CHECK_WORDS 1u   /* push_buffer_reserve checks one word beyond the request */

int port_push_create(void)
{
	DWORD size = port_graphics.push_buffer_size ? port_graphics.push_buffer_size : PORT_PUSH_DEFAULT_SIZE;
	DWORD words = size / 4;
	struct port_device_words *device = port_device_words();
	/* at least two segments and the slack past the limit */
	DWORD const minimum_words = 2 * (port_push_segment_size / 4) + PORT_PUSH_EXTRA_WORDS;
	if (words < minimum_words)
		words = minimum_words;
	port_graphics.push_start = calloc(words, sizeof(DWORD));
	if (!port_graphics.push_start)
		return 0;
	port_graphics.push_words = words;
	device->push = PORT_STORE(port_graphics.push_start);
	device->push_limit = PORT_STORE(port_graphics.push_start + words - PORT_PUSH_LIMIT_GAP);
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

/* Returns a pointer with room for the requested words. The caller writes them
   and advances the device's push pointer. The game may write into the slack
   past the limit.
   If the pointer reaches the limit or the request no longer fits, the buffer
   starts over and drops its contents. A request too large for the whole buffer
   replaces it with a larger one. Returns NULL if the device or buffer is absent
   or the allocation fails. */
DWORD *port_push_reserve(DWORD words)
{
	struct port_device_words *device = port_device_words();
	DWORD *end;
	if (!device || !port_graphics.push_start)
		return NULL;
	end = port_graphics.push_start + port_graphics.push_words - PORT_PUSH_SLACK_WORDS;
	if (PORT_LOAD(DWORD *, device->push) < port_graphics.push_start || PORT_LOAD(DWORD *, device->push) > end)
		device->push = PORT_STORE(port_graphics.push_start);
	if (words + PORT_PUSH_CHECK_WORDS > (DWORD)(end - PORT_LOAD(DWORD *, device->push)) ||
		PORT_LOAD(DWORD *, device->push) >= PORT_LOAD(DWORD *, device->push_limit))
	{
		if (words + PORT_PUSH_CHECK_WORDS + PORT_PUSH_SLACK_WORDS > port_graphics.push_words)
		{
			/* a request larger than the buffer: a larger buffer (nothing in
			   the old one is still needed: the game has handed it over) */
			DWORD grown = words + PORT_PUSH_EXTRA_WORDS;
			DWORD *bigger = calloc(grown, sizeof(DWORD));
			if (!bigger)
				return NULL;
			free(port_graphics.push_start);
			port_graphics.push_start = bigger;
			port_graphics.push_words = grown;
			device->push_limit = PORT_STORE(bigger + grown - PORT_PUSH_LIMIT_GAP);
		}
		device->push = PORT_STORE(port_graphics.push_start);
		port_graphics.push_wraps++;
	}
	return PORT_LOAD(DWORD *, device->push);
}

/* Direct3D_SetPushBufferSize sets the buffer size for the next device and
   updates the segment size immediately if it is nonzero. The game reads
   the segment size back through D3D::CDevice::m_PushSegmentSize.
   That is all it needs from this call. render_device_initialize calls it
   once with 0x100000 and 0x8000 before it creates the device. */
PORT_GFX_EXPORT(Direct3D_SetPushBufferSize, "_Direct3D_SetPushBufferSize@8");
void WINAPI port_Direct3D_SetPushBufferSize(DWORD size, DWORD segment_size)
{
	port_graphics.push_buffer_size = size;
	if (segment_size)
		port_push_segment_size = segment_size;
}

/* Run the previous block and return room for the next one. The recorder
   identifies the writer by the return address of the game's space request. */
static inline __attribute__((always_inline)) DWORD *port_push_request(DWORD words, void *writer)
{
	DWORD *room;
	port_push_run();
	room = port_record_active() ? port_record_reserve(writer, words) : port_push_reserve(words);
	port_push_resync();
	return room;
}

/* D3DDevice_MakeSpace returns room for at least one segment of words.
   It returns NULL if the device or buffer is absent or allocation fails.
   immediate_primitive_end and immediate_draw_line_strip call it when the
   push pointer reaches the limit. They write two words at the returned
   pointer and store the pointer past them back into the device. */
PORT_GFX_EXPORT(D3DDevice_MakeSpace, "_D3DDevice_MakeSpace@0");
DWORD *WINAPI port_D3DDevice_MakeSpace(void)
{
	return port_push_request(port_push_segment_size / 4, __builtin_return_address(0));
}

/* D3D::MakeRequestedSpace reserves the larger of the fallback and requested sizes in the push buffer.
   For count < 0x800, push_buffer_reserve starts with count * 4 + 0x208 bytes and raises the fallback
   to at least half a segment and the request to at least a full segment. The visibility tests pass
   half a segment and a full segment. The caller of push_buffer_reserve and the visibility tests write
   at the returned pointer and store the pointer past what they wrote. */
DWORD volatile *__stdcall port_MakeRequestedSpace(DWORD fallback_size, DWORD requested_size)
{
	DWORD bytes = requested_size > fallback_size ? requested_size : fallback_size;
	return port_push_request((bytes + 3) / 4, __builtin_return_address(0));
}

/* D3DDevice_BeginPush returns room for count words in the push buffer.
   It returns NULL if the device or buffer is absent or allocation fails.
   push_buffer_draw_vertices asks for fewer than 2048 words. These hold
   the begin command, the primitive, the inline array's method word,
   its values and the end command. The caller writes the words there
   and passes the pointer just past them to D3DDevice_EndPush. */
PORT_GFX_EXPORT(D3DDevice_BeginPush, "_D3DDevice_BeginPush@4");
DWORD *WINAPI port_D3DDevice_BeginPush(DWORD count)
{
	return port_push_request(count, __builtin_return_address(0));
}

/* D3DDevice_EndPush sets the device's push pointer and runs or queues the completed block.
   The caller passes the pointer just past the words it writes. push_buffer_draw_vertices
   gets the space from D3DDevice_BeginPush. effect_sprite_draw_quad checks for space itself. */
PORT_GFX_EXPORT(D3DDevice_EndPush, "_D3DDevice_EndPush@4");
void WINAPI port_D3DDevice_EndPush(DWORD *push)
{
	struct port_device_words *device = port_device_words();
	if (device && push)
		device->push = PORT_STORE(push);
	/* the block is whole: its words are run or queued now */
	port_push_run();
}

/* D3D::SetFence increments the fence counter and returns its new value.
   The console's fences are two apart. It ignores flags. immediate_primitive_end passes 1 when the device's
   flag word has 0x1000 set. No caller reads the result. */
DWORD __stdcall port_SetFence(DWORD flags)
{
	(void)flags;
	return ++port_graphics.fence;
}

/* D3D::CDevice::LazySetStateVB does nothing here because this device takes state calls directly.
   push_buffer_reserve calls it before its caller writes vertices to send any state changes since the last draw. */
void __thiscall port_LazySetStateVB(void *device, DWORD value)
{
	(void)device;
	(void)value;
}

/* D3DDevice_KickPushBuffer does nothing because this device needs no
   kick to start pending work. The game calls it in 13 files before
   D3DDevice_IsBusy. */
PORT_GFX_EXPORT(D3DDevice_KickPushBuffer, "_D3DDevice_KickPushBuffer@0");
void WINAPI port_D3DDevice_KickPushBuffer(void)
{
}

/* D3DDevice_IsBusy waits for queued software draws and advances the memory
   epoch so Vulkan checks texture memory again on its next use.
   The 13 game files that call it do so after a kick. It returns no value. */
PORT_GFX_CALL(D3DDevice_IsBusy);
void WINAPI port_D3DDevice_IsBusy(void)
{
	/* the device has caught up with every queued software draw */
	port_raster_wait(PORT_STEP_DEVICE);
	port_memory_changes();
}

/* D3DDevice_FlushVertexCache does nothing because this device has no
   vertex cache to flush. decal_vertex_cache_get_vertices calls it
   before handing out vertex memory that its caller will overwrite. */
PORT_GFX_CALL(D3DDevice_FlushVertexCache);
void WINAPI port_D3DDevice_FlushVertexCache(void)
{
}

/* D3DDevice_InsertCallback waits for queued draws before calling a supplied callback
   on the caller's thread with the supplied context. In an app, port_app_callback can
   skip the call during shutdown or if it cannot allocate a callback stack.

   In measurement modes, exposure_update requests exposure_histogram_read_back every eighth
   frame starting at zero, when the graphics unit reaches this point in the push buffer.
   The game's only caller passes reset mode, which skips the callback. This C callback reads the exposure sample
   texture and builds the histogram
   with the floating-point state saved as in an interrupt's deferred call. */
PORT_GFX_CALL(D3DDevice_InsertCallback);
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

/* Calls the game back. In the app the game's code runs on its own side of the library (port_app_callback). */
static void port_callback_run(D3DCALLBACK callback, DWORD context)
{
#ifdef PORT_APP
	struct port_insert call = {callback, context};
	port_app_callback(port_app_insert, &call);
#else
	callback(context);
#endif
}

void WINAPI port_D3DDevice_InsertCallback(port_d3dcallbacktype type, D3DCALLBACK callback, DWORD context)
{
	(void)type;
	if (callback)
	{
		/* the callback reads what the draws before it drew */
		port_raster_wait(PORT_STEP_CALLBACK);
		port_graphics.callbacks++;
		port_callback_run(callback, context);
		/* the callback may have written the memory (graphics_target.h) */
		port_memory_changes();
	}
}

/* ---- the push words the game writes itself ---- */

/* The words: a method word (the method's address in bits 2 to 12, its
   count of value words from bit 18, bit 30 when every value goes to the
   one address; graphics_push.h), then its values; a zero word does
   nothing. What the game writes (push_buffer_draw_vertices, effect_sprite_draw_quad,
   immediate_primitive_end, immediate_draw_line_strip, visibility_slots_draw):
   - 0x17fc, begin and end: a primitive's kind begins it (push_buffer_draw_vertices
     writes g_push_buffer_primitive_code_table's 1, 2, 5, 8 and 6, the numbers the platform layer
     gives D3DPT_POINTLIST, LINELIST, TRIANGLELIST, QUADLIST and
     TRIANGLESTRIP), 0 ends it (immediate_primitive_end).
   - 0x1818, the inline vertex array (with bit 30): vertices one after
     another, each its registers' values in register order, for each
     register the attribute table gives a size (the table is the one
     vertex_shader_build_inputs fills and vertex_shader_apply passes to
     D3DDevice_SelectVertexShaderDirect: 16 entries of 16 bytes, the
     third word the format, vertex_element_get_device_type's codes: the type in the low
     four bits, 2 a float, 0 a colour word's bytes, 4 bytes in order, 1
     and 5 shorts, 6 three packed parts; the count of parts above it,
     with a packed vector counting as one).
     The public descriptions of the graphics unit give that order and
     those types; each register's values take a whole number of words.
   - 0x1a00 + register * 16 (four floats, effect_sprite_draw_quad's constant
     inputs), 0x1880 + register * 8 (two floats), 0x1940 + register * 4
     (four bytes in one word, the first the lowest): a register's values,
     as D3DDevice_SetVertexData4f, 2f and 4ub; register 0's last value
     ends a vertex.
   - 0x17c8 and 0x17cc (PORT_PUSH_REPORT_CLEAR and PORT_PUSH_PIXEL_COUNT),
     one header with two values from visibility_slots_draw: the first 1
     clears the pixel count, the second turns the counting on
     (graphics_visibility.c). */

/* where the reading goes on */
DWORD *port_push_read;

struct port_attribute_entry const *port_attributes;
#define PORT_INLINE_CAPACITY (4 * PORT_VERTEX_REGISTERS)
static DWORD port_inline_words[PORT_INLINE_CAPACITY];  /* the vertex being read from an inline array */
static unsigned port_inline_count;
static unsigned long port_push_words_read, port_push_words_passed;

void port_inline_attributes(void const *table)
{
	if (table)
		port_attributes = table;
}

/* the words an attribute takes in an inline array: a whole number of them; 0 for a type the device does
   not know */
static unsigned port_inline_words_of(DWORD type, DWORD count)
{
	switch (type)
	{
	case PORT_ATTRIBUTE_FLOATS: return count;
	case PORT_ATTRIBUTE_COLOR: case PORT_ATTRIBUTE_BYTES: return (count + 3) / 4;
	case PORT_ATTRIBUTE_SIGNED: case PORT_ATTRIBUTE_SHORTS: return (count + 1) / 2;
	case PORT_ATTRIBUTE_PACKED: return 1;
	default: return 0;
	}
}

/* Returns the number of words in one inline vertex.
   Returns 0 if the attribute table is absent, has no active attributes,
   uses an unknown type for an active attribute or describes a vertex
   too large for port_inline_words. */
static unsigned port_inline_size(void)
{
	unsigned words = 0, i;
	if (!port_attributes)
		return 0;
	for (i = 0; i < PORT_VERTEX_REGISTERS; i++)
	{
		DWORD const format = (DWORD)port_attributes[i].format, count = PORT_ATTRIBUTE_COUNT(format);
		unsigned const more = port_inline_words_of(PORT_ATTRIBUTE_TYPE(format), count);
		if (count && !more)
			return 0;
		words += count ? more : 0;
	}
	return words <= PORT_INLINE_CAPACITY ? words : 0;
}

/* Count a complete push-buffer vertex and send it to the vertex stage. */
static inline __attribute__((always_inline)) void port_push_end_vertex(void)
{
	port_graphics.vertices++;
	port_vertex_end();
}

/* the vertex read from an inline array: its registers, then the vertex
   stage */
static void port_inline_vertex(void)
{
	DWORD const *word = port_inline_words;
	unsigned i;
	for (i = 0; i < PORT_VERTEX_REGISTERS; i++)
	{
		DWORD const format = (DWORD)port_attributes[i].format, count = PORT_ATTRIBUTE_COUNT(format);
		if (!count)
			continue;
		port_attribute_read(PORT_ATTRIBUTE_TYPE(format), count, (BYTE const *)word, port_graphics.vertex_registers[i]);
		word += port_inline_words_of(PORT_ATTRIBUTE_TYPE(format), count);
	}
	port_push_end_vertex();
}

/* First method for each group of vertex registers. The stride is the size of one register's data. */
enum { PORT_PUSH_VERTEX_4F = 0x1a00, PORT_PUSH_VERTEX_2F = 0x1880, PORT_PUSH_VERTEX_4UB = 0x1940 };

static void port_push_method(DWORD method, DWORD value)
{
	float f;
	memcpy(&f, &value, sizeof(f));
	if (method == D3DPUSH_SET_BEGIN_END)
	{
		if (value)
			port_draw_begin((D3DPRIMITIVETYPE)value);
		else
			port_draw_end();
		port_push_vertex_anew();
	}
	else if (method == D3DPUSH_INLINE_ARRAY)
	{
		unsigned size = port_inline_size();
		if (!size)
		{
			port_graphics_note("graphics: an inline vertex array with no attribute table the device can read: passed over");
			port_push_words_passed++;
			return;
		}
		port_inline_words[port_inline_count++] = value;
		if (port_inline_count >= size)
		{
			port_inline_vertex();
			port_push_vertex_anew();
		}
	}
	else if (method >= PORT_PUSH_VERTEX_4F && method < PORT_PUSH_VERTEX_4F + 16 * PORT_VERTEX_REGISTERS)
	{
		DWORD slot = (method - PORT_PUSH_VERTEX_4F) / 16, part = ((method - PORT_PUSH_VERTEX_4F) / 4) & 3;
		port_graphics.vertex_registers[slot][part] = f;
		if (slot == 0 && part == 3)
			port_push_end_vertex();
	}
	else if (method >= PORT_PUSH_VERTEX_2F && method < PORT_PUSH_VERTEX_2F + 8 * PORT_VERTEX_REGISTERS)
	{
		DWORD slot = (method - PORT_PUSH_VERTEX_2F) / 8, part = ((method - PORT_PUSH_VERTEX_2F) / 4) & 1;
		port_graphics.vertex_registers[slot][part] = f;
		if (part == 1)
		{
			port_graphics.vertex_registers[slot][2] = 0.0f;
			port_graphics.vertex_registers[slot][3] = 1.0f;
			if (slot == 0)
				port_push_end_vertex();
		}
	}
	else if (method >= PORT_PUSH_VERTEX_4UB && method < PORT_PUSH_VERTEX_4UB + 4 * PORT_VERTEX_REGISTERS)
	{
		/* The sixteen consecutive words hold four bytes each, low byte first. */
		DWORD slot = (method - PORT_PUSH_VERTEX_4UB) / 4;
		port_attribute_read(PORT_ATTRIBUTE_BYTES, 4, (BYTE const *)&value, port_graphics.vertex_registers[slot]);
		if (slot == 0)
			port_push_end_vertex();
	}
	/* the visibility tests' pair (visibility_slots_draw): the pixel count cleared,
	   then counted (graphics_visibility.c) */
	else if (method == PORT_PUSH_REPORT_CLEAR)
		port_visibility_clear(value);
	else if (method == PORT_PUSH_PIXEL_COUNT)
		port_visibility_enable(value);
	else
	{
		port_graphics_note("graphics: push words of methods the device does not run yet were passed over: counted");
		port_push_words_passed++;
	}
}

enum { PORT_PUSH_METHOD_MASK = 0x1ffc };

/* Reads and runs commands in order from a block of total words.
   If a command asks for more values than remain, it uses the remaining values.
   An unsupported header ends the block. The reader counts that header
   and all remaining words as skipped. */
void port_push_words(DWORD const *word, DWORD total)
{
	DWORD const *const end = word + total;
	/* the push words' own time (their draws take theirs out) */
	port_time_enter(PORT_TIME_PUSH);
	while (word < end)
	{
		DWORD header = *word++, method, count, i;
		int same;
		port_push_words_read++;
		if (!header)
			continue;
		/* a jump or a call, or another unsupported header (the low two bits,
		   bit 29 or bit 31): the game writes none. The rest of the block is passed over */
		if (header & PORT_PUSH_UNSUPPORTED)
		{
			port_graphics_note("graphics: a push word the device does not follow (a jump) ended a block: counted");
			port_push_words_passed += (unsigned long)(end - word) + 1;
			break;
		}
		method = header & PORT_PUSH_METHOD_MASK;
		count = port_push_word_count(header);
		same = (header & D3DPUSH_NOINCREMENT_FLAG) != 0;
		if (count > (DWORD)(end - word))
			count = (DWORD)(end - word);
		for (i = 0; i < count; i++)
			port_push_method(same ? method : method + 4 * i, word[i]);
		port_push_words_read += count;
		word += count;
	}
	port_time_leave();
}

void port_push_run(void)
{
	struct port_device_words *device = port_device_words();
	DWORD *word, *end;
	static int running;
	/* The second thread has nothing to do here. The queue hands it the words, in their order, through port_push_words. */
	if (port_second_here())
		return;
	/* the window takes its waiting events within a long frame
	   (graphics_present.c) */
	port_target_window_answer();
	if (!device || !port_graphics.push_start || running)
		return;
	end = PORT_LOAD(DWORD *, device->push);
	word = port_push_read;
	/* only words inside the buffer, after where the reading stopped */
	if (!word || word < port_graphics.push_start || end > port_graphics.push_start + port_graphics.push_words ||
		end < word)
	{
		port_push_read = end;
		return;
	}
	/* most calls of the device come with no new word: no push timing
	   for those */
	if (word == end)
		return;
	running = 1;
	if (port_calls_away)
		port_calls_words(word, (DWORD)(end - word));
	else
		port_push_words(word, (DWORD)(end - word));
	running = 0;
	port_push_read = end;
}

/* the next word of an inline array begins a vertex */
void port_push_vertex_anew(void)
{
	port_inline_count = 0;
}

void port_push_resync(void)
{
	struct port_device_words *device = port_device_words();
	port_push_read = device ? PORT_LOAD(DWORD *, device->push) : NULL;
	if (port_calls_away)
		port_calls_vertex_anew();
	else
		port_push_vertex_anew();
}

void port_push_counts(unsigned long *read, unsigned long *passed)
{
	*read = port_push_words_read;
	*passed = port_push_words_passed;
}
