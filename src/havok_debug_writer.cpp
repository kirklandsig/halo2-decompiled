// @flags /O2 /GL-
#include <stdio.h>
#include "reference_base_318970.h"
#include "buffered_writer_2d9e40.h"

extern "C" void __stdcall OutputDebugStringA(char const *text);

// @retail 0x2d7860
void __cdecl release_stream_storage_2d7860(void *object)
{
	g_havok_block_allocator->release_block(object,
		((c_havok_reference_base *)object)->memory_size, 0x15);
}

// Seven slots observed in the debug stream's retail table at 0x411d3c.
class c_havok_debug_writer : public c_havok_reference_base
{
public:
	static void *operator new(unsigned int size)
	{
		c_havok_debug_writer *object = (c_havok_debug_writer *)g_havok_block_allocator->allocate_block(size, 0x15);
		object->memory_size = (unsigned short)size;
		return object;
	}
	static void operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object,
			((c_havok_debug_writer *)object)->memory_size, 0x15);
	}
	virtual s_havok_stream_status status() { return true; }
	virtual int write(void const *data, int count);
	virtual void flush() {}
	virtual void query(bool *result) { *result = false; }
	virtual long seek(long, long) { return 1; }
	virtual long tell() { return -1; }
};

// @retail 0x2d7720 deleting c_havok_debug_writer

#include "service_streams_2d8780.h"

// @retail 0x2d76f0
c_havok_debug_writer *c_havok_file_stream_factory::open(long stream_id)
{
	return new c_havok_debug_writer;
}

struct s_havok_debug_text_buffer
{
	char *data;
	long capacity_and_flags;
	s_havok_debug_text_buffer(long size) : capacity_and_flags(size)
	{
		data = (char *)g_havok_block_allocator->allocate_block(size, 0x12);
	}
	~s_havok_debug_text_buffer()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
			g_havok_block_allocator->release_block(data, capacity_and_flags & 0x7fffffff, 0x12);
	}
};

// @retail 0x2d7c00
int c_havok_debug_writer::write(void const *data, int count)
{
	if (count)
	{
		char const *text = (char const *)data;
		if (text[count - 1] == 0)
		{
			OutputDebugStringA(text);
			printf("%s", text);
		}
		else
		{
			s_havok_debug_text_buffer buffer(count + 1);
			for (int i = 0; i < count; ++i)
				buffer.data[i] = text[i];
			buffer.data[count] = 0;
			OutputDebugStringA(buffer.data);
			printf("%s", buffer.data);
		}
	}
	return count;
}
