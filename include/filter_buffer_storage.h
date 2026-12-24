#ifndef FILTER_BUFFER_STORAGE_H
#define FILTER_BUFFER_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"




struct s_filter_buffer_state
{
    byte field_00;
    byte field_01;
    byte pad_02[2];
    color3f color;
    real field_10;
    real field_14;
    real field_18;
    real field_1c;
    real field_20;
    real field_24;
    real field_28;
    real field_2c;
    real field_30;
    long field_34;
    long field_38;
    real field_3c;
    byte field_40;
    byte field_41;
    byte pad_42[2];
    long field_44;
    real progress;
};

struct s_filter_buffer_storage
{
    union
    {
        byte field_0[0x4c];
        s_filter_buffer_state state;
    };
};

extern s_filter_buffer_storage g_filter_buffer_storage;
#define g_4b99b0 (g_filter_buffer_storage.field_0)
typedef char assert_filter_buffer_offset_0[(offsetof(s_filter_buffer_storage, field_0) == 0x0) ? 1 : -1];

typedef char assert_filter_buffer_size[(sizeof(s_filter_buffer_storage) == 0x4c) ? 1 : -1];

#endif
