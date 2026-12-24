// @flags /O2 /Gr
/* Gives the full path of a file reference, with the drive, as the asynchronous file helpers in
   async_file_tasks.cpp open it. */

#include "base_definitions.h"

/* A file reference, as in file_search.cpp. files.h has the same bytes as s_file_path_record. */
struct file_reference_data
{
	dword signature;
	byte flags; /* e_file_reference_flags: bit 0 set for a file, clear for a directory */
	byte unknown05;
	word unknown06;
	char path[256];
	byte unknown108[8];
};

void file_path_make_absolute(const char *path, char *dest);
void file_path_string_separate_parts(char *path, char **a, char **b, char **c, char **d, bool flag);
void file_path_append_name(char *path, const char *name);
void file_path_append_extension(char *path, const char *extension);

/* Writes the path to path, which must hold 256 characters, and returns it. The path is taken apart into
   directory, name and extension and put together again. */
// @retail 0x1a1870
char *file_reference_get_path(file_reference_data const *file, char *path)
{
	char parsed_path[256] = "";
	char *name;
	char *extension;
	char *directory;
	char *parent;

	file_path_make_absolute(file->path, parsed_path);
	file_path_string_separate_parts(parsed_path, &name, &extension, &directory, &parent, (bool)(file->flags & 1));
	path[0] = 0;
	file_path_append_name(path, directory);
	file_path_append_name(path, name);
	file_path_append_extension(path, extension);
	return path;
}
