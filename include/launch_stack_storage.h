#ifndef LAUNCH_STACK_STORAGE_H
#define LAUNCH_STACK_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

struct s_physical_memory_globals
{
	long field_0;
	long base_address;
	long field_8_3;
	long field_c_6[5];
	long field_20[5];
};

extern s_physical_memory_globals g_physical_memory_stages;
typedef s_physical_memory_globals s_launch_stack_storage;
#define g_launch_stack_storage (g_physical_memory_stages)
#define g_nested_heap_depth (g_physical_memory_stages.field_0)
#define g_physical_memory_stage_bottoms (g_physical_memory_stages.field_c_6)
#define g_physical_memory_stage_tops (g_physical_memory_stages.field_20)

typedef char assert_launch_stack_offset_0[(offsetof(s_launch_stack_storage, field_0) == 0x0) ? 1 : -1];
typedef char assert_launch_stack_offset_c[(offsetof(s_launch_stack_storage, field_c_6) == 0xc) ? 1 : -1];
typedef char assert_launch_stack_offset_20[(offsetof(s_launch_stack_storage, field_20) == 0x20) ? 1 : -1];
typedef char assert_launch_stack_size[(sizeof(s_launch_stack_storage) == 0x34) ? 1 : -1];

#endif
