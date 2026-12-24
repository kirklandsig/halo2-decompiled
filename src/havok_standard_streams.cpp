// @flags /O2 /GL- /GX
#include "sized_reference_a9ef0.h"
#include "stream_holder_2d8e70.h"

bool __cdecl havok_object_is_cache_resident(long value);
extern c_sized_reference_base *g_havok_stream_factory;

#include "service_streams_2d8780.h"

static void release_stream_reference(c_havok_referenced_object *stream)
{
	--stream->reference_count;
	if (stream->reference_count == 0)
	{
		if (havok_object_is_cache_resident((long)stream))
			stream->reference_count = 1;
		else
			delete stream;
	}
}

// The holders acquire references, then the factory's original references
// are released. Stream ids one and two select the two standard outputs.
// @retail 0x2d7570
c_havok_standard_streams::c_havok_standard_streams()
	: first(((c_havok_standard_stream_factory *)g_havok_stream_factory)->open(1)),
	  second(((c_havok_standard_stream_factory *)g_havok_stream_factory)->open(2))
{
	release_stream_reference(first.stream);
	release_stream_reference(second.stream);
}
// @retail 0x2d7650
c_havok_text_stream *c_havok_standard_streams::first_stream()
{
	return &first;
}
// @retail 0x2d7660
c_havok_text_stream *c_havok_standard_streams::second_stream()
{
	return &second;
}
// @retail 0x2d7670 deleting c_havok_standard_streams
// @retail 0x2d76a0 destructor c_havok_standard_streams
