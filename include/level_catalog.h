/* LEVEL_CATALOG.H: the lookup tables of 19c1d0 */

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
