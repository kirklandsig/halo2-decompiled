/* Finding the next campaign map for the level loader. */

#ifndef CAMPAIGN_MAP_PATH_H
#define CAMPAIGN_MAP_PATH_H

/* Returns the path from the campaign entry with the next higher map ID, or NULL outside
   a campaign or if no successor can be found.
   With no campaign ID in the options, looks up both IDs by the current map filename. */
char *__fastcall campaign_get_next_map_path();

#endif
