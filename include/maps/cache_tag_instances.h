/* The lookup of a tag, a piece of game data such as a weapon or a sound, in the table of the loaded map. */

#ifndef CACHE_TAG_INSTANCES_H
#define CACHE_TAG_INSTANCES_H

#include "layout_checks.h"
#include "tag_links.h"

/* s_cache_tags_header::instances points to this table. Each entry gives the group, full index and
   data address of one tag. See s_cache_header in map_tags_and_load_progress.h to turn an address
   into a file offset. In globals.h, s_tag_instance gives the same address a type for each reader.
   For example, 'weap' in tag_groups.h selects s_weapon_definition in weapon_definition.h. */
struct s_cache_tag_instance
{
	long group_tag;
	long datum_index;
	void *address;
	long size;
};

CHECK_SIZE(s_cache_tag_instance, 0x10);
CHECK_OFFSET(s_cache_tag_instance, datum_index, 4);

/* Returns the entry of a tag in the loaded map. The low word of tag_index, read as a signed number, is the slot.
   Returns null if the slot is out of range or its entry has another full index. */
s_cache_tag_instance *__fastcall cache_tag_instance_get(long tag_index);

#endif
