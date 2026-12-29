/* port/checks/level_data.c: marks a level's own data for the address checker. The data is one piece of memory, which
   src/maps/map_tags_and_load_progress.cpp allocates: its table (the tag index), the room its structures are read
   into, one
   at a time, and its tags. A tag holds game data such as a weapon's definition. A structure, or structure
   BSP, is one part of the level's geometry. The room is closed but for the structure that
   is loaded, and so is what lies behind the data, to the end of its last page. When the level is given up the whole piece is
   closed until it has a new owner. HALO2_PORT_CHECKS_LEVEL=0 leaves it unmarked. */

#include "marks.h"

#ifdef PORT_CHECKS_ADDRESS

#define NAME_LEVEL_LOAD "?cache_files_load_map@@YI_NPBD@Z"
#define NAME_LEVEL_GONE "?cache_files_dispose_map@@YIXXZ"
#define NAME_STRUCTURE_LOAD "?cache_files_load_structure_bsp@@YI_NPAUs_structure_bsp_reference@@@Z"
#define NAME_STRUCTURE_GONE "?cache_files_unload_structure_bsp@@YIXPAUs_structure_bsp_reference@@@Z"

struct port_checks_structure;
uint8_t PORT_CHECKS_CALL port_checks_real_level_load(const char *name) PORT_CHECKS_REAL(NAME_LEVEL_LOAD);
void PORT_CHECKS_CALL port_checks_real_level_gone(void) PORT_CHECKS_REAL(NAME_LEVEL_GONE);
uint8_t PORT_CHECKS_CALL port_checks_real_structure_load(const struct port_checks_structure *structure)
	PORT_CHECKS_REAL(NAME_STRUCTURE_LOAD);
void PORT_CHECKS_CALL port_checks_real_structure_gone(const struct port_checks_structure *structure)
	PORT_CHECKS_REAL(NAME_STRUCTURE_GONE);

uint8_t PORT_CHECKS_CALL port_checks_level_load(const char *name) PORT_CHECKS_WRAP(NAME_LEVEL_LOAD);
void PORT_CHECKS_CALL port_checks_level_gone(void) PORT_CHECKS_WRAP(NAME_LEVEL_GONE);
uint8_t PORT_CHECKS_CALL port_checks_structure_load(const struct port_checks_structure *structure)
	PORT_CHECKS_WRAP(NAME_STRUCTURE_LOAD);
void PORT_CHECKS_CALL port_checks_structure_gone(const struct port_checks_structure *structure)
	PORT_CHECKS_WRAP(NAME_STRUCTURE_GONE);

/* the game's record of the loaded level (src/maps/map_tags_and_load_progress.cpp,
   cache_file_globals), as far as this file reads it: where the level's data
   lies, and three sizes of the file's header. The data has a table at its
   start, the tags' data at its end, and between them the room of the one
   structure that is loaded, as large as the level's largest */
struct port_checks_level_globals
{
	uint8_t loaded, unknown01[3];
	uint8_t *base;               /* +0x4 */
	uint8_t unknown08[0x14 - 8];
	uint32_t unknown14, unknown18;
	uint32_t table_size;         /* +0x1c: the header's tag_data_size, at its +0x14 */
	uint32_t tags_size;          /* +0x20: its trailing_tag_size */
	int32_t whole_size;          /* +0x24: its tag_memory_size */
};
struct port_checks_structure
{
	uint32_t offset;
	int32_t size;
	uint8_t *address;
};
typedef char port_checks_level_place[offsetof(struct port_checks_level_globals, whole_size) == 0x24 ? 1 : -1];
extern struct port_checks_level_globals port_checks_level_record
	__asm__("?cache_file_globals@@3Us_cache_file_globals@@A") __attribute__((weak));

static struct
{
	uintptr_t base, room, tags, end, page_end; /* where the table, the room and the tags start, the data's end, and the end of its last page. base is 0 while no level is marked */
} port_checks_level;

static uintptr_t port_checks_sector(uintptr_t size)
{
	return (size + PORT_CHECKS_SECTOR - 1) & ~(uintptr_t)(PORT_CHECKS_SECTOR - 1);
}

/* Closes the structures' room but for [start, end), which is opened. An empty range, or one that does not lie in the room,
   leaves all of the room closed. */
static void port_checks_level_room(uintptr_t start, uintptr_t end)
{
	if (start < port_checks_level.room || end > port_checks_level.tags || end < start)
		start = end = port_checks_level.tags;
	__asan_unpoison_memory_region((void *)start, end - start);
	if (start > port_checks_level.room)
		__asan_poison_memory_region((void *)port_checks_level.room, start - port_checks_level.room);
	if (port_checks_level.tags > end)
		__asan_poison_memory_region((void *)end, port_checks_level.tags - end);
}

uint8_t PORT_CHECKS_CALL port_checks_level_load(const char *name)
{
	uint8_t loaded = port_checks_real_level_load(name);
	const struct port_checks_level_globals *level = &port_checks_level_record;
	port_checks_settings();
	port_checks_level.base = 0;
	if (loaded && level && port_checks_level_on && level->base && level->whole_size > 0)
	{
		uintptr_t base = (uintptr_t)level->base, end = base + (uintptr_t)level->whole_size;
		uintptr_t room = base + port_checks_sector(level->table_size), tags = end - level->tags_size;
		uintptr_t page_end = (end + PORT_CHECKS_PAGE - 1) & ~(uintptr_t)(PORT_CHECKS_PAGE - 1);
		if (room <= tags && tags < end && base >= PORT_CHECKS_CONSOLE_START && page_end <= PORT_CHECKS_CONSOLE_END)
		{
			port_checks_level.base = base;
			port_checks_level.room = room;
			port_checks_level.tags = tags;
			port_checks_level.end = end;
			port_checks_level.page_end = page_end;
			port_checks_level_room(tags, tags);
			if (page_end > end)
				__asan_poison_memory_region((void *)end, page_end - end);
			fprintf(stderr, "port checks: a level's own data is at %p, %lu bytes: the room of its structures, %lu "
				"bytes, is closed but for the one that is loaded, and so is what lies behind the data\n", (void *)base,
				(unsigned long)(end - base), (unsigned long)(tags - room));
		}
	}
	return loaded;
}

uint8_t PORT_CHECKS_CALL port_checks_structure_load(const struct port_checks_structure *structure)
{
	uint8_t loaded;
	uintptr_t start = (uintptr_t)structure->address, end = start + port_checks_sector((uintptr_t)structure->size);
	if (port_checks_level.base)
		port_checks_level_room(start, end); /* open before the file is read into it */
	loaded = port_checks_real_structure_load(structure);
	if (port_checks_level.base && !loaded)
		port_checks_level_room(port_checks_level.tags, port_checks_level.tags);
	return loaded;
}

void PORT_CHECKS_CALL port_checks_structure_gone(const struct port_checks_structure *structure)
{
	port_checks_real_structure_gone(structure);
	if (port_checks_level.base)
		port_checks_level_room(port_checks_level.tags, port_checks_level.tags);
}

/* the level goes: its data is closed whole until its memory has a new owner */
void PORT_CHECKS_CALL port_checks_level_gone(void)
{
	uintptr_t base = port_checks_level.base, end = port_checks_level.page_end;
	port_checks_real_level_gone();
	if (base)
	{
		port_checks_handed(base, end - base); /* the pools in it are forgotten */
		port_checks_level.base = 0;
		__asan_poison_memory_region((void *)base, end - base);
	}
}

/* Forgets the level that is marked when [start, end), which gets a new owner, touches its data. The new owner is the
   next
   level or anything else. The caller opens the bytes (port_checks_handed in checks.c). */
void port_checks_level_handed(uintptr_t start, uintptr_t end)
{
	if (port_checks_level.base && port_checks_level.base < end && port_checks_level.page_end > start)
		port_checks_level.base = 0;
}

#endif
