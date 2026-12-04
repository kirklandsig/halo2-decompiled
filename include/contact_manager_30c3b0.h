#ifndef CONTACT_MANAGER_30C3B0_H
#define CONTACT_MANAGER_30C3B0_H

#include "reference_base_318970.h"

// The contact manager embedded at +8 by 0x30c770 has the five slots at 0x413894.
class class_30c3b0 : public reference_base_318970
{
public:
	REFERENCED_NEW_2D88A0(0x1d)

	class_30c3b0() : reference_base_318970(count_untouched) {}
	virtual short function_30c3a0(long arg_0, long arg_1, long arg_2, long arg_3);
	virtual void slot_2(long) {}
	virtual void slot_3(long, long, long, long) {}
	virtual void slot_4() {}
};

// The third entry installed by 0x30c770 owns its contact manager in place.
class holder_30c760 : public referenced_2d88a0
{
public:
	REFERENCED_NEW_2D88A0(4)

	virtual ~holder_30c760();
	virtual class_30c3b0 *function_30c720(long arg_0, long arg_1, long arg_2);

	class_30c3b0 field_8;
};

#endif
