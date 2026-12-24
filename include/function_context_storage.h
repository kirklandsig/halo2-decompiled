#ifndef FUNCTION_CONTEXT_STORAGE_H
#define FUNCTION_CONTEXT_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"

struct s_function_context_storage
{
    long entry;
    void * callback;
    byte unknown_8[0x70];
};

extern s_function_context_storage g_function_context_storage;
typedef char assert_function_context_offset_0[(offsetof(s_function_context_storage, entry) == 0x0) ? 1 : -1];
typedef char assert_function_context_offset_4[(offsetof(s_function_context_storage, callback) == 0x4) ? 1 : -1];

typedef char assert_function_context_size[(sizeof(s_function_context_storage) == 0x78) ? 1 : -1];

#endif
