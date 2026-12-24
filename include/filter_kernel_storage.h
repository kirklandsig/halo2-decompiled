#ifndef FILTER_KERNEL_STORAGE_H
#define FILTER_KERNEL_STORAGE_H
#include <stddef.h>
#include "base_definitions.h"

/* 0x4b9c74-0x4b9da0: the filter's five 14-real rows and the settings that follow
   them, one object (0x27aa0 fills it in one pass) */
struct s_filter_kernel_storage
{
    real rows[5][14];
    long field_118;
    real scale;
    real aspect;
    real multiplier;
    bool field_128;
};

extern s_filter_kernel_storage g_filter_kernel_storage;
typedef char assert_filter_kernel_offset_118[(offsetof(s_filter_kernel_storage, field_118) == 0x118) ? 1 : -1];
typedef char assert_filter_kernel_offset_128[(offsetof(s_filter_kernel_storage, field_128) == 0x128) ? 1 : -1];
typedef char assert_filter_kernel_size[(sizeof(s_filter_kernel_storage) == 0x12c) ? 1 : -1];
#endif
