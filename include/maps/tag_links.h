/* The two links that a tag, a named block of game data stored in the map, can hold. s_tag_reference refers to
   another tag. s_tag_array leads to a variable number of elements. Both links take eight bytes. */

#ifndef TAG_LINKS_H
#define TAG_LINKS_H

#include "base_definitions.h"
#include "layout_checks.h"

/* The low word of a tag index selects its slot in the map. */
#define k_tag_index_mask 0xffff

/* A reference identifies a tag by group code and tag index. */
struct s_tag_reference
{
	dword group_tag; // Four-character code from e_tag_code.
	long tag_index; // NONE for an empty reference.
};

/* In a loaded map the block points to its first element. The enclosing tag determines the element type.
   For a nonempty array in the two tag blocks, translate the 32-bit address as shown at s_cache_header
   in map_tags_and_load_progress.h. Streamed geometry has its own fixups in geometry_fixups.h. */
struct s_tag_array
{
	long count;
	void *address;
};

CHECK_SIZE(s_tag_reference, 0x8);
CHECK_OFFSET(s_tag_reference, tag_index, 0x4);
CHECK_SIZE(s_tag_array, 0x8);

#endif
