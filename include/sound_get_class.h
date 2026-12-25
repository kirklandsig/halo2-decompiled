/* Finds the sound class of a sound tag, the settings that all sounds of a kind share. */

#ifndef SOUND_GET_CLASS_H
#define SOUND_GET_CLASS_H

struct s_sound_class_definition;

/* Gives the sound class of a tag, or NULL if the tag is not a sound or has no class. */
s_sound_class_definition *__fastcall sound_get_class(long tag_index);

#endif
