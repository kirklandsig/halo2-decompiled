/* The map copy borrows its buffer from a temporary texture cache while the loading screen runs. */

#ifndef MAIN_MAP_COPY_WAIT_H
#define MAIN_MAP_COPY_WAIT_H

/* Keep the network and loading screen running while the map copies to the utility drive.
   Return true when the map is cached or false after three failed copies. Release the temporary
   heap on either outcome. */
bool __stdcall main_wait_for_map_copy(char const *map_name);

#endif
