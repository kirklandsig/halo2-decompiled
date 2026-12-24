// @flags /O2 /arch:SSE /Gr
#include "unknown_11c920.h"
#include <xtl.h>
#include "unknown_223b60.h"
#include "physical_memory.h"
#include "unknown_080e10.h"
#include "unknown_18f260.h"

void function_12d520(long a);

c_resource_lock g_47d8e4;

// @retail 0x18f260
long c_resource_lock::method0(long handle)
{
	return function_80e14(handle, 0, this->key.a, this->key.b, 30, 0.1f);
}

// @retail 0x18f350
void c_resource_lock::method1(long block)
{
	function_12d520(block);
}