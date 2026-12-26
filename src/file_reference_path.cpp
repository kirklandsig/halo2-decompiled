// @flags /O2 /Gr
/* Gives the full path of a file reference, with the drive, as the asynchronous file helpers in
   async_file_tasks.cpp open it. */

#include "file_reference_path.h"
#include "file_search.h"
#include "files.h"

/* Writes the path to path, which must hold 256 characters, and returns it. The path is taken apart into
   directory, name and extension and put together again. */
// @retail 0x1a1870
char *file_reference_get_path(s_file_location const *file, char *path)
{
	char parsed_path[k_file_path_capacity] = "";
	char *name;
	char *extension;
	char *directory;
	char *directory_name;

	file_path_make_absolute(file->path, parsed_path);
	file_path_string_separate_parts(parsed_path, &name, &extension, &directory, &directory_name,
		(bool)(file->low_flags & _file_reference_flag_is_file));
	path[0] = 0;
	file_path_append_name(path, directory);
	file_path_append_name(path, name);
	file_path_append_extension(path, extension);
	return path;
}
