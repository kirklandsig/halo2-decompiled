/* The storage of the open font files and their headers. */
#ifndef FONT_LOADING_STORAGE_H
#define FONT_LOADING_STORAGE_H

#include <stddef.h>
#include "base_definitions.h"
#include "font_loading.h"

struct s_font_loading_storage
{
    s_font_cache_entry entries[k_maximum_font_count];
};

extern s_font_loading_storage g_font_loading_storage;
typedef char assert_font_loading_offset_0[(offsetof(s_font_loading_storage, entries) == 0x0) ? 1 : -1];

typedef char assert_font_loading_size[(sizeof(s_font_loading_storage) == 0x1220) ? 1 : -1];

#endif
