#ifndef TAG_DATA_H
#define TAG_DATA_H

#include "base_definitions.h"
#include "layout_checks.h"

/* A block of bytes in a loaded tag, such as a curve for a particle or a HUD widget. */
struct s_tag_data
{
	long size; /* Bytes at address. */
	byte *address;
};

CHECK_SIZE(s_tag_data, 8);

#endif
