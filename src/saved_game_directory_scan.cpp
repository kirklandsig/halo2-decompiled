#include "base_definitions.h"
#include "files.h"
#include <string.h>

// @flags /O2 /Gr

bool memory_unit_get_drive_letter(long memory_unit, char *drive_letter);
char *string_format_bounded(char *buffer, long maximum_count, const char *format, ...);
char *string_append_suffix(char *string, const char *suffix);
const char *saved_game_type_get_storage_name(long type);
bool file_ref_exists(s_file_path_record *file);

// Formats the root path of a storage device or returns an empty string if the device has no drive letter.
// @retail 0x216400
char *saved_game_storage_get_root(long memory_unit, char *buffer, short capacity)
{
	char drive_letter;
	if (memory_unit_get_drive_letter(memory_unit, &drive_letter))
		string_format_bounded(buffer, capacity, "%c:\\", drive_letter);
	else
		buffer[0] = 0;
	return buffer;
}

// Builds a file path by appending the filename for a save type to its directory.
// @retail 0x216d70
bool saved_game_compose_file_path(const char *directory, char *path, long type)
{
	strncpy(path, directory, 0x100);
	path[0xff] = 0;
	string_append_suffix(path, saved_game_type_get_storage_name(type));
	return true;
}

struct s_storage_file_reference
{
	dword signature;
	word flags;
	short location;
	char path[0x100];
	__int64 state;
};

// Counts all save directories on the storage device regardless of file type.
// @retail 0x217590
long saved_game_storage_count_directories(long memory_unit)
{
	char root[8] = "";
	char drive_letter;
	long count = 0;
	if (memory_unit_get_drive_letter(memory_unit, &drive_letter))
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



void __stdcall saved_game_parse_display_name(word const *display_name, long type, char *language, word *name);
void unicode_string_snprintf(word *buffer, long maximum_count, word const *format, ...);
void unicode_string_to_ascii(const word *source, char *destination, long maximum_count);

struct s_saved_game_directory_entry
{
    char directory[20];
    word name[17];
    byte unknown36[2];
    long type;
    byte unknown3c;
    char language;
    byte unknown3e[2];
};

struct s_saved_game_directory_list
{
    long count;
    s_saved_game_directory_entry entries[4096];

    bool full() const { return count == 4096; }
    long new_index() { return count++; }
    s_saved_game_directory_entry *get(long index) { return &entries[index]; }
};

/* appends entries to a caller's list */
struct s_saved_game_list_appender
{
    s_saved_game_directory_list *list;

    s_saved_game_list_appender(s_saved_game_directory_list *target) : list(target) {}
    bool add(s_saved_game_directory_entry const *entry)
    {
        bool result = !list->full();
        if (result)
            *list->get(list->new_index()) = *entry;
        return result;
    }
};

/* lists the saved games on a memory unit: each save's directory is matched
   against the eleven storage types, and a recognised one is appended to the
   caller's list through an appender that stops at 4096 entries */
// @retail 0x2164c0
void saved_game_storage_list_files(long memory_unit, s_saved_game_directory_list *list)
{
    char drive;
    if (memory_unit_get_drive_letter(memory_unit, &drive))
    {
        s_saved_game_list_appender appender(list);
        char root[8] = "";
        saved_game_storage_get_root(memory_unit, root, sizeof(root));
        XGAME_FIND_DATA data;
        HANDLE find = XFindFirstSaveGame(root, &data);
        if (find != INVALID_HANDLE_VALUE)
        {
            do
            {
                s_saved_game_directory_entry entry;
                memset(&entry, 0, sizeof(entry));
                strncpy(entry.directory, data.szSaveGameDirectory, sizeof(entry.directory));
                entry.directory[19] = 0;
                long type;
                for (type = 0; type < 11; type++)
                {
                    char path[256];
                    path[0] = 0;
                    saved_game_compose_file_path(entry.directory, path, type);
                    s_storage_file_reference file;
                    memset(&file, 0, sizeof(file));
                    file.signature = FILE_REFERENCE_SIGNATURE;
                    file.location = NONE;
                    if (file.flags & 1)
                    {
                        short length = (short)strlen(file.path);
                        while (length > 0 && file.path[length] != '\\') length--;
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
                        file.path[255] = 0;
                    }
                    file.flags |= 1;
                    if (file_ref_exists((s_file_path_record *)&file))
                        goto found;
                }
                {
                    word description[256];
                    unicode_string_snprintf(description, 256, L"unrecognized saved game file found by XFindNextSaveGame(): display name= '%s' path= '%hs'", data.szSaveGameName, data.wfd.cFileName);
                    char text[256];
                    unicode_string_to_ascii(description, text, 256);
                }
                goto next;
found:
                {
                    entry.type = type;
                    saved_game_parse_display_name(data.szSaveGameName, type, &entry.language, entry.name);
                    if (!appender.add(&entry))
                        break;
                }
next:;
            } while (XFindNextSaveGame(find, &data));
            XFindClose(find);
        }
    }
}
