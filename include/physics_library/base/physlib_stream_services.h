/* Services that the physics library gets at startup: a hook that runs once, a factory that opens files, and the two
   standard text outputs. */

#ifndef PHYSLIB_STREAM_SERVICES_H
#define PHYSLIB_STREAM_SERVICES_H

#include "physlib_reference_base.h"
#include "physlib_sized_reference.h"
#include "physlib_text_stream.h"
#include "game_subsystem_callbacks.h"

enum { k_physlib_service_allocation_tag = 0x13 };

/* Startup calls the registered service once. The default hook does nothing. */
class c_physlib_startup_hook : public c_physlib_reference_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_service_allocation_tag)
	virtual void initialize() { callback_empty(); }
};

class c_physlib_debug_writer;
class c_physlib_stream_writer;

/* Frees the memory of a service whose construction fails. The object stores the block size
   that the allocator needs. */
void __cdecl physlib_service_free(void *object);

/* The file factory installed at physics startup also supplies the two debug outputs. */
class c_physlib_file_stream_factory : public c_physlib_reference_base
{
public:
	PHYSLIB_REFERENCED_NEW(k_physlib_service_allocation_tag)
	/* Every stream ID gets a new debug writer. */
	virtual c_physlib_debug_writer *open(long stream_id);
	/* Opens a binary file and returns its c_physlib_stream_reader. Adds a buffer only if the reader lacks marks,
	   which save a position to return to. Check status after opening. */
	virtual c_sized_reference_base *open_reader(char const *name);
	/* Returns a buffered writer even if opening the binary file failed. Check its status before writing. */
	virtual c_physlib_stream_writer *open_writer(char const *name);
};

/* A view of the installed c_physlib_file_stream_factory that exposes only the open function
   used by the two standard outputs. */
class c_physlib_standard_stream_factory : public c_sized_reference_base
{
public:
	virtual c_physlib_referenced_object *open(long stream_id) = 0;
};

/* Owns the text streams opened with IDs 1 and 2. Tree queries report unknown commands to the first.
   The default error handler writes to the second. The accessors return their addresses. */
class c_physlib_standard_streams : public c_sized_reference_base
{
public:
	static void __cdecl operator delete(void *object)
	{
		g_physlib_block_allocator->release_block(object,
			((c_physlib_standard_streams *)object)->size_and_flags, block_category);
	}
	enum allocation_category { block_category = k_physlib_service_allocation_tag };
	static void *operator new(unsigned int size, allocation_category category = block_category)
		REFERENCED_ALLOCATION_BODY(category)
	static void __cdecl operator delete(void *block, allocation_category)
	{
		physlib_service_free(block);
	}

	c_physlib_standard_streams();
	virtual c_physlib_text_stream *first_stream();
	virtual c_physlib_text_stream *second_stream();

	c_physlib_text_stream first;
	c_physlib_text_stream second;
};

#endif
