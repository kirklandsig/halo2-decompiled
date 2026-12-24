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

// Entry 13 of g_game_subsystem_callback_table manages both pools across map loads.
// @retail 0x19bcd0
void level_handle_tables_initialize(void)
{
	s_record_pool *data = data_new_inlined("level handles", 20, 8, 0, g_memory_virtual_allocator);
	g_level_campaign_handles = data;
	data = data_new_inlined("multiplayer level handles", 50, 8, 0, g_memory_virtual_allocator);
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

__declspec(noinline) bool map_file_checksum_valid(s_map_file_header *header);

// The header must start a complete type 2 file. The checksum covers all 0x2d3fc bytes,
// including the header with its checksum field temporarily set to zero.
// @retail 0x19bdc0
bool map_file_checksum_valid(s_map_file_header *header)
{
	if (header->type != 2)
		return false;

	dword checksum = header->checksum;
	dword crc;

	header->checksum = 0;
	crc = 0xffffffff;
	crc32_add_bytes(&crc, header, 0x2d3fc);
	bool valid = checksum == crc;
	header->checksum = checksum;

	return valid;
}

struct s_map_package
{
	s_map_file_header header;
	long kind;
	char path[0x100];
	long map_id;
	long unknown110;
	byte names[9][0x40];
	byte descriptions[9][0x100];
	long sort_order;
	byte flags;
	byte unknownc59[3];
	dword team_limits_by_mode[4];
	byte images[207][0x370];
};

struct s_level_tags
{
	long tag_index;
	long bitmap_tag_index;
};

struct s_loaded_map_view
{
	long map_id;
	s_level_tags tags;
	byte names[9][0x40];
	byte descriptions[9][0x100];
	char path[0x100];
	long sort_order;
	byte flags;
	byte unknownc51[3];
	dword team_limits_by_mode[4];
};

struct s_content_item
{
	char directory[0x104];
	word display_name[0x80];
};

struct s_entry_c;
struct s_bitmap_data;
struct s_bitmap_view;
struct D3DTexture;
struct s_level_path { char string[0x104]; };
s_entry_c *level_find_multiplayer_map(long map_id);
D3DTexture *bitmap_get_full_texture(s_bitmap_view *bitmap);
void *bitmap_lock_pixels(s_bitmap_view *bitmap, long wait, long *pitch);
bool texture_cache_bitmap_load_and_pin(s_bitmap_data *bitmap);
char *level_path_print(s_level_path *path, char const *format, ...);
s_file_path_record *file_ref_create(s_file_path_record *file, bool replace, const char *name);
bool file_ref_exists(s_file_path_record *file);

// A valid package of kind 1 replaces the entry with the same map ID or takes a free slot.
// The slot keeps its tag references. If the bitmap lock fails, the old preview stays and the patch succeeds.
// @retail 0x19be00
bool __stdcall level_apply_map_package(s_content_item *item, s_map_package *package)
{
	bool result = false;
	if (package->kind == 1)
	{
		result = map_file_checksum_valid(&package->header);
		if (result)
		{
			s_loaded_map_view *entry = (s_loaded_map_view *)level_find_multiplayer_map(package->map_id);
			if (!entry)
				entry = (s_loaded_map_view *)level_find_multiplayer_map(NONE);
			if (!entry)
				result = false;
			else
			{
				s_level_tags tags = entry->tags;
				memset(entry, 0, sizeof(*entry));
				memcpy(entry->descriptions, package->descriptions, sizeof(entry->descriptions));
				entry->flags = package->flags;
				entry->map_id = package->map_id;
				memcpy(entry->team_limits_by_mode, package->team_limits_by_mode, sizeof(entry->team_limits_by_mode));
				memcpy(entry->names, package->names, sizeof(entry->names));
				memcpy(entry->path, package->path, sizeof(entry->path));
				entry->sort_order = package->sort_order;
				entry->tags.bitmap_tag_index = tags.bitmap_tag_index;
				entry->tags.tag_index = tags.tag_index;
				long const *bitmap_tag_index = &entry->tags.bitmap_tag_index;
				s_bitmap_data *bitmap = *(s_bitmap_data **)(g_tag_instances[*bitmap_tag_index & 0xffff].bytes + 0x48);
				bitmap_get_full_texture((s_bitmap_view *)bitmap);
				texture_cache_bitmap_load_and_pin(bitmap);
				long stride;
				void *bits = bitmap_lock_pixels((s_bitmap_view *)bitmap, false, &stride);
				if (bits)
				{
					// Only the texture can have padding between preview rows.
					byte *pixels = (byte *)bits;
					byte const *image = package->images[0];
					for (long row = 0; row < 207; row++)
					{
						memcpy(pixels, image, sizeof(package->images[0]));
						image += sizeof(package->images[0]);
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
				char *destination = entry->path;
				strncpy(destination, path.string, sizeof(entry->path));
				destination[sizeof(entry->path) - 1] = 0;
			}
		}
	}
	return result;
}

// A missing, unreadable or rejected patch makes level_load_content_maps flag a main menu error.
// @retail 0x19bfd0
bool __stdcall level_load_map_patch(s_content_item *item)
{
	s_file_path_record file;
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
		result = file_ref_read(&file, 0x2d3fc, &package, false);
		file_ref_close(&file);
		if (result)
			return level_apply_map_package(item, &package);
	}
	return result;
}
