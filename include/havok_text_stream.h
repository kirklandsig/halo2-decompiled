/* A Havok text stream turns text and numbers into bytes for its destination. It holds a reference to the
   destination, which can be an existing writer or a new one over a buffer supplied by the caller. */

#ifndef HAVOK_TEXT_STREAM_H
#define HAVOK_TEXT_STREAM_H

#include "havok_sized_reference.h"

/* Marks the memory of text streams for the physics allocator. */
enum { k_havok_stream_allocation_tag = 0x15 };

/* Embedded text streams keep the allocation size and reference count supplied by their owner. */
class c_havok_text_stream_base : public c_sized_reference_base
{
public:
	c_havok_text_stream_base() : c_sized_reference_base(c_havok_referenced_object::preserve_reference()) {}
};

/* Startup and stream constructors pass a single yes or no option by value. */
struct s_havok_boolean_flag
{
	bool value;

	s_havok_boolean_flag(bool value_)
	{
		value = value_;
	}

	s_havok_boolean_flag(s_havok_boolean_flag const &other)
	{
		value = other.value;
	}
};

/* Writes text and numbers to a destination stream. The text stream releases its destination on destruction.
   A destination stored in the loaded map's tag data keeps one reference. */
class c_havok_text_stream : public c_havok_text_stream_base
{
public:
	HAVOK_REFERENCED_NEW(k_havok_stream_allocation_tag)

	c_havok_referenced_object *destination; // The writer that receives the text.

	/* Takes a reference to an existing writer. */
	c_havok_text_stream(c_havok_referenced_object *object);
	/* Creates a text stream that writes into the caller's buffer.
	   If zero is set, clears all size bytes and reserves the last for a terminating zero.
	   Leave at least one writable byte. A nonempty write loops forever with zero writable bytes. */
	c_havok_text_stream(char *buffer, long size, s_havok_boolean_flag zero);

	/* Sends one byte and returns this stream. This and the writes below do not check how many bytes the
	   destination took. */
	c_havok_text_stream *append_character(char value);
	/* String and integer writes return this stream for chaining. A null string prints as "(null)". */
	c_havok_text_stream *havok_text_stream_write_string(char const *text);
	c_havok_text_stream *havok_text_stream_write_integer(int value);
	c_havok_text_stream *havok_text_stream_write_unsigned(unsigned int value);
	/* Formats the arguments and writes the resulting text to the destination.
	   The formatted text and its terminator must fit in 1024 bytes. */
	void havok_text_stream_write_formatted(char const *format, ...);
	/* Releases the reference to the destination. */
	~c_havok_text_stream();
};

#endif
