/* The font loader keeps the open files and their headers here. */

#ifndef FONT_LOADING_STORAGE_H
#define FONT_LOADING_STORAGE_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "font_loading.h"

/* Indexed by file after the font table resolves duplicate names. */
struct s_font_loading_storage
{
	s_font_cache_entry entries[k_maximum_font_count];
};

CHECK_OFFSET(s_font_loading_storage, entries, 0x0);

CHECK_SIZE(s_font_loading_storage, 0x1220);

extern s_font_loading_storage g_font_loading_storage;

#endif
