#ifndef SERVICE_STREAMS_2D8780_H
#define SERVICE_STREAMS_2D8780_H
#include "reference_base_318970.h"
#include "sized_reference_a9ef0.h"
#include "stream_holder_2d8e70.h"

void function_175f40();

class class_2da270 : public reference_base_318970
{
public:
	REFERENCED_NEW_2D88A0(0x13)
	virtual void initialize() { function_175f40(); }
};
class debug_writer_2d7c00;
class stream_writer_2d9e40;

// The stateless factory has three operations after its deleting destructor.
class debug_stream_factory_2d76f0 : public reference_base_318970
{
public:
	REFERENCED_NEW_2D88A0(0x13)
	virtual debug_writer_2d7c00 *open(long stream_id);
	virtual c_sized_reference_a9ef0 *open_reader(char const *name);
	virtual stream_writer_2d9e40 *open_writer(char const *name);
};

// Existing prefix view used by the stream-pair constructor.
class standard_stream_factory_2d7570 : public c_sized_reference_a9ef0
{
public:
	virtual referenced_2d88a0 *open(long stream_id) = 0;
};
void __cdecl function_2d7100(void *object);

// Retail table 0x411d20: deleting destructor and the two stream accessors.
class c_stream_pair_2d7650 : public c_sized_reference_a9ef0
{
public:
	static void __cdecl operator delete(void *object)
	{
		g_memory_2d88a0->release_block(object,
			((c_stream_pair_2d7650 *)object)->memory_size, 0x13);
	}
	enum allocation_category { block_category = 0x13 };
	static void *operator new(unsigned int size, allocation_category category = block_category)
		REFERENCED_ALLOCATION_BODY(category)
	static void __cdecl operator delete(void *block, allocation_category)
	{
		function_2d7100(block);
	}
	c_stream_pair_2d7650();
	virtual stream_holder_2d8e70 *first_stream();
	virtual stream_holder_2d8e70 *second_stream();
	stream_holder_2d8e70 first;
	stream_holder_2d8e70 second;
};
#endif
