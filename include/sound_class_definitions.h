/* The sound classes, which hold the settings that all sounds of a kind share, such as distances and gains.
   They are in a tag of their own, which the globals tag (g_globals_tag) names. */
#ifndef SOUND_CLASS_DEFINITIONS_H
#define SOUND_CLASS_DEFINITIONS_H

#include "base_definitions.h"
#include "globals.h"

/* the sound classes tag */
struct s_sound_tag_data
{
	byte unknown00[4];
	byte *class_definitions;
};

/* a sound class; the files that use one cast it to a view with the fields that they need */
struct s_unknown_5c
{
	byte unknown00[0x5c];
};

/* the lookup of sound_class_by_index, for functions that have it inlined */
static inline s_unknown_5c *sound_class_definition_get(short index)
{
	s_tag_header *header = g_globals_tag->header ? g_globals_tag->header_alt : NULL;
	s_sound_tag_data *table = g_tag_instances[header->datum_index & 0xffff].sound;

	return (s_unknown_5c *)table->class_definitions + index;
}

s_unknown_5c *sound_class_by_index(short index);

#endif
