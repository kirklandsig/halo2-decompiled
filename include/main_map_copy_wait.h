/* The wait for a map to be copied from the disc to the hard disk. The copy borrows its buffer from a
   temporary texture cache while the loading screen runs. */

#ifndef MAIN_MAP_COPY_WAIT_H
#define MAIN_MAP_COPY_WAIT_H

/* Waits for the copy of a map and returns true when it is cached on the hard disk. map_name is a path
   such as the map_path of the game options. Returns false once three failures are on record for this map. The network and
   loading screen keep running during the wait. The temporary heap is released on either outcome. */
bool __stdcall main_wait_for_map_copy(char const *map_name);

#endif
