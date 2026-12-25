/* The largest size of a map file for each type of map. */

#ifndef CACHE_FILE_SIZE_LIMITS_H
#define CACHE_FILE_SIZE_LIMITS_H

/* Returns the largest size in bytes. The types are 0 campaign, 1 multiplayer, 2 main menu, 3 shared and 4
   campaign shared. */
long __fastcall cache_file_get_maximum_size(long type);

#endif
