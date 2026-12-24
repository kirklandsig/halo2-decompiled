#ifndef HAVOK_TEXT_STREAM_H
#define HAVOK_TEXT_STREAM_H
// Havok (third-party physics library): a stream over another stream, holding
// a reference to the stream beneath it. Its constructor preserves the allocation header.
#include "havok_sized_reference.h"

// The stream destructor at 0x2d8e70 restores the sized reference table, 0x452c30.
class c_havok_text_stream_base : public c_sized_reference_base
{
public:
	c_havok_text_stream_base() : c_sized_reference_base(c_havok_referenced_object::preserve_reference()) {}
};

// a yes-or-no argument passed as an object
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

class c_havok_text_stream : public c_havok_text_stream_base
{
public:
	REFERENCED_NEW_2D88A0(0x15)

	c_havok_referenced_object *stream;

	c_havok_text_stream(c_havok_referenced_object *object);
	c_havok_text_stream(char *buffer, long size, s_havok_boolean_flag zero);
	c_havok_text_stream *append_character(char value);
	// write a string, or "(null)" for none, or a number, signed (havok_text_stream_write_integer) or
	// not (havok_text_stream_write_unsigned); each gives back the stream (a pointer, not a reference,
	// as the build's stand-ins cannot keep a reference)
	c_havok_text_stream *havok_text_stream_write_string(char const *text);
	c_havok_text_stream *havok_text_stream_write_integer(int value);
	c_havok_text_stream *havok_text_stream_write_unsigned(unsigned int value);
	// writes formatted text
	void havok_text_stream_write_formatted(char const *format, ...);
	~c_havok_text_stream();
};

#endif
