/* The map copy borrows its buffer from a temporary texture cache while the loading screen runs. */

#ifndef MAIN_MAP_COPY_WAIT_H
#define MAIN_MAP_COPY_WAIT_H

/* Waits for the map named by the game options' map_path and returns true when it is cached
   on disk. Returns false once three failures are on record for this map. The network and
   loading screen keep running during the wait. The temporary heap is released on either outcome. */
bool __stdcall main_wait_for_map_copy(char const *map_name);

#endif
