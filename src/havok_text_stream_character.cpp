// @flags /O2 /GL-
// Havok (third-party physics library): writing one character to a stream.
#include "stream_holder_2d8e70.h"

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
