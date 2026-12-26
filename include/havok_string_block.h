/* Havok keeps the length and reference count just before the text of a shared string. */

#ifndef HAVOK_STRING_BLOCK_H
#define HAVOK_STRING_BLOCK_H

/* The text record adds the reference count after this part of the header. */
class c_havok_string_block
{
public:
	long field_0;
	long length; // Bytes of text before the terminating zero.

	/* The last reference frees the header, text and terminator together. */
	void release();
};

#endif
