// @flags /O2 /GL- /GX
// Havok opens two standard text outputs. The file stream factory sends both to debug writers.
#include "havok_sized_reference.h"
#include "havok_text_stream.h"

#include "havok_stream_services.h"
#include "havok_reference.h"
#include "havok_service_replacement.h"

// Releases one reference and deletes the stream at zero unless it belongs to the cache.
// Streams in the cache keep one reference when the last user releases them.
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

enum
{
	k_havok_first_standard_stream = 1,
	k_havok_second_standard_stream = 2
};

// Opens both standard outputs. The file factory ignores the IDs and creates two debug writers.
// Each text stream takes its own reference before the constructor releases the factory's reference.
// @retail 0x2d7570
c_havok_standard_streams::c_havok_standard_streams()
	: first(((c_havok_standard_stream_factory *)g_havok_stream_factory)->open(k_havok_first_standard_stream)),
	  second(((c_havok_standard_stream_factory *)g_havok_stream_factory)->open(k_havok_second_standard_stream))
{
	release_stream_reference(first.destination);
	release_stream_reference(second.destination);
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
