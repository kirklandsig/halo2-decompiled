// @flags /O2 /Gr
/* Adds downloaded multiplayer maps to the catalog, the map entries in the globals tag, or replaces maps there.
   The file patch.lvl in a content directory holds the names, descriptions, team limits and picture of one map.
   Start at level_load_map_patch, at the end. The game calls it for each content directory before it builds the
   level lists for the main menu.
   The file also allocates the two pools of level handles, the records of the campaign and multiplayer lists. */

#include "base_definitions.h"
#include "globals.h"
#include "cache_tag_instances.h"
#include "data_array.h"
#include "crc.h"
#include "files.h"
#include "file_search.h"
#include <string.h>
#include "multiplayer_map_packages.h"
#include "bitmap_sequences.h"
#include "level_catalog.h"
#include "level_definitions.h"
#include "render_device.h"
#include "texture_cache_bitmaps.h"

#define k_map_package_crc_seed 0xffffffff

// Allocate the campaign and multiplayer level handle pools.
// g_game_subsystem_callback_table calls this at the start of the program and level_handle_tables_dispose at its
// end. For each map, level_lists_rebuild and level_lists_invalidate use the same pools again.
// @retail 0x19bcd0
void level_handle_tables_initialize(void)
{
	s_record_pool *handles = data_new_inlined("level handles", k_campaign_level_limit,
		(long)sizeof(s_level_datum), 0, g_memory_virtual_allocator);
	g_level_campaign_handles = handles;
	handles = data_new_inlined("multiplayer level handles", k_multiplayer_level_limit,
		(long)sizeof(s_level_datum), 0, g_memory_virtual_allocator);
	g_level_multiplayer_handles = handles;
}

// Releases both pools of level handles.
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

// The first bytes of patch.lvl.
struct s_map_package_header
{
	long type; // k_map_package_type
	dword checksum;
};

enum
{
	k_map_package_type = 2,
	_map_package_multiplayer_map = 1, // the only kind that the game installs

	/* the picture of the map: the number of rows, and the size of a row in bytes */
	k_map_picture_row_count = 207,
	k_map_picture_row_size = 0x370
};

// The on-disk layout of patch.lvl.
struct s_map_package
{
	s_map_package_header header;
	long kind; // _map_package_multiplayer_map
	char path[k_level_path_length]; // of the map file, of which only the file name counts
	long map_id;
	long unknown110;
	wchar_t names[k_language_count][k_level_name_length];
	wchar_t descriptions[k_language_count][k_level_description_length];
	long display_order;
	byte flags;
	byte unknownc59[3];
	byte maximum_teams[k_level_game_type_limit];
	byte picture[k_map_picture_row_count][k_map_picture_row_size];
};
CHECK_SIZE(s_map_package, 0x2d3fc);

// The declaration keeps the original compiler from inlining the function.
__declspec(noinline) bool map_package_checksum_valid(s_map_package_header *header);

// Return true if the package has the expected type and its checksum matches.
// The caller must supply the complete package. The checksum covers the entire package,
// including the header with its checksum field temporarily set to zero.
// @retail 0x19bdc0
bool map_package_checksum_valid(s_map_package_header *header)
{
	if (header->type != k_map_package_type)
		return false;

	dword checksum = header->checksum;
	dword crc;

	header->checksum = 0;
	crc = k_map_package_crc_seed;
	crc32_add_bytes(&crc, header, (long)sizeof(s_map_package));
	bool valid = checksum == crc;
	header->checksum = checksum;

	return valid;
}

// Install a multiplayer map in the catalog and return true if it takes a slot.
// A valid package replaces the entry with the same map ID or takes a free slot.
// The slot keeps its picture tag. If the bitmap lock returns NULL, the patch succeeds without updating the preview.
// @retail 0x19be00
bool __stdcall level_apply_map_package(s_content_item *item, s_map_package *package)
{
	bool result = false;
	if (package->kind == _map_package_multiplayer_map)
	{
		result = map_package_checksum_valid(&package->header);
		if (result)
		{
			s_multiplayer_level_entry *entry = level_find_multiplayer_map(package->map_id);
			if (!entry)
				entry = level_find_multiplayer_map(NONE);
			if (!entry)
				result = false;
			else
			{
				// Reuse the preview texture already assigned to this slot.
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
				// The texture cache and renderer use different views of the same bitmap element.
				s_bitmap_data *bitmap = (s_bitmap_data *)
					g_tag_instances[*bitmap_tag_index & k_tag_index_mask].bitmap->bitmaps;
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

// Read patch.lvl from the content directory and return true if the map is installed.
// A missing, unreadable or rejected patch makes level_load_content_maps flag a main menu error.
// @retail 0x19bfd0
bool __stdcall level_load_map_patch(s_content_item *item)
{
	s_file_location file;
	s_map_package package;
	package.flags = 0;
	file_ref_create(&file, true, item->directory);
	bool result = false;
	if ((byte)file.flags & _file_reference_flag_is_file)
		file_path_string_cut_last_part(file.path);
	file_path_append_name(file.path, "patch.lvl");
	file.low_flags |= (long)_file_reference_flag_is_file;
	if (file_ref_exists(&file))
	{
		dword error;
		result = file_ref_open(&file, _file_open_flag_read, &error);
		if (!result)
			return result;
		result = file_ref_read(&file, (long)sizeof(package), &package, false);
		file_ref_close(&file);
		if (result)
			return level_apply_map_package(item, &package);
	}
	return result;
}
