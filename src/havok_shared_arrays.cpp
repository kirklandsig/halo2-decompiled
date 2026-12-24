// @flags /O2 /GL- /GX
#include "reference_counted_2d88a0.h"
#include "string_block_2d8e50.h"

struct s_havok_pointer_array
{
	void **data;
	long size;
	unsigned long capacity_and_flags;
	s_havok_pointer_array() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_pointer_array()
	{
		if ((capacity_and_flags & 0x80000000) == 0)
			g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(void *), 0x12);
	}
};
class c_havok_pointer_array_service : public c_havok_referenced_object
{
public:
	REFERENCED_NEW_2D88A0(0x0c)
	s_havok_pointer_array values;
	virtual ~c_havok_pointer_array_service();
};
struct s_havok_shared_string_header : c_havok_string_block
{
	long references;
};
struct s_havok_text_record
{
	char *text;
	long unknown4, unknown8;
	~s_havok_text_record()
	{
		s_havok_shared_string_header *block = (s_havok_shared_string_header *)(text - 0xc);
		if (--block->references < 0)
			block->release();
	}
};
struct s_havok_text_record_buffer
{
	s_havok_text_record *data;
	long size;
	unsigned long capacity_and_flags;
	s_havok_text_record_buffer() : data(0), size(0), capacity_and_flags(0x80000000) {}
	~s_havok_text_record_buffer();
};
struct s_havok_text_record_list : s_havok_text_record_buffer
{
	// Retail expands the owning-array cleanup into its owner's implicit
	// destructor; the buffer base also supplies the unwind cleanup entry.
	__forceinline ~s_havok_text_record_list()
	{
		for (long i = 0; i < size; ++i)
			data[i].~s_havok_text_record();
	}
};
class c_havok_text_record_service : public c_havok_referenced_object
{
public:
	REFERENCED_NEW_2D88A0(0x13)
	long unknown8;
	s_havok_text_record_list records;
	c_havok_text_record_service() : unknown8(0) {}
};

#include <stddef.h>

typedef char pointer_storage_size[sizeof(c_havok_pointer_array_service) == 0x14 ? 1 : -1];
typedef char record_storage_size[sizeof(c_havok_text_record_service) == 0x18 ? 1 : -1];
typedef char text_record_size[sizeof(s_havok_text_record) == 0xc ? 1 : -1];
typedef char record_buffer_offset[offsetof(c_havok_text_record_service, records) == 0xc ? 1 : -1];

// Owns the pointer array for a reference-counted service.
// @retail 0x372680
c_havok_pointer_array_service::~c_havok_pointer_array_service() {}
// Tracks the capacity and ownership of the text record array and frees its storage if owned.
// @retail 0x372730 deleting c_havok_pointer_array_service

// Tracks the capacity and ownership of the text record array and frees its storage if owned.
// @retail 0x372760
inline s_havok_text_record_buffer::~s_havok_text_record_buffer()
{
	if ((capacity_and_flags & 0x80000000) == 0)
		g_havok_block_allocator->release_block(data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_text_record), 0x12);
}
// Creates the registered service with an empty pointer array.
// @retail 0x372800 destructor c_havok_text_record_service
// @retail 0x3727d0 deleting c_havok_text_record_service

// Creates the registered service with an empty pointer array.
// @retail 0x3726f0
c_havok_pointer_array_service *__cdecl havok_pointer_array_service_create()
{
	return new c_havok_pointer_array_service;
}
// Creates the registered service with an empty list of text records.
// @retail 0x372790
c_havok_text_record_service *__cdecl havok_text_record_service_create()
{
	return new c_havok_text_record_service;
}
