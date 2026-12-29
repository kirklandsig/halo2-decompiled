/* Setting up and releasing level wind for a map. */

#ifndef LEVEL_WIND_LIFECYCLE_H
#define LEVEL_WIND_LIFECYCLE_H

/* Clears the wind state for a new map and fills its noise table. */
void level_wind_start_map(void);

/* Marks the wind state as not in use when a map is left. Its contents stay until the next map. */
void level_wind_end_map(void);

#endif
