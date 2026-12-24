#pragma once
#include "unknown_11c920.h"

struct s_key
{
	long a;
	long b;
};

class c_resource_lock
{
public:
	c_resource_lock()
	{
		key.a = 0;
		key.b = 0;
	}
	virtual long method0(long handle);
	virtual void method1(long block);

	s_key key;
};

extern c_resource_lock g_47d8e4;
