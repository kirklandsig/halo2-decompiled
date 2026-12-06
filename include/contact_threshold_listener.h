#ifndef CONTACT_THRESHOLD_LISTENER_H
#define CONTACT_THRESHOLD_LISTENER_H
#include "reference_base_318970.h"
#include <stddef.h>

struct s_30c4d0_event;

// The allocation records its size before construction. The listener leaves
// the reference-count word in place.
class first_30c4b0 : public reference_base_318970
{
public:
	first_30c4b0() : reference_base_318970(count_untouched) {}
};

class second_30c4b0
{
public:
	virtual void function_30c4d0(s_30c4d0_event *event) = 0;
	virtual void slot_1(void *event) = 0;
};

// The event receives the secondary subobject at +8. Its state occupies
// the last two words of the allocation.
class __declspec(novtable) class_30c4d0 : public second_30c4b0
{
public:
	virtual void function_30c4d0(s_30c4d0_event *event);
	virtual void slot_1(void *event) {}
	virtual void slot_2(void *event) = 0;

	long field_4;
	float threshold;
};

class both_30c4b0 : public first_30c4b0, public class_30c4d0
{
public:
	REFERENCED_NEW_2D88A0(4)
	both_30c4b0();
	virtual void slot_2(void *event) {}
};

typedef char assert_threshold_listener_size[sizeof(both_30c4b0) == 0x14 ? 1 : -1];
typedef char assert_threshold_listener_state[offsetof(both_30c4b0, field_4) == 0xc ? 1 : -1];
typedef char assert_threshold_listener_threshold[offsetof(both_30c4b0, threshold) == 0x10 ? 1 : -1];

#endif
