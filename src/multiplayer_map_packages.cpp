// @flags /O2 /Gr
/* The level lists use separate pools of campaign and multiplayer handles.
   Before it builds the lists for the main menu, the game reads patch.lvl from each content directory
   to add or replace multiplayer maps in the catalog. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "crc.h"
#include "files.h"
#include <string.h>
#include "multiplayer_map_packages.h"
#include "file_search.h"
#include "level_catalog.h"
#include "level_definitions.h"
#include "render_device.h"
#include "texture_cache_bitmaps.h"

/* the size of an entry in either list (s_level_datum in level_catalog.cpp) */
enum { k_level_datum_size = 8 };

// Entry 13 of g_game_subsystem_callback_table manages both pools across map loads.
// @retail 0x19bcd0
void level_handle_tables_initialize(void)
{
	s_record_pool *data = data_new_inlined("level handles", k_campaign_level_limit, k_level_datum_size, 0, g_memory_virtual_allocator);
	g_level_campaign_handles = data;
	data = data_new_inlined("multiplayer level handles", k_multiplayer_level_limit, k_level_datum_size, 0, g_memory_virtual_allocator);
	g_level_multiplayer_handles = data;
}

// @retail 0x19bd50
void level_handle_tables_dispose(void)
{
	if (g_level_multiplayer_handles)
	{
		data_dispose(g_level_multiplayer_handles);
		g_level_multiplayer_handles = 0;
	}
	if (g_level_campaign_handles)
	{
		data_dispose(g_level_campaign_handles);
		g_level_campaign_handles = 0;
	}
}

struct s_map_file_header
{
	long type;
	dword checksum;
};

enum
{
	k_map_package_type = 2,
	k_map_package_size = 0x2d3fc,

	/* the picture of the map, in rows of pixels */
	k_map_picture_row_count = 207,
	k_map_picture_row_size = 0x370
};

__declspec(noinline) bool map_file_checksum_valid(s_map_file_header *header);

// The checksum covers the whole file, including the header with its checksum field temporarily set to zero.
// @retail 0x19bdc0
bool map_file_checksum_valid(s_map_file_header *header)
{
	if (header->type != k_map_package_type)
		return false;

	dword checksum = header->checksum;
	dword crc;

	header->checksum = 0;
	crc = 0xffffffff;
	crc32_add_bytes(&crc, header, k_map_package_size);
	bool valid = checksum == crc;
	header->checksum = checksum;

	return valid;
}

/* The file patch.lvl of a map package: what the catalog's entry gets (s_multiplayer_level_entry) */
struct s_map_package
{
	s_map_file_header header;
	long kind;
	char path[k_level_path_length];
	long map_id;
	long unknown110;
	wchar_t names[k_level_language_count][k_level_name_length];
	wchar_t descriptions[k_level_language_count][k_level_description_length];
	long display_order;
	byte flags;
	byte unknownc59[3];
	byte maximum_teams[k_level_game_type_limit];
	byte picture[k_map_picture_row_count][k_map_picture_row_size];
};
CHECK_SIZE(s_map_package, k_map_package_size);

struct s_bitmap_data;
struct s_bitmap_view;
struct D3DTexture;

enum { _map_package_multiplayer_map = 1 };

// A valid package of a multiplayer map replaces the entry with the same map ID or takes a free slot.
// The slot keeps its tag references. If the bitmap lock fails, the old preview stays and the patch succeeds.
// @retail 0x19be00
bool __stdcall level_apply_map_package(s_content_item *item, s_map_package *package)
{
	bool result = false;
	if (package->kind == _map_package_multiplayer_map)
	{
		result = map_file_checksum_valid(&package->header);
		if (result)
		{
			s_multiplayer_level_entry *entry = level_find_multiplayer_map(package->map_id);
			if (!entry)
				entry = level_find_multiplayer_map(NONE);
			if (!entry)
				result = false;
			else
			{
				s_tag_reference picture = entry->picture;
				memset(entry, 0, sizeof(*entry));
				memcpy(entry->descriptions, package->descriptions, sizeof(entry->descriptions));
				entry->flags = package->flags;
				entry->map_id = package->map_id;
				memcpy(entry->maximum_teams, package->maximum_teams, sizeof(entry->maximum_teams));
				memcpy(entry->names, package->names, sizeof(entry->names));
				memcpy(entry->map_path, package->path, sizeof(entry->map_path));
				entry->display_order = package->display_order;
				entry->picture.tag_index = picture.tag_index;
				entry->picture.group_tag = picture.group_tag;
				long const *bitmap_tag_index = &entry->picture.tag_index;
				s_bitmap_data *bitmap = *(s_bitmap_data **)(g_tag_instances[*bitmap_tag_index & 0xffff].bytes + 0x48);
				bitmap_get_full_texture((s_bitmap_view *)bitmap);
				texture_cache_bitmap_load_and_pin(bitmap);
				long stride;
				void *bits = bitmap_lock_pixels((s_bitmap_view *)bitmap, false, &stride);
				if (bits)
				{
					// Only the texture can have padding between preview rows.
					byte *pixels = (byte *)bits;
					byte const *image = package->picture[0];
					for (long row = 0; row < k_map_picture_row_count; row++)
					{
						memcpy(pixels, image, sizeof(package->picture[0]));
						image += sizeof(package->picture[0]);
						pixels += stride;
					}
					bitmap_get_full_texture((s_bitmap_view *)bitmap);
				}
				// Keep the file name and replace the directory with the content directory.
				s_level_path path;
				path.string[0] = 0;
				char const *name = strrchr(package->path, '\\');
				if (name)
					name++;
				else
					name = package->path;
				level_path_print(&path, "%s\\%s", item->directory, name);
				char *destination = entry->map_path;
				strncpy(destination, path.string, sizeof(entry->map_path));
				destination[sizeof(entry->map_path) - 1] = 0;
			}
		}
	}
	return result;
}

// A missing, unreadable or rejected patch makes level_load_content_maps flag a main menu error.
// @retail 0x19bfd0
bool __stdcall level_load_map_patch(s_content_item *item)
{
	s_file_location file;
	s_map_package package;
	package.flags = 0;
	file_ref_create(&file, true, item->directory);
	bool result = false;
	if ((byte)file.flags & 1)
		file_path_string_cut_last_part(file.path);
	file_path_append_name(file.path, "patch.lvl");
	*(byte *)&file.flags |= 1;
	if (file_ref_exists(&file))
	{
		dword error;
		result = file_ref_open(&file, 1, &error);
		if (!result)
			return result;
		result = file_ref_read(&file, k_map_package_size, &package, false);
		file_ref_close(&file);
		if (result)
			return level_apply_map_package(item, &package);
	}
	return result;
}
