/* Several object sounds can play the same tag. */

#ifndef LOOPING_SOUND_TAG_LOOKUP_H
#define LOOPING_SOUND_TAG_LOOKUP_H

/* Return the first marked instance in pool order, or NONE if the tag has no active instance. */
long __stdcall looping_sound_find_by_tag(long tag_index);

#endif
