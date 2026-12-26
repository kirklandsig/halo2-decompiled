/* The recorder keeps one copy of each timing label per source address. */

#ifndef HAVOK_TIMING_LABEL_STORE_H
#define HAVOK_TIMING_LABEL_STORE_H

#include "havok_growable_array.h"
#include "layout_checks.h"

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

/* The recorder saves the labels and timing marks for one simulation step. */
class c_havok_timing_recorder : public c_havok_timing_label_store
{
public:
	long field_18;
	long field_1c;
	char const *first_label;
	char const *second_label;

	void havok_timing_save_marks();
};

CHECK_OFFSET(c_havok_timing_recorder, first_label, 0x20);

#endif
