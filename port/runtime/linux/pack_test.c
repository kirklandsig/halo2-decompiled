/* Check a menu entry recovered from a map list, and the two separated
   blocks the game sees when it reads a map's own entry.
   clang -O1 -Wno-ignored-attributes -Iport/platform -ffunction-sections -Wl,--gc-sections \
       port/runtime/linux/pack_test.c -o build/pack_test && build/pack_test */
#include "../map_pack_records.c"
#include "../map_pack_entries.c"
#include "../map_pack_maps.c"
#include <assert.h>

static unsigned char record[PATCH_BYTES];

/* The first occurrence of the name is a decoy without a map number.
   Only the second leads to a complete record, including its last pixel. */
static void entry(void)
{
	static unsigned char bytes[4 + FROM_PATH];
	struct port_pack_list list = {.bytes = bytes, .length = sizeof(bytes)};
	struct port_pack_map map = {.name = "x.map", .number = 42};
	unsigned char *path = bytes + 4;
	bytes[0] = 'x';
	strcpy((char *)path, "maps\\X.map");
	path[NUMBER_PLACE] = 42;
	path[PATCH_NAMES - PATCH_MAP_PATH] = 'X';
	path[PATCH_FLAGS - PATCH_MAP_PATH] = 1;
	path[PATCH_TEAMS - PATCH_MAP_PATH] = 8;
	path[FROM_PATH - 1] = 73;
	port_entry_find(&list, &map);
	assert(map.place == 4 && !port_record_of_entry(&list, &map, 1, 0, record));
	assert(record[0] == 2 && record[PATCH_KIND] == 1 && record[PATCH_BYTES - 1] == 73);
	assert(!memcmp(record + PATCH_MAP_PATH, path, FROM_PATH));
	map.number_offset++;
	assert(port_record_of_entry(&list, &map, 1, 0, record));
	record[PATCH_TEAMS]++;
	assert(port_record_wrong(record));
}

/* Adjacent on disk, the blocks have a gap of two bytes in memory. */
long port_disc_read(const struct port_disc_file *file, long long at, void *out, size_t size)
{
	if (at < 0 || at > 6 || size > 6 - at)
		return 0;
	memcpy(out, &"abWXYZ"[at], size);
	return size;
}

int main(void)
{
	struct port_map_data data = {.first = 2, .second = 4, .memory = 8, .short_name = "Map"};
	char out[4];
	assert(port_data_read(&data, TAG_MEMORY, out, 2) && !memcmp(out, "ab", 2));
	assert(!port_data_read(&data, TAG_MEMORY + 1, out, 2));
	assert(port_data_read(&data, TAG_MEMORY + 4, out, 4) && !memcmp(out, "WXYZ", 4));
	assert(!port_name_put(&data, "pack/MAP.map", record));
	assert(!strcmp((char *)record + PATCH_MAP_PATH, "Map"));
	assert(port_name_put(&data, "pack/MAP.two.map", record));
	entry();
	return 0;
}
