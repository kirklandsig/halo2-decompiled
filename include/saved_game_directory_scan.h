/* The storage scan identifies saves by the files in each directory and collects their display names. */

#ifndef SAVED_GAME_DIRECTORY_SCAN_H
#define SAVED_GAME_DIRECTORY_SCAN_H

struct s_saved_game_directory_list;

/* Returns buffer with the drive root, or an empty string if the device has no drive letter. Capacity is in bytes. */
char *__fastcall saved_game_storage_get_root(long memory_unit, char *buffer, short capacity);

/* Appends the save type's filename to a directory that includes its trailing separator. Supply
   k_saved_game_path_capacity bytes. Always returns true. */
bool __fastcall saved_game_compose_file_path(const char *directory, char *path, long type);

/* Counts all save directories on the storage device regardless of file type. */
long __fastcall saved_game_storage_count_directories(long memory_unit);

/* Appends the first recognized file in each directory in save type order, up to 4096 entries in all. Skips
   devices without a drive letter. */
void __fastcall saved_game_storage_list_files(long memory_unit, s_saved_game_directory_list *list);

#endif
