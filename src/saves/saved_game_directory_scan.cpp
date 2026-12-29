// The storage scan identifies saves by the files in each directory and collects their display names.
// Device 0 is the hard disk. Devices 1 through 8 are the controllers' memory units.
// A separate count includes directories with no recognized save file.
// The path helpers build a device's root path and the path to a save's data file.

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "files.h"
#include <string.h>
#include "saved_game_directory_scan.h"
#include "input_gamepads.h"
#include "string_format.h"
#include "string_append.h"
#include "saved_game_storage.h"
#include "saved_game_file_names.h"
#include "unicode_strings.h"

// @flags /O2 /Gr

// Formats the root path of a storage device or returns an empty string if the device has no drive letter.
// @retail 0x216400
char *saved_game_storage_get_root(long device_index, char *buffer, short capacity)
{
	char drive_letter;
	if (memory_unit_get_drive_letter(device_index, &drive_letter))
		string_format_bounded(buffer, capacity, "%c:\\", drive_letter);
	else
		buffer[0] = 0;
	return buffer;
}

// Writes the directory and the save type's filename into path and always returns true.
// The directory must include its trailing backslash.
// @retail 0x216d70
bool saved_game_compose_file_path(const char *directory, char *path, long type)
{
	strncpy(path, directory, k_saved_game_path_capacity);
	path[k_saved_game_path_capacity - 1] = 0;
	string_append_suffix(path, saved_game_type_get_storage_name(type));
	return true;
}

/* An s_file_location for the existence check in saved_game_storage_list_files. The state field occupies the
   space of handle and position in s_file_location, to match the original's code. */
struct s_storage_file_reference
{
	dword signature;
	word flags;
	short location;
	char path[k_saved_game_path_capacity];
	__int64 state;
};

// Counts all save directories on the storage device regardless of file type.
// @retail 0x217590
long saved_game_storage_count_directories(long device_index)
{
	char root[k_drive_root_capacity] = "";
	char drive_letter;
	long count = 0;
	if (memory_unit_get_drive_letter(device_index, &drive_letter))
		string_format_bounded(root, sizeof(root), "%c:\\", drive_letter);
	else
		root[0] = 0;
	XGAME_FIND_DATA data;
	HANDLE find = XFindFirstSaveGame(root, &data);
	if (find != INVALID_HANDLE_VALUE)
	{
		do
		{
			count++;
		}
		while (XFindNextSaveGame(find, &data));
		XFindClose(find);
	}
	return count;
}

struct s_saved_game_list_appender
{
	s_saved_game_location_table *list;

	s_saved_game_list_appender(s_saved_game_location_table *target) : list(target) {}
	bool add(s_saved_game_file_location const *entry)
	{
		bool result = !list->full();
		if (result)
			*list->get(list->new_index()) = *entry;
		return result;
	}
};

/* Append the first file found in each directory, trying names in e_saved_game_type order.
   The scan leaves existing entries in the list and stops when another match will not fit. */
// @retail 0x2164c0
void saved_game_storage_list_files(long device_index, s_saved_game_location_table *list)
{
	char drive;
	if (memory_unit_get_drive_letter(device_index, &drive))
	{
		s_saved_game_list_appender appender(list);
		char root[k_drive_root_capacity] = "";
		saved_game_storage_get_root(device_index, root, sizeof(root));
		XGAME_FIND_DATA data;
		HANDLE find = XFindFirstSaveGame(root, &data);
		if (find != INVALID_HANDLE_VALUE)
		{
			do
			{
				s_saved_game_file_location entry;
				memset(&entry, 0, sizeof(entry));
				strncpy(entry.directory, data.szSaveGameDirectory, sizeof(entry.directory));
				entry.directory[sizeof(entry.directory) - 1] = 0;
				long type;
				for (type = _saved_game_type_profile; type < k_saved_game_file_type_count; type++)
				{
					char path[k_saved_game_path_capacity];
					path[0] = 0;
					saved_game_compose_file_path(entry.directory, path, type);

					// Build a file reference for the existence check. Its path and flags start empty, so the test
					// of the file flag always fails and no backslash goes in front of the path.
					s_storage_file_reference file;
					memset(&file, 0, sizeof(file));
					file.signature = FILE_REFERENCE_SIGNATURE;
					file.location = NONE;
					if (file.flags & _file_reference_flag_is_file)
					{
						short length = (short)strlen(file.path);
						while (length > 0 && file.path[length] != '\\')
							length--;
						file.path[length] = 0;
					}
					if (*path)
					{
						size_t length = strlen(file.path);
						char *end = file.path + length;
						if (end != file.path && end[-1] != '\\')
						{
							*end++ = '\\';
							*end = 0;
							length++;
						}
						strncpy(end, path, sizeof(file.path) - length);
						file.path[sizeof(file.path) - 1] = 0;
					}
					file.flags |= (long)_file_reference_flag_is_file;
					if (file_ref_exists((s_file_location *)&file))
						goto found;
				}
				{
					/* No known file was found. The diagnostic is formatted and discarded. */
					word description[256];
					unicode_string_snprintf(description, 256,
						L"unrecognized saved game file found by XFindNextSaveGame(): display name= '%s' path= '%hs'",
						data.szSaveGameName, data.wfd.cFileName);
					char text[256];
					unicode_string_to_ascii(description, text, 256);
				}
				goto next;
found:
				{
					// If no type prefix is recognized, the language stays NONE. The scan still lists the save,
				// but a later read requires a language and cannot start.
					entry.type = type;
					saved_game_parse_display_name(data.szSaveGameName, type, &entry.language, entry.display_name);
					if (!appender.add(&entry))
						break;
				}
next:;
			} while (XFindNextSaveGame(find, &data));
			XFindClose(find);
		}
	}
}
