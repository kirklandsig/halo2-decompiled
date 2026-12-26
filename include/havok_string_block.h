/* Havok keeps the length and reference count just before the text of a shared string. */

#ifndef HAVOK_STRING_BLOCK_H
#define HAVOK_STRING_BLOCK_H

/* The text record adds the reference count after this part of the header. */
class c_havok_string_block
{
public:
	long unknown_header_word;
	long length; // Bytes of text before the terminating zero.

	/* Frees the header, text and terminator together. The text record calls this when decrementing
	   the reference count takes it below zero. Zero still means one live reference. */
	void release();
};

#endif
