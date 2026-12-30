/* port/graphics/graphics_calls_check.c: HALO2_PORT_SECOND_THREAD=check: whether the game leaves alone what
   its queued draws refer to.

   The queue holds no vertex buffers or texels (graphics_calls.c): the game asks before it writes over them,
   and then every queued call has run. Here each piece of memory kept for the check is
   summed up at the draw and again when the game takes back the device.
   Even when the reader finishes early, that includes the following tick.
   The device itself can write pixels back to target memory. The check
   suppresses reports for any piece that overlaps a recorded target range.
   It keeps up to 256 target ranges across queue drains. Once that table
   fills, it records no more ranges. */

#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>

#include "graphics_calls_internal.h"
#include "graphics_pixel.h"
#include "graphics_target.h"

/* a power of two; a heavy picture has some three thousand pieces */
#define PORT_KEPT_PIECES 16384
#define PORT_KEPT_LINES 20      /* the most changes a run reports, a line each */

static struct port_kept_piece
{
	void const *at;
	size_t bytes;
	uint64_t sum;
	char const *what;
} port_kept_pieces[PORT_KEPT_PIECES];
static unsigned port_kept_places[PORT_KEPT_PIECES], port_kept_count;
static unsigned long port_kept_compared, port_kept_changed;
static unsigned long port_kept_picture;

/* PORT_PHYSICAL_MASK strips the cached or write-combined address bits before the game and video memory range is
   checked. PORT_PHYSICAL_START is where that range begins, with the game's own memory (graphics_core.h). */
#define PORT_PHYSICAL_MASK 0x0fffffffu

/* the memory of the targets set through the queue, by its physical address */
static struct
{
	DWORD from, bytes;
} port_kept_targets[256];
static unsigned port_kept_target_count;

void port_calls_check_counts(unsigned long counts[2])
{
	counts[0] = port_kept_compared;
	counts[1] = port_kept_changed;
}

static int port_kept_overlaps_target(struct port_kept_piece const *piece);

/* Records a memory range and its first checksum for comparison when the queued calls finish. */
static void port_kept_add(void const *at, size_t bytes, char const *what)
{
	unsigned place = (unsigned)(((size_t)at >> 2) * 2654435761u + bytes) % PORT_KEPT_PIECES;
	struct port_kept_piece *piece;
	/* (with the table half full no more pieces are kept until the queue is emptied) */
	if (!bytes || port_kept_count >= PORT_KEPT_PIECES / 2)
		return;
	for (; (piece = &port_kept_pieces[place])->at; place = (place + 1) % PORT_KEPT_PIECES)
		if (piece->at == at && piece->bytes == bytes)
			return;
	if (!port_kept_count)
		port_kept_picture = port_graphics.swaps + 1;
	piece->at = at;
	piece->bytes = bytes;
	/* A previous draw may already be writing a target through another
	   view. Even the first checksum would race with that write. */
	piece->sum = port_kept_overlaps_target(piece) ? 0 : port_hash64(PORT_HASH64, at, bytes);
	piece->what = what;
	port_kept_places[port_kept_count++] = place;
}

void port_calls_check_target(struct D3DPixelContainer const *target)
{
	DWORD const from = target ? target->Data & PORT_PHYSICAL_MASK : 0;
	DWORD const bytes = from ? port_container_bytes(target) : 0;
	unsigned i;
	for (i = 0; i < port_kept_target_count; i++)
		if (port_kept_targets[i].from == from && port_kept_targets[i].bytes >= bytes)
			return;
	if (!bytes || port_kept_target_count == sizeof(port_kept_targets) / sizeof(port_kept_targets[0]))
		return;
	port_kept_targets[port_kept_target_count].from = from;
	port_kept_targets[port_kept_target_count++].bytes = bytes;
}

static int port_kept_overlaps_target(struct port_kept_piece const *piece)
{
	DWORD const from = port_video_physical(piece->at);
	unsigned i;
	for (i = 0; i < port_kept_target_count; i++)
		if (from < port_kept_targets[i].from + port_kept_targets[i].bytes && port_kept_targets[i].from < from + piece->bytes)
			return 1;
	return 0;
}

void port_calls_check_done(void)
{
	unsigned i;
	for (i = 0; i < port_kept_count; i++)
	{
		struct port_kept_piece *piece = &port_kept_pieces[port_kept_places[i]];
		port_kept_compared++;
		if (!port_kept_overlaps_target(piece) && port_hash64(PORT_HASH64, piece->at, piece->bytes) != piece->sum)
		{
			/* A wrapped count of zero is still past the reporting limit. */
			port_kept_changed++;
			if (port_kept_changed && port_kept_changed <= PORT_KEPT_LINES)
				fprintf(stderr, "graphics: second thread check: %s at %08lx (%lu bytes) changed while queued draws "
					"needed it, in picture %lu\n", piece->what, (unsigned long)port_video_physical(piece->at),
					(unsigned long)piece->bytes, port_kept_picture);
		}
		piece->at = NULL;
	}
	port_kept_count = 0;
}

/* Registers BYTES starting at physical address FROM for the checksum check.
   Ignore a start outside game and device memory. Shorten the range if it
   extends past the end of physical memory. */
static void port_keep_physical(unsigned long long from, unsigned long long bytes, char const *what)
{
	if (from < PORT_PHYSICAL_START || from >= PORT_VIDEO_PHYSICAL_END)
		return;
	if (bytes > PORT_VIDEO_PHYSICAL_END - from)
		bytes = PORT_VIDEO_PHYSICAL_END - from;
	port_kept_add(port_video_pointer((DWORD)from), (size_t)bytes, what);
}

void port_calls_check_draw(UINT start, UINT count, WORD const *indices)
{
	struct port_attribute_entry const *table = port_game_piece_addresses[PORT_PIECE_TABLE];
	unsigned streams = 0, i;
	UINT first = start, last = start + count - 1;
	if (port_second_mode() != PORT_SECOND_CHECK)
		return;
	for (i = 0; i < PORT_TEXTURE_STAGES; i++)
	{
		struct D3DPixelContainer const *texture = port_game_piece_addresses[PORT_PIECE_TEXTURE + i];
		struct D3DPalette const *palette = port_game_piece_addresses[PORT_PIECE_PALETTE + i];
		if (texture && texture->Data)
			port_keep_physical(texture->Data & PORT_PHYSICAL_MASK, port_container_bytes(texture), "a texture");
		if (palette && palette->Data)
			port_keep_physical(palette->Data & PORT_PHYSICAL_MASK, PORT_PALETTE_ENTRIES * sizeof(D3DCOLOR), "a palette");
	}
	if (!count || !table)
		return;
	for (i = 0; indices && i < count; i++)
	{
		first = !i || indices[i] < first ? indices[i] : first;
		last = !i || indices[i] > last ? indices[i] : last;
	}
	for (i = 0; i < PORT_VERTEX_REGISTERS; i++)
		if (PORT_ATTRIBUTE_COUNT(table[i].format) && (unsigned)table[i].stream < PORT_CALL_STREAMS)
			streams |= 1u << table[i].stream;
	for (i = 0; i < PORT_CALL_STREAMS; i++)
	{
		struct D3DResource const *buffer = port_game_piece_addresses[PORT_PIECE_STREAM + i];
		DWORD const stride = port_looked_streams[i][PORT_STREAM_STRIDE];
		DWORD const offset = port_looked_streams[i][PORT_STREAM_OFFSET];
		if (buffer && (streams >> i & 1))
			port_keep_physical((buffer->Data & PORT_PHYSICAL_MASK) + offset + (unsigned long long)first * stride,
				(unsigned long long)(last - first + 1) * stride, "a vertex buffer");
	}
}
