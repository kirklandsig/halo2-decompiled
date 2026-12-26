/* port/graphics/graphics_level_internal.h: what the three files of a level's shapes share: the game's memory and its
   textures (graphics_level_tables.c), the trails (graphics_level_trails.c), and the walk through the level's materials
   (graphics_level.c) */
#ifndef PORT_GRAPHICS_LEVEL_INTERNAL_H
#define PORT_GRAPHICS_LEVEL_INTERNAL_H

#include "graphics_pixel.h"

/* The game's own pointers: its table of loaded tags, the level's
   structure, the level itself and the globals' bitmaps. Named by the game's
   symbols in their Microsoft form and defined weakly in graphics_level.c,
   null, as port/runtime's gamepad script names the game's time (its comment
   says why a definition and not a weak reference): in the game's image the
   game's own definitions take their place, and in a program without the
   game there is no level. A game built with names of another form leaves
   them null, and its shapes are made at their draws. */
extern volatile port_game_address port_level_tags __asm__("?g_tag_instances@@3PAUs_tag_instance@@A");
extern volatile port_game_address port_level_lightmap __asm__("?g_level_baked_lighting@@3PAUs_lightmap_tag_view@@A");
extern volatile port_game_address port_level_structure __asm__("?g_loaded_level_section@@3PAUs_structure_bsp_tag@@A");
extern volatile port_game_address port_level_scenario __asm__("?g_scenario@@3PAUs_loaded_scenario@@A");
extern volatile port_game_address port_level_globals __asm__("?g_render_globals_definition@@3PAEA");

#define PORT_LEVEL_TAGS 32768            /* the most tags gone through */
#define PORT_LEVEL_NONE 0xffffffffu

/* ---- the game's memory (graphics_level_tables.c) ---- */

/* the bytes at an address of the game's, or NULL where they do not all lie in its memory */
unsigned char const *port_level_at(DWORD address, DWORD bytes);
DWORD port_level_dword(unsigned char const *at);
unsigned port_level_word(unsigned char const *at);

/* a table: how many, and where (the game keeps the two together) */
struct port_level_table
{
	DWORD count, at;
};

struct port_level_table port_level_table_of(unsigned char const *at);
/* a table's entry, or NULL past its end or outside the game's memory */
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
/* a bitmap's texture header as the game would make it: 0 where there is none, 2 where only few of its levels may be
   there as yet */
int port_level_bitmap(DWORD tag, DWORD index, DWORD *header, DWORD *size);
/* the bitmap's other picture, or PORT_LEVEL_NONE */
DWORD port_level_other(DWORD tag, DWORD index);
/* a bitmap of the globals', by its place there */
int port_level_global(DWORD at, DWORD index, DWORD *header, DWORD *size);

/* the ways a pass's textures may be. The functions that look at one way give back a bit for each other one there is */
enum
{
	PORT_LEVEL_LIKELIEST,
	PORT_LEVEL_PICTURE_WORDS,      /* an interface's own picture in words of four bits a channel, */
	PORT_LEVEL_PICTURE_SWIZZLED,   /* or swizzled */
	PORT_LEVEL_SMALL,              /* a bitmap of one level as yet; an interface's picture whose sides are powers of two */
	PORT_LEVEL_OTHER,              /* the bitmap's other picture (port_level_other) */
	PORT_LEVEL_TARGET,             /* one of the game's own targets, of the rarer kind: far from the likeliest */
	PORT_LEVEL_LETTER              /* the picture of the letters */
};
#define PORT_LEVEL_BIT(way) (1u << (way))

/* the texture the game sets itself for a stage: 2 where it is one the game has drawn into */
int port_level_own(int mode, int way, DWORD *header, DWORD *size);

/* ---- the trails (graphics_level_trails.c) ---- */

#define PORT_LEVEL_TRAIL 0x636f6e74u     /* the tags' group */
#define PORT_LEVEL_TRAILS 64             /* the most different ones kept */
struct port_level_trail
{
	DWORD format, size;                  /* the texture's header */
	unsigned char blend, twice, clamped, nearest;   /* clamped: a bit for u and one for v */
};
extern struct port_level_trail port_level_trails[PORT_LEVEL_TRAILS];
extern int port_level_trail_count;
/* the trail a tag defines, kept once for each different one */
void port_level_trail_keep(DWORD data);
/* the device's states as the game sets them for it */
void port_level_trail_states(struct port_level_trail const *one, struct D3DBaseTexture *headers);

#endif
