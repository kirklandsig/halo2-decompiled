// @flags /O2 /GL-
// Havok (third-party physics library): writing a string, a number or
// formatted text to the stream beneath a stream, through a buffer on the
// stack.
#include "stream_holder_2d8e70.h"
#include "string_helpers_2d8c90.h"

// the stream beneath: its slot 2 writes characters
class c_havok_text_sink : public c_havok_referenced_object
{
public:
	virtual void slot_1() {}
	virtual void write(char const *text, int length) {}
};

// Writes a string, or (null) when there is none, and returns the stream.
// @retail 0x2d8f10
c_havok_text_stream *c_havok_text_stream::havok_text_stream_write_string(char const *text)
{
	c_havok_text_sink *writer = (c_havok_text_sink *)stream;
	if (text)
	{
		writer->write(text, havok_string_get_length(text));
	}
	else
	{
		writer->write("(null)", 6);
	}
	return this;
}

// Writes a signed whole number and returns the stream.
// @retail 0x2d8f60
c_havok_text_stream *c_havok_text_stream::havok_text_stream_write_integer(int value)
{
	char buffer[0x400];
	havok_string_format_with_limit(buffer, sizeof(buffer), "%i", value);
	c_havok_text_sink *writer = (c_havok_text_sink *)stream;
	writer->write(buffer, havok_string_get_length(buffer));
	return this;
}

// Writes an unsigned whole number and returns the stream.
// @retail 0x2d8fb0
c_havok_text_stream *c_havok_text_stream::havok_text_stream_write_unsigned(unsigned int value)
{
	char buffer[0x400];
	havok_string_format_with_limit(buffer, sizeof(buffer), "%u", value);
	c_havok_text_sink *writer = (c_havok_text_sink *)stream;
	writer->write(buffer, havok_string_get_length(buffer));
	return this;
}

// Formats text of up to 1024 characters and writes it.
// @retail 0x2d9000
void c_havok_text_stream::havok_text_stream_write_formatted(char const *format, ...)
{
	char buffer[0x400];
	va_list arguments;
	va_start(arguments, format);
	havok_string_format_argument_list(buffer, sizeof(buffer), format, arguments);
	c_havok_text_sink *writer = (c_havok_text_sink *)stream;
	writer->write(buffer, havok_string_get_length(buffer));
}
