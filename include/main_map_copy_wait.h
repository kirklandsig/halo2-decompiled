/* The map copy borrows its buffer from a temporary texture cache while the loading screen runs. */

#ifndef MAIN_MAP_COPY_WAIT_H
#define MAIN_MAP_COPY_WAIT_H

/* The network and loading screen keep running while the map named by the game options' map_path
   copies to the disk cache. Return true when cached or false once three failures are on record
   for this map. Release the temporary heap on either outcome. */
bool __stdcall main_wait_for_map_copy(char const *map_name);

#endif
