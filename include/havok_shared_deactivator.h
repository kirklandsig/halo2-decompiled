/* When an island sleeps, each body with a motion deactivator takes a reference to the shared one.
   On waking, the body gets a new motion deactivator. */

#ifndef HAVOK_SHARED_DEACTIVATOR_H
#define HAVOK_SHARED_DEACTIVATOR_H

#include "counted_reference_objects.h"
#include "havok_referenced_objects.h"

/* Destruction goes straight to the reference base without changing the virtual table.
   Written this way to match the original's code. */
class __declspec(novtable) c_havok_typed_reference_base : public c_reference_object
{
public:
	virtual ~c_havok_typed_reference_base();
};

/* Both sleep tests return this decision to the simulation. */
struct s_havok_deactivation_result
{
	bool value;
	s_havok_deactivation_result(bool can_sleep) : value(can_sleep) {}
};

/* The shared deactivator rejects both sleep tests regardless of the context. */
class c_havok_shared_deactivator : public c_havok_typed_reference_base
{
public:
	enum
	{
		_havok_deactivator_kind_shared = 1,
		_havok_memory_tag_deactivator = 0x26
	};

	c_havok_shared_deactivator();
	virtual void *get_type_descriptor();
	virtual s_havok_deactivation_result query(void const *context) const; /* Strict sleep test. */
	virtual s_havok_deactivation_result slot_6(void const *context) const; /* Relaxed sleep test. */
	virtual long kind() const { return _havok_deactivator_kind_shared; }

	static void operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object, ((c_sized_reference *)object)->size_and_flags,
			_havok_memory_tag_deactivator);
	}
};

extern c_havok_shared_deactivator g_havok_shared_deactivator;

#endif
