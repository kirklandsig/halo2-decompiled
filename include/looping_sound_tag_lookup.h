/* Several object sounds can play the same tag. */

#ifndef LOOPING_SOUND_TAG_LOOKUP_H
#define LOOPING_SOUND_TAG_LOOKUP_H

#include "base_definitions.h"
#include "layout_checks.h"

// A slot of g_object_looping_sounds. Scripts address the marked slot by its tag.
struct s_looping_sound_datum
{
	short salt;
	byte playback_state;
	byte type;                      /* e_object_looping_sound_type */
	union
	{
		word flags;
		struct
		{
			word uses_explicit_control : 1;
			word is_stop_requested : 1;
			word uses_timed_fade : 1;
			word uses_fast_fade : 1;
			word plays_alternate : 1;
			word is_active_for_tag : 1;
			word : 10;
		};
	};
	byte unknown06[6];
	long tag_index;
	byte unknown10[8];
};
CHECK_SIZE(s_looping_sound_datum, 0x18);
CHECK_OFFSET(s_looping_sound_datum, flags, 4);
CHECK_OFFSET(s_looping_sound_datum, tag_index, 0xc);

/* Return the first marked instance in pool order, or NONE if the tag has no active instance. */
long __stdcall looping_sound_find_by_tag(long tag_index);

#endif
