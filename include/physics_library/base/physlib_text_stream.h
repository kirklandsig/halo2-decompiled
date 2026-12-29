/* A text stream turns text and numbers into bytes for its destination. It holds a reference to the destination, which
   can be an existing writer or a new one over a buffer supplied by the caller. */

#ifndef PHYSLIB_TEXT_STREAM_H
#define PHYSLIB_TEXT_STREAM_H

#include "physlib_sized_reference.h"

/* Marks the memory of text streams for the physics allocator. */
enum { k_physlib_stream_allocation_tag = 0x15 };

/* The constructor leaves the block size and reference count untouched.
   For a stream allocated with new, operator new stores the block size. */
class c_physlib_text_stream_base : public c_sized_reference_base
{
public:
	c_physlib_text_stream_base() : c_sized_reference_base(c_physlib_referenced_object::preserve_reference()) {}
};

/* A boolean passed by value to the buffer constructor. The default error handler takes and
   returns values of this type. Library startup tests one to see if it has already run. */
struct s_physlib_boolean_flag
{
	bool value;

	s_physlib_boolean_flag(bool value_)
	{
		value = value_;
	}

	s_physlib_boolean_flag(s_physlib_boolean_flag const &other)
	{
		value = other.value;
	}
};

/* Writes text and numbers to a destination stream. The text stream releases its destination on destruction.
   A destination stored in the loaded map's tag data keeps one reference. */
class c_physlib_text_stream : public c_physlib_text_stream_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_stream_allocation_tag)

	c_physlib_referenced_object *destination; // The writer that receives the text.

	/* Takes a reference to an existing writer. */
	c_physlib_text_stream(c_physlib_referenced_object *object);
	/* Creates a text stream that writes into the caller's buffer.
	   If zero is set, clears all size bytes and reserves the last for a terminating zero.
	   Leave at least one writable byte. A nonempty write loops forever with zero writable bytes. */
	c_physlib_text_stream(char *buffer, long size, s_physlib_boolean_flag zero);

	/* Sends one byte and returns this stream. This and the writes below do not check how many bytes the
	   destination took. */
	c_physlib_text_stream *append_character(char value);
	/* String and integer writes return this stream for chaining. A null string prints as "(null)". */
	c_physlib_text_stream *physlib_text_stream_write_string(char const *text);
	c_physlib_text_stream *physlib_text_stream_write_integer(int value);
	c_physlib_text_stream *physlib_text_stream_write_unsigned(unsigned int value);
	/* Formats the arguments and writes the resulting text to the destination.
	   The formatted text and its terminator must fit in 1024 bytes. */
	void physlib_text_stream_write_formatted(char const *format, ...);
	/* Releases the reference to the destination. */
	~c_physlib_text_stream();
};

#endif
