// @flags /O2 /GL-
// A single character goes straight to the destination as one byte. The returned
// text stream lets the caller chain further writes.

#include "physlib_text_stream.h"

// The destination as this file sees it, a c_physlib_stream_writer.
class c_physlib_character_sink
{
public:
	virtual void destructor_slot() = 0;
	virtual void status_slot() = 0;
	virtual int write(const void *data, int size) = 0;
};

// @retail 0x2d8ef0
c_physlib_text_stream *c_physlib_text_stream::append_character(char value)
{
	((c_physlib_character_sink *)destination)->write(&value, 1);
	return this;
}
