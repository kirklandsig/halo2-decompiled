/* Havok clears all eight fields of a type description. */

#ifndef HAVOK_TYPE_DESCRIPTION_CLEAR_H
#define HAVOK_TYPE_DESCRIPTION_CLEAR_H

struct s_havok_type_description_words;

/* Sets all eight fields of the type description to zero. A null pointer has no effect. */
void __cdecl havok_type_description_construct(s_havok_type_description_words *block);

#endif
