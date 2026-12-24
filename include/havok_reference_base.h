#ifndef REFERENCE_BASE_318970_H
#define REFERENCE_BASE_318970_H
// Havok (third-party physics library): the reference-counted object base
// (vtable 0x452c30, the size of its block and a reference count) with its
// destructor out of line (0x318970), as the destructors of the classes
// derived from it call it.
#include "sized_reference_a9ef0.h"

// At 0x318970 teardown restores 0x452c30. Its slot at 0xa9ef0 releases
// a block of the recorded size with allocator tag 0x10.
class c_havok_reference_base : public c_sized_reference_base
{
public:
	// built with one reference
	c_havok_reference_base() {}
	// built leaving the count as it is (0x318bb0's contact manager: retail
	// stores no count there)
	enum e_havok_preserve_reference_count { count_untouched };
	explicit c_havok_reference_base(e_havok_preserve_reference_count)
		: c_sized_reference_base(c_havok_referenced_object::preserve_reference()) {}

	virtual ~c_havok_reference_base();
};

#endif
