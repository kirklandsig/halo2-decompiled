// @flags /O2 /GL- /GX
// The physics library opens two standard text outputs. The file stream factory sends both to debug writers.
#include "physlib_sized_reference.h"
#include "physlib_text_stream.h"

#include "physlib_stream_services.h"
#include "physlib_reference.h"
#include "physlib_service_replacement.h"

// Releases one reference and deletes the stream at zero. A stream in the loaded map's tag memory
// keeps one reference instead.
static void release_stream_reference(c_physlib_referenced_object *stream)
{
	--stream->reference_count;
	if (stream->reference_count == 0)
	{
		if (physlib_object_is_cache_resident((long)stream))
			stream->reference_count = 1;
		else
			delete stream;
	}
}

enum
{
	k_physlib_first_standard_stream = 1,
	k_physlib_second_standard_stream = 2
};

// Opens both standard outputs. The file factory ignores the IDs and creates two debug writers.
// Each text stream takes its own reference before the constructor releases the factory's reference.
// @retail 0x2d7570
c_physlib_standard_streams::c_physlib_standard_streams()
	: first(((c_physlib_standard_stream_factory *)g_physlib_stream_factory)->open(k_physlib_first_standard_stream)),
	  second(((c_physlib_standard_stream_factory *)g_physlib_stream_factory)->open(k_physlib_second_standard_stream))
{
	release_stream_reference(first.destination);
	release_stream_reference(second.destination);
}

// @retail 0x2d7650
c_physlib_text_stream *c_physlib_standard_streams::first_stream()
{
	return &first;
}

// @retail 0x2d7660
c_physlib_text_stream *c_physlib_standard_streams::second_stream()
{
	return &second;
}

// @retail 0x2d7670 deleting c_physlib_standard_streams
// @retail 0x2d76a0 destructor c_physlib_standard_streams
