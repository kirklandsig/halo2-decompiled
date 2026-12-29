/* The physics library keeps the length and reference count just before the text of a shared string. */

#ifndef PHYSLIB_STRING_BLOCK_H
#define PHYSLIB_STRING_BLOCK_H

/* The first part of the header. s_physlib_shared_string_header (physlib_shared_arrays.cpp) adds the reference count
   after it. */
class c_physlib_string_block
{
public:
	long unknown_header_word;
	long length; // Bytes of text before the terminating zero.

	/* Frees the header, text and terminator together. The destructor of s_physlib_text_record
	   (physlib_shared_arrays.cpp) calls this when decrementing the reference count takes it below zero.
	   Zero still means one live reference. */
	void release();
};

#endif
