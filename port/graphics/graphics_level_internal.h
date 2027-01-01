/* port/graphics/graphics_level_internal.h: shared declarations for finding
   the pixel shader shapes a loaded level can use before its first draw.
   graphics_level.c walks the materials, graphics_level_tables.c reads the
   game's tables and textures, and graphics_level_trails.c handles trails. */
#ifndef PORT_GRAPHICS_LEVEL_INTERNAL_H
#define PORT_GRAPHICS_LEVEL_INTERNAL_H

#include "graphics_pixel.h"

/* These pointers let the port find a loaded level and its textures.
   graphics_level.c supplies weak null definitions under the game's
   Microsoft symbol names. Matching game definitions replace them.
   An unmatched pointer stays null.

   port_level_arrived needs the tags, level structure and scenario.
   Without any one of them, port_vulkan_level skips the level's
   passes. The light map and render globals supply
   textures. A missing light map can use a bitmap from the render globals.
   See port/runtime/gamepad_script_levels.h for why these symbols need weak
   definitions. */
extern volatile port_game_address port_level_tags __asm__("?g_tag_instances@@3PAUs_tag_instance@@A");
extern volatile port_game_address port_level_lightmap __asm__("?g_level_baked_lighting@@3PAUs_lightmap_tag_view@@A");
extern volatile port_game_address port_level_structure __asm__("?g_loaded_level_section@@3PAUs_structure_bsp_tag@@A");
extern volatile port_game_address port_level_scenario __asm__("?g_scenario@@3PAUs_loaded_scenario@@A");
extern volatile port_game_address port_level_globals __asm__("?g_render_globals_definition@@3PAEA");

#define PORT_LEVEL_TAGS 32768            /* the most tags gone through */
#define PORT_LEVEL_NONE 0xffffffffu

/* ---- the game's memory (graphics_level_tables.c) ---- */

/* the bytes in cached video memory, or in the adjoining map block
   if it holds the tag table. NULL for a range outside that memory. */
unsigned char const *port_level_at(DWORD address, DWORD bytes);
DWORD port_level_dword(unsigned char const *at);

/* a table: how many, and where (the game keeps the two together) */
struct port_level_table
{
	DWORD count, at;
};

struct port_level_table port_level_table_of(unsigned char const *at);
/* a table's entry, or NULL for an oversized table, bad index or unreadable range */
unsigned char const *port_level_entry_of(struct port_level_table t, DWORD index, DWORD bytes);

/* a range in a table, packed in a word: the first in nine bits, how many
   in the seven above */
struct port_level_range
{
	DWORD first, count;
};

struct port_level_range port_level_range_of(unsigned char const *at);
/* the tag table's entry of a handle, 16 bytes, and the tag's address; NULL for no tag */
unsigned char const *port_level_tag(DWORD handle, DWORD *data);

/* ---- the textures ---- */

/* the header of a texture in rows, POWERS: with sides that are powers of two */
void port_level_header_linear(DWORD format, int powers, DWORD *header, DWORD *size);
/* Build a representative texture header for bitmap index in tag.
   Return 0 if unavailable, 1 on success or 2 if reducing the bitmap
   can leave a single mip level and require another shape. */
int port_level_bitmap(DWORD tag, DWORD index, DWORD *header, DWORD *size);
/* Searches the first 256 bitmaps in the tag and returns the index of
   the first one whose channel precision differs from that of the
   bitmap at index. The reference bitmap can be anywhere in the tag.
   Returns PORT_LEVEL_NONE if the search finds no match or the
   reference bitmap is unavailable. The formats 5-6-5, 1-5-5-5 and
   4-4-4-4 each form a separate precision group. All other formats
   share one group. */
DWORD port_level_other(DWORD tag, DWORD index);
/* Builds a texture header for bitmap index using the handle at byte
   offset at in the render globals. Returns 1 if the header is available
   and 0 otherwise. Both successful results of port_level_bitmap count as 1. */
int port_level_global(DWORD at, DWORD index, DWORD *header, DWORD *size);

/* Texture variants of a pass. port_level_stages returns a mask of suggested
   variants, one PORT_LEVEL_BIT each, or -1 for a missing stage entry. */
enum
{
	PORT_LEVEL_LIKELIEST,
	PORT_LEVEL_PICTURE_WORDS,      /* an interface's own picture in words of four bits a channel, */
	PORT_LEVEL_PICTURE_SWIZZLED,   /* or swizzled */
	PORT_LEVEL_SMALL,              /* a single mip level, or an interface picture with power-of-two sides */
	PORT_LEVEL_OTHER,              /* the bitmap's other picture (port_level_other) */
	PORT_LEVEL_TARGET,             /* one of the game's own targets, of the rarer kind: far from the likeliest */
	PORT_LEVEL_LETTER              /* the picture of the letters */
};
#define PORT_LEVEL_BIT(way) (1u << (way))

/* Build the header for an engine-supplied texture in the requested variant.
   mode is the texture's number in e_engine_texture (shader_pass_records.h).
   Return 0 for no header, 1 for a texture or 2 for a render target that
   the caller must mark in the pass's surfaces mask. */
int port_level_own(int mode, int way, DWORD *header, DWORD *size);

/* ---- the trails (graphics_level_trails.c) ---- */

#define PORT_LEVEL_TRAIL 0x636f6e74u     /* the tags' group */
#define PORT_LEVEL_TRAILS 64             /* the most different ones kept */
struct port_level_trail
{
	DWORD format, size;                  /* the texture's header */
	/* Bits 0 and 1 of clamped stand for u and v. */
	unsigned char blend, bright_core, clamped, nearest;
};
extern struct port_level_trail port_level_trails[PORT_LEVEL_TRAILS];
extern int port_level_trail_count;
/* Read a trail tag at game address data and keep distinct combinations
   of texture header, blend, shader and sampler settings for textured trails
   with supported blends. Try bitmap 0 and at most one other precision group. */
void port_level_trail_keep(DWORD data);
/* Set the device state for this trail. The caller supplies one temporary
   texture header per stage and restores the device state afterwards. */
void port_level_trail_states(struct port_level_trail const *one, struct D3DBaseTexture *headers);

#endif
