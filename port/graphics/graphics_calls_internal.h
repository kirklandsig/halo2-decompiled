/* port/graphics/graphics_calls_internal.h: what the files the game's calls come through share
   (graphics_calls.c, graphics_calls_after.c and the check's graphics_calls_check.c). */
#ifndef PORT_GRAPHICS_CALLS_INTERNAL_H
#define PORT_GRAPHICS_CALLS_INTERNAL_H

#include "graphics_draw_internal.h"
#include "graphics_second.h"

/* PORT_CALL_NAMED(Name, "_Name@N"): port_game_<Name> has the name the game's objects call
   by. The device's port_<Name> is declared here too */
#define PORT_CALL_NAMED(name, symbol) \
	PORT_GFX_CALL(name); \
	__typeof__(name) port_game_##name PORT_SYMBOL(name, symbol)

/* End the picture with the last entry in its queue. Return zero for a direct swap. */
int port_calls_swap(DWORD flags);

enum { PORT_CALL_STREAMS = sizeof(port_graphics.streams) / sizeof(port_graphics.streams[0]) };

/* what the device looks at in the game's memory when it draws, beside vertices and texels */
struct port_looked_at
{
	struct D3DBaseTexture textures[PORT_TEXTURE_STAGES];
	struct D3DPalette palettes[PORT_TEXTURE_STAGES];
	struct D3DPixelContainer target, depth;
	struct port_attribute_entry table[PORT_VERTEX_REGISTERS];   /* the vertices' layout */
	DWORD pattern[32];                                          /* the stipple: 32 rows of 32 pixels */
	struct D3DResource streams[PORT_CALL_STREAMS];
};
/* The pieces of struct port_looked_at by number. port_pieces in graphics_calls.c gives the place and size of
   each in this same order, so change both together. */
enum port_piece
{
	PORT_PIECE_TEXTURE,
	PORT_PIECE_PALETTE = PORT_PIECE_TEXTURE + PORT_TEXTURE_STAGES,
	PORT_PIECE_TARGET = PORT_PIECE_PALETTE + PORT_TEXTURE_STAGES,
	PORT_PIECE_DEPTH,
	PORT_PIECE_TABLE,
	PORT_PIECE_PATTERN,
	PORT_PIECE_STREAM,
	PORT_PIECES = PORT_PIECE_STREAM + PORT_CALL_STREAMS
};
/* The original addresses, or NULL for pieces the game has not set. */
extern void const *port_game_piece_addresses[PORT_PIECES];

/* the game's own three words of each stream (PORT_STREAM_BUFFER and on), kept before the buffer's address is replaced for the
   drawing thread */
extern DWORD port_looked_streams[PORT_CALL_STREAMS][PORT_STREAM_WORDS];

/* Records checksums for a queued draw when the check is on.
   It checks the textures and palettes set on the draw's stages.
   It also checks the vertex range given by START and COUNT or spanned
   by INDICES. A COUNT of zero skips the vertex check. */
void port_calls_check_draw(UINT start, UINT count, WORD const *indices);
/* Records the memory range of a color or depth target, if there is room.
   The check skips reports for ranges that overlap it because the device
   itself can write that memory. */
void port_calls_check_target(struct D3DPixelContainer const *target);

#endif
