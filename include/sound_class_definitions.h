/* SOUND_CLASS_DEFINITIONS.H: the sound classes tag (0x5c bytes per class), found
   through the tag header globals (g_4e034c). sound_class_by_index
   (src/sound_driver_voices_and_fades.cpp) is the out-of-line lookup; the gain bounds
   (src/sound_definition_bounds.cpp) inline the same lookup. */
#ifndef SOUND_CLASS_DEFINITIONS_H
#define SOUND_CLASS_DEFINITIONS_H

#include "base_definitions.h"
#include "globals.h"

struct s_sound_tag_data
{
	byte unknown00[4];
	byte *unknown4;
};

struct s_unknown_5c
{
	byte unknown00[0x5c];
};

static inline s_unknown_5c *sound_class_definition_get(short index)
{
	s_tag_header *header = g_4e034c->header ? g_4e034c->header_alt : NULL;
	s_sound_tag_data *table = g_4e3b44[header->datum_index & 0xffff].sound;

	return (s_unknown_5c *)table->unknown4 + index;
}

s_unknown_5c *sound_class_by_index(short index);

#endif
