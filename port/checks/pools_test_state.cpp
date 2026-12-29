/* port/checks/pools_test_state.cpp: stand-ins for the functions and globals of the game that the cases of pools_test.cpp
   need and that pools_test.py does not build from src/. They have the game's names and are as short as they can be. They
   are in a file of their own because the linker puts this folder's functions in front of the game's only for calls that
   come from another file (marks.h).

   The game takes the state's memory:
     game_state_cache_allocate          src/saves/game_state_cache.cpp

   The whole state is written. Each write copies every byte of the test's state, the free records with the others:
     game_state_cache_write             to the disk (src/saves/game_state_cache.cpp)
     game_state_save_to_profile         to a saved game (src/saves/game_state_memory.cpp)
     zlib_block_compress                packed for a player who joins (src/base/zlib_block_compress.cpp)

   The rest:
     decal_vertex_cache_get_vertices    where an entry of the decals' vertices lies (src/rendering/render_visibility_lists.cpp)
     online_message_block_free          a message gives its block of the interface's heap back by itself
                                        (src/network/online/online_messages.cpp)
     object_free                        an object is given back (src/objects/object_memory_and_update.cpp)
     cache_files_load_map and its like  a level and a structure of it are loaded and given up
                                        (src/maps/map_tags_and_load_progress.cpp)

   The globals at the end are the table of objects and those that hold the address of each cache's memory, which
   page_caches.c reads (src/rendering/texture_cache_bitmaps.cpp, geometry_cache_memory.cpp, animation_cache.cpp, sound_cache.cpp, and
   font_character_loading.cpp for the font's pixels). */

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

struct s_saved_game_file_task_view;

void game_state_save_to_profile(s_saved_game_file_task_view *read)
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

/* Takes a block out of its heap's list without the heap's own function (loop_free), as the game's files of messages and of
   objects do in their own lines. "bytes" is the block's data, behind its header */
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

struct s_online_message_block;
s_loop_allocator *port_checks_test_heap;

void online_message_block_free(s_online_message_block *block)
{
	block_taken_out(port_checks_test_heap, block);
}

/* a record in the table of objects has 12 bytes, and the last 4 are the address of the object's block
   (include/objects/object_regions.h, s_object_header) */
void __stdcall object_free(long object_index)
{
	block_taken_out(port_checks_test_heap, ((void **)(g_object_headers->data + (object_index & 0xffff) * 12))[2]);
	record_pool_release(g_object_headers, object_index);
}

/* The level: a table of 0x300 bytes, structures of up to 0x1800, tags of 0x900. Each part is filled to the end of its last
   512 bytes, since the game reads a file in whole sectors: so the structures begin at 0x400, and the tags fill 0xa00. The
   table is filled with 1, the tags with 2 and a structure with 3. level_data.c reads the sizes from cache_file_globals */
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
