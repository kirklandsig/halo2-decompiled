/* The label store keeps one copy of each timing label per source address.
   The recorder appends the timing marks for a simulation step to the same byte array.
   The saved marks still refer to the original label addresses. */

#ifndef PHYSLIB_TIMING_LABEL_STORE_H
#define PHYSLIB_TIMING_LABEL_STORE_H

#include "physlib_growable_array.h"
#include "layout_checks.h"

/* Both fields hold the original address. The duplicate check compares key. */
struct s_physlib_kept_label
{
	char const *text;
	char const *key;
};

PHYSLIB_GROWABLE_ARRAY(s_physlib_labels, s_physlib_kept_label);
PHYSLIB_GROWABLE_ARRAY(s_physlib_bytes, char);

class c_physlib_timing_label_store
{
public:
	s_physlib_labels names;
	s_physlib_bytes bytes;

	/* Keeps a copy of the label if its address is new. A zero length includes the first
	   string through its terminating null. An explicit length can cover two adjacent strings.
	   The source must be readable through the length rounded up to a multiple of four bytes. */
	void physlib_timing_keep_label(char const *text, unsigned int length);
};

/* The recorder saves the labels and timing marks for one simulation step.
   It copies first_header_data_word and second_header_data_word unchanged into each block header.
   The save routine does not interpret either word. The header also holds the addresses of first_label
   and second_label. The save keeps a copy of both labels in the store. */
class c_physlib_timing_recorder : public c_physlib_timing_label_store
{
public:
	long first_header_data_word;
	long second_header_data_word;
	char const *first_label;
	char const *second_label;

	/* Copies new labels, then appends all marks in the timing buffer as one block.
	   An unknown tag, less than 1 KiB free in bytes or too little room for the whole block stops the save.
	   The store keeps any labels already copied. */
	void physlib_timing_save_marks();
};

CHECK_OFFSET(c_physlib_timing_recorder, first_label, 0x20);

#endif
