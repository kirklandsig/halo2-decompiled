// Entities that select deactivation kind 1 share a single object that
// keeps them awake. The game creates it with one reference at startup and destroys it at exit.

#ifndef HAVOK_SHARED_DEACTIVATOR_H
#define HAVOK_SHARED_DEACTIVATOR_H
#include "counted_reference_objects.h"
#include "havok_referenced_objects.h"

// Destruction goes straight to the reference base without changing the virtual table.
// Written this way to match the original's code.
class __declspec(novtable) c_havok_typed_reference_base : public c_reference_object
{
public:
	virtual ~c_havok_typed_reference_base();
};

struct s_havok_deactivation_result
{
	bool value;
	s_havok_deactivation_result(bool v) : value(v) {}
};

// Slots 5 and 6 share the same test, which always returns false.
class c_havok_shared_deactivator : public c_havok_typed_reference_base
{
public:
	c_havok_shared_deactivator();
	virtual void *get_type_descriptor();
	virtual s_havok_deactivation_result query(void const *context) const;
	virtual s_havok_deactivation_result slot_6(void const *context) const;
	virtual long kind() const { return 1; }

	static void operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object, ((c_sized_reference *)object)->size_and_flags, 0x26);
	}
};

extern c_havok_shared_deactivator g_havok_shared_deactivator;

#endif
