/* The lookup of a tag in the table of tags of the loaded map. */

#ifndef CACHE_TAG_INSTANCES_H
#define CACHE_TAG_INSTANCES_H

struct s_cache_tag_instance;

/* Uses the signed low word as a slot in the loaded map. Returns null for an out-of-range slot
   or if the stored tag index differs from the full index supplied. */
s_cache_tag_instance *__fastcall cache_tag_instance_get(long tag_index);

#endif
