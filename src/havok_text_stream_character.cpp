// @flags /O2 /GL-
// A single character goes straight to the destination as one byte. The returned
// text stream lets the caller chain further writes.

#include "havok_text_stream.h"

class c_havok_character_sink
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual int write(const void *data, int size) = 0;
};

// @retail 0x2d8ef0
c_havok_text_stream *c_havok_text_stream::append_character(char value)
{
	((c_havok_character_sink *)stream)->write(&value, 1);
	return this;
}
