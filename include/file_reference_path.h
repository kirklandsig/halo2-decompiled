/* The path stored in a file reference. */

#ifndef FILE_REFERENCE_PATH_H
#define FILE_REFERENCE_PATH_H

struct file_reference_data;

/* Writes the path to path, which must hold 256 characters, and returns it. The path is taken apart into
   directory, name and extension and put together again. */
char *__fastcall file_reference_get_path(file_reference_data const *file, char *path);

#endif
