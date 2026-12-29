/* Describes a block of raw bytes within a tag. For the tag itself see cache_tag_instances.h
   and the definition for its group, such as s_weapon_definition in weapon_definition.h. */

#ifndef TAG_DATA_H
#define TAG_DATA_H

#include "base_definitions.h"
#include "layout_checks.h"

/* A block of bytes in a loaded tag, such as a curve for a particle or a HUD widget.
   Curves use s_function_data in tag_function_data.h to read the header at address. */
struct s_tag_data
{
	long size; /* Bytes at address. */
	byte *address;
};

CHECK_SIZE(s_tag_data, 8);

#endif
