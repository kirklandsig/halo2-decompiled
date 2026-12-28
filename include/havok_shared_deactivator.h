/* A deactivator decides whether a body can sleep. It answers a strict and a relaxed test.
   The shared deactivator votes against sleep in both tests. An island is a group of bodies that
   sleep and wake together. When the island sleeps, each body with a motion deactivator takes a
   reference to the shared one. On waking, the body gets a new motion deactivator. */

#ifndef HAVOK_SHARED_DEACTIVATOR_H
#define HAVOK_SHARED_DEACTIVATOR_H

#include "counted_reference_objects.h"
#include "havok_referenced_objects.h"
#include "havok_deactivator_description.h"

/* The common base of the shared deactivator and of type descriptors.
   Destruction goes straight to the reference base without changing the virtual table.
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

/* The shared deactivator rejects both sleep tests whatever body is under test. */
class c_havok_shared_deactivator : public c_havok_typed_reference_base
{
public:
	enum
	{
		_havok_deactivator_kind_shared = 1
	};

	c_havok_shared_deactivator();
	virtual void *get_type_descriptor();
	virtual s_havok_deactivation_result strict_sleep_test(void const *body) const;
	virtual s_havok_deactivation_result relaxed_sleep_test(void const *body) const;
	virtual long kind() const { return _havok_deactivator_kind_shared; }

	static void operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object, ((c_sized_reference *)object)->size_and_flags,
			k_havok_deactivator_tag);
	}
};

extern c_havok_shared_deactivator g_havok_shared_deactivator;

#endif
