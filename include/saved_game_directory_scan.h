/* The storage scan identifies saves by the files in each directory and collects their display names. */

#ifndef SAVED_GAME_DIRECTORY_SCAN_H
#define SAVED_GAME_DIRECTORY_SCAN_H

struct s_saved_game_directory_list;

/* Formats the root path of a storage device or returns an empty string if the device has no drive letter. */
char *__fastcall saved_game_storage_get_root(long memory_unit, char *buffer, short capacity);

/* Builds a file path by appending the filename for a save type to its directory. */
bool __fastcall saved_game_compose_file_path(const char *directory, char *path, long type);

/* Counts all save directories on the storage device regardless of file type. */
long __fastcall saved_game_storage_count_directories(long memory_unit);

/* Each directory contributes the first matching file among eleven save types. The caller's list holds at
   most 4096 entries. */
void __fastcall saved_game_storage_list_files(long memory_unit, s_saved_game_directory_list *list);

#endif
