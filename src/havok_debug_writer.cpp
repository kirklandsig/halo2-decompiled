// @flags /O2 /GL-
// The debug stream sends physics messages to both the debugger and standard output.
#include <stdio.h>
#include "havok_reference_base.h"
#include "havok_buffered_writer.h"

extern "C" void __stdcall OutputDebugStringA(char const *text);

// @retail 0x2d7860
void __cdecl havok_stream_free_block(void *object)
{
	g_havok_block_allocator->release_block(object,
		((c_havok_reference_base *)object)->memory_size, 0x15);
}

// The original debug stream table at 0x411d3c has seven slots.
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
	virtual void seek_supported(bool *result) { *result = false; }
	virtual long seek(long, long) { return 1; }
	virtual long tell() { return -1; }
};

// @retail 0x2d7720 deleting c_havok_debug_writer

#include "havok_stream_services.h"

// Every stream ID opens a new debug writer.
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

// The output calls need a terminating zero. The writer copies only blocks that lack one.
// An embedded zero ends the visible text, but the writer still reports the full byte count.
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
