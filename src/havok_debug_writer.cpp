// @flags /O2 /GL-
// The debug stream sends physics messages to both the debugger and standard output.
// havok_stream_free_block also releases storage if another physics stream fails during construction.
#include <stdio.h>
#include "havok_reference_base.h"
#include "havok_buffered_writer.h"

extern "C" void __stdcall OutputDebugStringA(char const *text);

// Frees the stream's memory block if construction fails.
// @retail 0x2d7860
void __cdecl havok_stream_free_block(void *object)
{
	g_havok_block_allocator->release_block(object,
		((c_havok_reference_base *)object)->size_and_flags, k_havok_stream_memory_class);
}

// The debug writer sends each write straight to both outputs, so flushing does nothing.
// It has no seek position. A seek returns 1 for failure and tell returns -1.
// The original's virtual table for this class is at 0x411d3c. Its seven slots have the order of c_havok_stream_writer.
class c_havok_debug_writer : public c_havok_reference_base
{
public:
	static void *operator new(unsigned int size)
	{
		c_havok_debug_writer *object = (c_havok_debug_writer *)g_havok_block_allocator->allocate_block(
			size, k_havok_stream_memory_class);
		object->size_and_flags = (unsigned short)size;
		return object;
	}
	static void operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object,
			((c_havok_debug_writer *)object)->size_and_flags, k_havok_stream_memory_class);
	}
	virtual s_havok_stream_status status() { return true; }
	virtual int write(void const *bytes, int count);
	virtual void flush() {}
	virtual void seek_supported(bool *result) { *result = false; }
	virtual long seek(long, long) { return 1; }
	virtual long tell() { return -1; }
};

// @retail 0x2d7720 deleting c_havok_debug_writer

#include "havok_stream_services.h"

// Returns a new debug writer. The factory ignores the stream ID.
// @retail 0x2d76f0
c_havok_debug_writer *c_havok_file_stream_factory::open(long stream_id)
{
	return new c_havok_debug_writer;
}

// A temporary copy of the text on the heap. The destructor frees it unless the top bit of the capacity marks it
// as borrowed.
struct s_havok_debug_text_buffer
{
	char *data;
	long capacity_and_flags;
	s_havok_debug_text_buffer(long size) : capacity_and_flags(size)
	{
		data = (char *)g_havok_block_allocator->allocate_block(size, k_havok_array_block_tag);
	}
	~s_havok_debug_text_buffer()
	{
		if ((capacity_and_flags & k_havok_array_unowned_flag) == 0)
			g_havok_block_allocator->release_block(data, capacity_and_flags & k_havok_array_capacity_mask, k_havok_array_block_tag);
	}
};

// Sends text to the debugger and standard output and returns the full byte count.
// The output calls need a terminating zero. The writer copies only blocks that lack one.
// An embedded zero ends the visible text, but the writer still reports the full byte count.
// @retail 0x2d7c00
int c_havok_debug_writer::write(void const *bytes, int count)
{
	if (count)
	{
		char const *text = (char const *)bytes;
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
