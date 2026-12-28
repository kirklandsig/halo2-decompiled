/* Havok keeps the length and reference count just before the text of a shared string. */

#ifndef HAVOK_STRING_BLOCK_H
#define HAVOK_STRING_BLOCK_H

/* The first part of the header. s_havok_shared_string_header (havok_shared_arrays.cpp) adds the reference count
   after it. */
class c_havok_string_block
{
public:
	long unknown_header_word;
	long length; // Bytes of text before the terminating zero.

	/* Frees the header, text and terminator together. The destructor of s_havok_text_record
	   (havok_shared_arrays.cpp) calls this when decrementing the reference count takes it below zero.
	   Zero still means one live reference. */
	void release();
};

#endif
