#ifndef SERVICE_STREAMS_2D8780_H
#define SERVICE_STREAMS_2D8780_H
#include "reference_base_318970.h"
#include "sized_reference_a9ef0.h"
#include "stream_holder_2d8e70.h"

void callback_empty();

class c_havok_startup_hook : public c_havok_reference_base
{
public:
	REFERENCED_NEW_2D88A0(0x13)
	virtual void initialize() { callback_empty(); }
};
class c_havok_debug_writer;
class c_havok_stream_writer;

// The stateless factory has three operations after its deleting destructor.
class c_havok_file_stream_factory : public c_havok_reference_base
{
public:
	REFERENCED_NEW_2D88A0(0x13)
	virtual c_havok_debug_writer *open(long stream_id);
	virtual c_sized_reference_base *open_reader(char const *name);
	virtual c_havok_stream_writer *open_writer(char const *name);
};

// Existing prefix view used by the stream-pair constructor.
class c_havok_standard_stream_factory : public c_sized_reference_base
{
public:
	virtual c_havok_referenced_object *open(long stream_id) = 0;
};
void __cdecl havok_service_free(void *object);

// Retail table 0x411d20: deleting destructor and the two stream accessors.
class c_havok_standard_streams : public c_sized_reference_base
{
public:
	static void __cdecl operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object,
			((c_havok_standard_streams *)object)->memory_size, 0x13);
	}
	enum allocation_category { block_category = 0x13 };
	static void *operator new(unsigned int size, allocation_category category = block_category)
		REFERENCED_ALLOCATION_BODY(category)
	static void __cdecl operator delete(void *block, allocation_category)
	{
		havok_service_free(block);
	}
	c_havok_standard_streams();
	virtual c_havok_text_stream *first_stream();
	virtual c_havok_text_stream *second_stream();
	c_havok_text_stream first;
	c_havok_text_stream second;
};
#endif
