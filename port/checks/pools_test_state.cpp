/* port/checks/pools_test_state.cpp: for port/checks/test.py, stand-ins in a
   file of their own, as the game's are, for the game's taking of the game
   state's memory (game_state_cache_allocate, src/game_state_cache.cpp) and
   for its three writes of the whole state: to the disk
   (game_state_cache_write, the same file), to a saved game
   (game_state_save_to_profile, src/game_state_memory.cpp) and packed for a player who
   joins (zlib_block_compress). Each write copies every byte of the test's
   state, the free records with the others. And the four globals the game's
   caches keep their memory's address in (src/texture_cache_bitmaps.cpp,
   src/geometry_cache_memory.cpp, src/animation_cache.cpp, src/sound_cache.cpp),
   which checks.c reads, and the font pixels' (src/font_character_loading.cpp).

   Further, as short as they can be and with the game's names: where an
   entry of the decals' vertices lies (decal_vertex_cache_get_vertices,
   src/render_visibility_lists.cpp), a message that gives its block of the
   interface's heap back by itself (online_message_block_free,
   src/online_messages.cpp), an object given back (object_free,
   src/object_memory_and_update.cpp), and a level and a structure of it loaded and
   given up (src/map_tags_and_load_progress.cpp). */

#include "base_definitions.h"
#include "data_array.h"
#include "globals.h"
#include "loop_allocator.h"
#include "physical_memory.h"
#include "map_tags_and_load_progress.h"
#include <string.h>

extern "C" char *__cdecl port_checks_test_state(long *size);
extern "C" void __cdecl port_checks_test_keep(void);

void *game_state_cache_allocate(long cpu_size, long gpu_size)
{
	long size;
	char *state = port_checks_test_state(&size);
	return cpu_size + gpu_size <= size ? state : 0;
}

void game_state_cache_write(short slot)
{
	(void)slot;
	port_checks_test_keep();
}

struct s_saved_game_read;

void game_state_save_to_profile(s_saved_game_read *read)
{
	(void)read;
	port_checks_test_keep();
}

bool zlib_block_compress(const byte *source, dword source_size, byte *destination, long *packed_size, dword capacity,
	long level)
{
	long size;
	(void)source_size;
	(void)destination;
	(void)packed_size;
	(void)capacity;
	(void)level;
	if ((const char *)source == port_checks_test_state(&size))
		port_checks_test_keep();
	return true;
}

/* a file's block given back without the heap's own function */
static void block_taken_out(s_loop_allocator *loop, void *bytes)
{
	s_loop_block *block = (s_loop_block *)bytes - 1;

	loop->free += block->size;
	if (block->previous)
		block->previous->next = block->next;
	else
		loop->first = block->next;
	if (block->next)
		block->next->previous = block->previous;
	else
		loop->last = block->previous;
}

/* the decals' page manager and the start of their piece, as the test sets them */
s_page_cache_allocator *port_checks_test_decals;
byte *port_checks_test_decal_piece;

void *decal_vertex_cache_get_vertices(long index)
{
	s_page_cache_allocator *manager = port_checks_test_decals;

	return port_checks_test_decal_piece +
		(((s_physical_block *)manager->blocks->data)[index & 0xffff].offset << manager->page_shift);
}

struct s_state_block;
s_loop_allocator *port_checks_test_heap;

void online_message_block_free(s_state_block *block)
{
	block_taken_out(port_checks_test_heap, block);
}

void __stdcall object_free(long object_index)
{
	block_taken_out(port_checks_test_heap, ((void **)(g_object_headers->data + (object_index & 0xffff) * 12))[2]);
	record_pool_release(g_object_headers, object_index);
}

/* the level: a table of 0x300 bytes, structures of up to 0x1800, tags of 0x900 */
struct s_structure_bsp_reference
{
	dword offset;
	long size;
	byte *address;
};
s_cache_file_globals cache_file_globals;
extern "C" char *__cdecl port_checks_test_console(long *size);

bool cache_files_load_map(char const *map_name)
{
	byte *base = (byte *)port_checks_test_console(0);

	(void)map_name;
	cache_file_globals.tag_memory = base;
	cache_file_globals.header.tag_data_size = 0x300;
	cache_file_globals.header.trailing_tag_size = 0x900;
	cache_file_globals.header.tag_memory_size = 0x400 + 0x1800 + 0x900;
	memset(base, 1, 0x400);
	memset(base + 0x400 + 0x1800, 2, 0xa00);
	cache_file_globals.loaded = true;
	return true;
}

void cache_files_dispose_map(void)
{
	cache_file_globals.loaded = false;
	cache_file_globals.tag_memory = NULL;
}

bool cache_files_load_structure_bsp(s_structure_bsp_reference *bsp)
{
	memset(bsp->address, 3, (bsp->size + 0x1ff) & ~0x1ff);
	return true;
}

void cache_files_unload_structure_bsp(s_structure_bsp_reference *bsp)
{
	(void)bsp;
}

s_record_pool *g_object_headers;
byte *g_font_cache_pixel_buffer;
dword g_bitmap_pages_address;
dword g_geometry_cache_memory;
dword g_animation_cache_memory;
dword g_sound_cache_memory;
