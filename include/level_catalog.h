/* The campaign catalog pairs a campaign ID (key0) and map ID (key1) with a scenario path (name).
   The game uses these entries to find the current level and advance through the campaign by map ID. */

#ifndef LEVEL_CATALOG_H
#define LEVEL_CATALOG_H

struct s_entry_a
{
	long key0;
	long key1;
	char name[0x100];
};

s_entry_a *level_find_campaign_scenario(long key0, long key1);
s_entry_a *level_find_campaign_by_filename(const char *name);
long level_next_campaign_map(long key0, long key1);

#endif
