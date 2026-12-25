/* The lookup of a tag in the table of tags of the loaded map. */

#ifndef CACHE_TAG_INSTANCES_H
#define CACHE_TAG_INSTANCES_H

struct s_cache_tag_instance;

/* Returns the entry of a tag, or NULL if the index is out of range or belongs to another tag. */
s_cache_tag_instance *__fastcall cache_tag_instance_get(long tag_index);

#endif
