// @flags /O2 /GL- /GX
// The physics library makes two reference-counted services at startup. One keeps a list of pointers, the
// other a list of records with shared text. Nothing in the source adds an entry to either.
// The high bit of each array's capacity marks storage the array must not free.

#include "physlib_referenced_objects.h"
#include "physlib_string_block.h"

// The allocator's tag for the service with the pointers. The other one has the tag that services share.
#define k_physlib_pointer_array_memory_class 0x0c

struct s_physlib_pointer_array
{
	void **data;
	long size;
	unsigned long capacity_and_flags;
	s_physlib_pointer_array() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}
	~s_physlib_pointer_array()
	{
		if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
			g_physlib_block_allocator->release_block(data,
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(void *), k_physlib_array_block_tag);
	}
};
class c_physlib_pointer_array_service : public c_physlib_referenced_object
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_pointer_array_memory_class)
	s_physlib_pointer_array values;
	virtual ~c_physlib_pointer_array_service();
};
// Every shared text has this header in front of its first letter.
struct s_physlib_shared_string_header : c_physlib_string_block
{
	long references;
};
struct s_physlib_text_record
{
	char *text;
	long unknown4, unknown8; // Nothing here sets or reads these two words.

	// Drops this record's reference and frees the text with the last one. The count is one less than the
	// number of references, so zero still represents one live reference.
	~s_physlib_text_record()
	{
		s_physlib_shared_string_header *block =
			(s_physlib_shared_string_header *)(text - (long)sizeof(s_physlib_shared_string_header));
		if (--block->references < 0)
			block->release();
	}
};
struct s_physlib_text_record_buffer
{
	s_physlib_text_record *data;
	long size;
	unsigned long capacity_and_flags;
	s_physlib_text_record_buffer() : data(0), size(0), capacity_and_flags(k_physlib_array_unowned_flag) {}
	~s_physlib_text_record_buffer();
};
struct s_physlib_text_record_list : s_physlib_text_record_buffer
{
	// Destroys the records. The base then frees the storage if the list owns it, even when an exception
	// ends the destruction early.
	__forceinline ~s_physlib_text_record_list()
	{
		for (long i = 0; i < size; ++i)
			data[i].~s_physlib_text_record();
	}
};
class c_physlib_text_record_service : public c_physlib_referenced_object
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_service_memory_class)
	long unknown8; // Zero from the start. Nothing here reads it.
	s_physlib_text_record_list records;
	c_physlib_text_record_service() : unknown8(0) {}
};

#include "layout_checks.h"

CHECK_SIZE(c_physlib_pointer_array_service, 0x14);
CHECK_SIZE(c_physlib_text_record_service, 0x18);
CHECK_SIZE(s_physlib_shared_string_header, 0xc);
CHECK_SIZE(s_physlib_text_record, 0xc);
CHECK_OFFSET(c_physlib_text_record_service, records, 0xc);

// Free the pointer array's storage if the array owns it. Leave the objects it points to alive.
// @retail 0x372680
c_physlib_pointer_array_service::~c_physlib_pointer_array_service() {}

// @retail 0x372730 deleting c_physlib_pointer_array_service

// Returns the storage to the allocator if the list owns it. This also happens if an exception
// stops the list from destroying all its records.
// @retail 0x372760
inline s_physlib_text_record_buffer::~s_physlib_text_record_buffer()
{
	if ((capacity_and_flags & k_physlib_array_unowned_flag) == 0)
		g_physlib_block_allocator->release_block(data,
			(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(s_physlib_text_record),
			k_physlib_array_block_tag);
}

// @retail 0x372800 destructor c_physlib_text_record_service
// @retail 0x3727d0 deleting c_physlib_text_record_service

// Makes the service with an empty list of pointers. The library's registration record calls it at startup.
// That record is not in the source, so neither this function nor the next one has a visible caller.
// @retail 0x3726f0
c_physlib_pointer_array_service *__cdecl physlib_pointer_array_service_create()
{
	return new c_physlib_pointer_array_service;
}

// Makes the service with an empty list of text records, in the same way.
// @retail 0x372790
c_physlib_text_record_service *__cdecl physlib_text_record_service_create()
{
	return new c_physlib_text_record_service;
}
