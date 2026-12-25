/* The map copy borrows its buffer from a temporary texture cache while the loading screen runs. */

#ifndef MAIN_MAP_COPY_WAIT_H
#define MAIN_MAP_COPY_WAIT_H

/* Mode 2 keeps the loading screen and network active until the map is available on the utility drive.
   Three failed copy attempts make the request return false. */
bool __stdcall main_wait_for_map_copy(char const *map_name);

#endif
