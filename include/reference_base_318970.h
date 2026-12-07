#ifndef REFERENCE_BASE_318970_H
#define REFERENCE_BASE_318970_H
// Havok (third-party physics library): the reference-counted object base
// (vtable 0x452c30, the size of its block and a reference count) with its
// destructor out of line (0x318970), as the destructors of the classes
// derived from it call it.
#include "sized_reference_a9ef0.h"

// At 0x318970 teardown restores 0x452c30. Its slot at 0xa9ef0 releases
// a block of the recorded size with allocator tag 0x10.
class reference_base_318970 : public c_sized_reference_a9ef0
{
public:
	// built with one reference
	reference_base_318970() {}
	// built leaving the count as it is (0x318bb0's contact manager: retail
	// stores no count there)
	enum count_untouched_318970 { count_untouched };
	explicit reference_base_318970(count_untouched_318970)
		: c_sized_reference_a9ef0(referenced_2d88a0::preserve_reference()) {}

	virtual ~reference_base_318970();
};

#endif
