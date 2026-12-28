// @flags /O2 /GL-
// Havok sends strings directly to the destination stream. Numbers and formatted
// text pass through a 1024-byte stack buffer first.

#include "havok_text_stream.h"
#include "havok_string_operations.h"

enum { k_havok_text_format_bytes = 0x400 };

// The writer's write method in slot 2 returns the number of bytes accepted.
// This view discards it, so a short write ends the operation without a retry.
class c_havok_text_sink : public c_havok_referenced_object
{
public:
	virtual void status() {}
	virtual void write(char const *text, int length) {}
};

// Writes the string and returns the stream for chaining. A null pointer produces the six characters "(null)".
// @retail 0x2d8f10
c_havok_text_stream *c_havok_text_stream::havok_text_stream_write_string(char const *text)
{
	c_havok_text_sink *writer = (c_havok_text_sink *)destination;
	if (text)
	{
		writer->write(text, havok_string_get_length(text));
	}
	else
	{
		writer->write("(null)", (int)sizeof("(null)") - 1);
	}
	return this;
}

// @retail 0x2d8f60
c_havok_text_stream *c_havok_text_stream::havok_text_stream_write_integer(int value)
{
	char buffer[k_havok_text_format_bytes];
	havok_string_format_with_limit(buffer, sizeof(buffer), "%i", value);
	c_havok_text_sink *writer = (c_havok_text_sink *)destination;
	writer->write(buffer, havok_string_get_length(buffer));
	return this;
}

// @retail 0x2d8fb0
c_havok_text_stream *c_havok_text_stream::havok_text_stream_write_unsigned(unsigned int value)
{
	char buffer[k_havok_text_format_bytes];
	havok_string_format_with_limit(buffer, sizeof(buffer), "%u", value);
	c_havok_text_sink *writer = (c_havok_text_sink *)destination;
	writer->write(buffer, havok_string_get_length(buffer));
	return this;
}

// Writes the formatted text. The length scan assumes the formatted text and its terminator fit in the buffer.
// @retail 0x2d9000
void c_havok_text_stream::havok_text_stream_write_formatted(char const *format, ...)
{
	char buffer[k_havok_text_format_bytes];
	va_list arguments;
	va_start(arguments, format);
	havok_string_format_argument_list(buffer, sizeof(buffer), format, arguments);
	c_havok_text_sink *writer = (c_havok_text_sink *)destination;
	writer->write(buffer, havok_string_get_length(buffer));
}
