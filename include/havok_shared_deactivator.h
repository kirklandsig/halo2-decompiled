#ifndef HAVOK_SHARED_DEACTIVATOR_H
#define HAVOK_SHARED_DEACTIVATOR_H
// Havok (third-party physics library): the shared object of kind 1 (vtable
// 0x415100, its kind query in the game's 0x9c7c0) that an object set to that
// kind takes (0x311690): built with one reference when the program starts
// (0x3192c0), and destroyed at exit (0x3192b0).
#include "counted_reference_objects.h"
#include "havok_referenced_objects.h"

// Shared teardown has no table transition before the reference-base call.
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

// Retail 0x415100 shares the same negative query in slots 5 and 6.
class c_havok_shared_deactivator : public c_havok_typed_reference_base
{
public:
	c_havok_shared_deactivator();
	virtual void *v3();
	virtual s_havok_deactivation_result query(void const *context) const;
	virtual s_havok_deactivation_result slot_6(void const *context) const;
	virtual long kind() const { return 1; }

	static void operator delete(void *object)
	{
		g_havok_block_allocator->release_block(object, ((c_sized_reference *)object)->flags, 0x26);
	}
};

extern c_havok_shared_deactivator g_havok_shared_deactivator;

#endif
