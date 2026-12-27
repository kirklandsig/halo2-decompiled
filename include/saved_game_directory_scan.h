/* The storage scan identifies saves by the files in each directory and collects their display names. The helpers
   build a device's root path and a save's file path. Device number device_index is 0 for the hard disk and
   1 through 8 for controller memory units. */

#ifndef SAVED_GAME_DIRECTORY_SCAN_H
#define SAVED_GAME_DIRECTORY_SCAN_H

struct s_saved_game_location_table;

/* Returns buffer with the drive root, or an empty string if the device has no drive letter. Capacity is in bytes. */
char *__fastcall saved_game_storage_get_root(long device_index, char *buffer, short capacity);

/* Writes the directory and the save type's filename into path and always returns true.
   The directory must include its trailing separator. Supply k_saved_game_path_capacity bytes for path. */
bool __fastcall saved_game_compose_file_path(const char *directory, char *path, long type);

/* Counts all save directories on the storage device regardless of file type. */
long __fastcall saved_game_storage_count_directories(long device_index);

/* Appends to list an entry for each save directory on the device that holds a known file. In each directory it
   tries the filenames in save type order and takes the first that exists. Directories come in the order found,
   behind the entries already there. Once the list holds k_saved_game_location_count entries, the next match
   ends the scan. A device without a drive letter adds nothing. */
void __fastcall saved_game_storage_list_files(long device_index, s_saved_game_location_table *list);

#endif
