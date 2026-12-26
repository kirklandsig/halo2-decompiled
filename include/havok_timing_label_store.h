/* The recorder keeps one copy of each timing label per source address. */

#ifndef HAVOK_TIMING_LABEL_STORE_H
#define HAVOK_TIMING_LABEL_STORE_H

#include "havok_growable_array.h"

/* Both fields hold the original address. The duplicate check compares key. */
struct s_havok_kept_label
{
	char const *text;
	char const *key;
};

HAVOK_GROWABLE_ARRAY(s_havok_labels, s_havok_kept_label);
HAVOK_GROWABLE_ARRAY(s_havok_bytes, char);

class c_havok_timing_label_store
{
public:
	s_havok_labels names;
	s_havok_bytes bytes;

	void havok_timing_keep_label(char const *text, unsigned int length);
};

#endif
