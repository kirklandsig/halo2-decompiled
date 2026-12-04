#ifndef OVERLAP_CALLBACK_2784C0_H
#define OVERLAP_CALLBACK_2784C0_H

#include "globals.h"
#include "havok_reference.h"

struct s_2789f1;
struct s_278a70_event;
class c_2784c4;
class c_library_30c470;

class c_interface_2777f0
{
public:
	virtual ~c_interface_2777f0() {}
	virtual void slot4(void *context) = 0;
};

typedef c_interface_2777f0 c_2784c2;

class c_2784c3
{
public:
	virtual void function_2789f0(s_2789f1 *event) = 0;
	virtual void slot2(s_278a70_event *event) = 0;
};

class c_2784c1 : public c_havok_reference_counted
{
public:
	c_2784c1() { reference_count = 1; }
};

// The world-removal listener is at +8, and the overlap listener is at +0xc.
class c_2784c0 : public c_2784c1, public c_interface_2777f0, public c_2784c3
{
public:
	c_2784c0(c_2784c4 *world);
	virtual void slot4(void *context);
	virtual void function_2789f0(s_2789f1 *event);
	virtual void slot2(s_278a70_event *event);

	union { c_2784c4 *field_10; c_library_30c470 *library; };

	static void operator delete(void *block)
	{
		g_480118->allocate((long)block, ((c_2784c0 *)block)->allocation_size, 0x10);
	}
};

#endif
