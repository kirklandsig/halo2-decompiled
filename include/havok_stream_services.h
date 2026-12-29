/* Services that Havok gets at startup: a hook that runs once, a factory that opens files, and the two standard
   text outputs. */

#ifndef HAVOK_STREAM_SERVICES_H
#define HAVOK_STREAM_SERVICES_H

#include "havok_reference_base.h"
#include "havok_sized_reference.h"
#include "havok_text_stream.h"
#include "game_subsystem_callbacks.h"

enum { k_havok_service_allocation_tag = 0x13 };

/* Startup calls the registered service once. The default hook does nothing. */
class c_havok_startup_hook : public c_havok_reference_base
{
public:
	HAVOK_REFERENCED_NEW(k_havok_service_allocation_tag)
	virtual void initialize() { callback_empty(); }
};

class c_havok_debug_writer;
class c_havok_stream_writer;

/* Frees the memory of a service whose construction fails. The object stores the block size
   that the allocator needs. */
void __cdecl havok_service_free(void *object);

/* The file factory installed at physics startup also supplies the two debug outputs. */
class c_havok_file_stream_factory : public c_havok_reference_base
{
public:
	HAVOK_REFERENCED_NEW(k_havok_service_allocation_tag)
	/* Every stream ID gets a new debug writer. */
	virtual c_havok_debug_writer *open(long stream_id);
	/* Opens a binary file and returns its c_havok_stream_reader. Adds a buffer only if the reader lacks marks,
	   which save a position to return to. Check status after opening. */
	virtual c_sized_reference_base *open_reader(char const *name);
	/* Returns a buffered writer even if opening the binary file failed. Check its status before writing. */
	virtual c_havok_stream_writer *open_writer(char const *name);
};

/* A view of the installed c_havok_file_stream_factory that exposes only the open function
   used by the two standard outputs. */
class c_havok_standard_stream_factory : public c_sized_reference_base
{
public:
	virtual c_havok_referenced_object *open(long stream_id) = 0;
};

/* Owns the text streams opened with IDs 1 and 2. Tree queries report unknown commands to the first.
   The default error handler writes to the second. The accessors return their addresses. */
class c_havok_standard_streams : public c_sized_reference_base
{
public:
	static void __cdecl operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object,
			((c_havok_standard_streams *)object)->size_and_flags, block_category);
	}
	enum allocation_category { block_category = k_havok_service_allocation_tag };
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
