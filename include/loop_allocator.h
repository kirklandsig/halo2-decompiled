/* LOOP_ALLOCATOR.H: types shared by the memory, voice and callback-table sources and stubs, the
   callbacks and vtable at 0x453c00 */

#ifndef LOOP_ALLOCATOR_H
#define LOOP_ALLOCATOR_H

#include "screen_widgets.h"
#include "base_definitions.h"
#include <string.h>

/* the memory source of a loop allocator, and the allocators at 0x476fbc and
   0x47d924 (objects whose first dword is the vtable) */
class c_memory_source
{
public:
	virtual void *allocate(long size) { return 0; }
	virtual void release(void *block) {}
};

/* the memory source the voice and UI pools are built from (0x476fbc and 0x47d924,
   vtable 0x4508fc): whole pages from the top of the physical memory map;
   releasing does nothing */
class c_physical_memory_source : public c_memory_source
{
public:
	/* retail's g_voice_physical_memory_source and g_ui_physical_memory_source hold 2 here in the file; this inline
	   constructor folds to static data (no run-time initializer) */
	c_physical_memory_source() : unknown04(2) {}
	virtual void *allocate(long size);
	virtual void release(void *block) {}

	long unknown04;
};

/* a block of a loop allocator: its size (header included), the pointer
   that owns it, and its neighbours; with debug headers, a 'head' header
   (file, line, time) comes first */
struct s_loop_block
{
	long size;
	void **owner;
	s_loop_block *next;
	s_loop_block *previous;
};

struct s_loop_block_debug_header
{
	dword signature;
	char const *file;
	long line;
	dword time;
};

/* a "loop" allocator (0x40 byte header, constructed by 0x18e250; its pool
   follows, aligned to 16 bytes, so the sources allocate 0x50 more bytes) */
struct s_loop_allocator
{
	dword signature;
	char name[0x20];
	c_memory_source *source;
	byte *base;
	long size;
	long free;
	s_loop_block *first;
	s_loop_block *last;
	byte disables_compaction;
	byte reuses_gaps;
	byte field3e;
	bool debug_headers;
};

s_loop_allocator *loop_allocator_create(long size, c_memory_source *source, const char *name);
void loop_allocator_initialize(s_loop_allocator *loop, long size, const char *name, c_memory_source *source);
void loop_allocator_destroy(s_loop_allocator *loop);
bool game_stage_is_connected_campaign(long stage);

/* the class of the vtable at 0x453c48 (slot 0 is the deleting destructor at
   0x18f3d4), derived from a base whose destructor is 0x18f3f0; the slots
   after 0x24a01f are not decompiled yet */
/* the list's item widgets (screen_widgets.h) */
typedef c_ui_list_entry c_unknown_249fa3_entry;

class c_profile_selection_list_base : public c_list_widget_with_items
{
public:
	c_profile_selection_list_base(word arg_0);
	/* slots 1 to 3 are shared by the tables at 0x459e88, 0x453c48 and 0x45af88 */
	virtual void v1();
	virtual void v2();
	virtual void v3();
	virtual void *get_item_data() = 0;
	virtual long get_item_count() = 0;
	virtual void *get_items(long *count) = 0;
	virtual void v20(c_ui_widget *item, long);
	virtual void *profile_list_get_appearance(long index);
	virtual void v24();
	virtual word const *profile_list_get_display_name(long index, bool append);
	bool profile_list_prompt_new_name(long controller);
	void profile_list_on_selection(s_controller_reference **arg_0, long *arg_1);
	union { byte requires_online_sign_in; byte is_online_sign_in; };
	union { bool is_edit_mode; byte field89; };
	union { bool is_delete_pending; bool needs_delete_refresh; };
	byte unknown8b;
	union { long cached_edit_index; long previous_edit_index; };
	c_list_item_handler selection_callback;
};

typedef c_profile_selection_list_base c_unknown_249fa3_base;

struct s_profile_list_entry
{
	s_profile_list_entry();
	long profile_index;
	s_player_profile_settings settings;
	byte unknown1e4[0x248 - 0x1e4];
};

class c_profile_mode_list : public c_unknown_249fa3_base
{
public:
	c_profile_mode_list(word user_flags);
	virtual void *get_item_data();
	/* retail folds this onto the library's 0x334304 (push 4; pop eax; ret) */
	virtual long get_item_count() { return 4; }
	virtual void *get_items(long *count);

	c_unknown_249fa3_entry entries[4];
	s_profile_list_entry profiles[4];
};

struct s_profile_list_cached_entry;

/* the 26-slot list at 0x45af88; its item count (6) is shared by the lists at
   0x45b370, 0x45bb78, 0x45bdb8, 0x45bea0, 0x45d020 and 0x45d240 */
class c_profile_select_list : public c_profile_selection_list_base
{
public:
	c_profile_select_list(word user_flags);
	/* folded with c_profile_mode_list's (profile_mode_screen.cpp) */
	virtual void *get_item_data() { return entries; }
	virtual long get_item_count();
	virtual void *get_items(long *count);

	c_ui_list_entry entries[6];
	s_profile_list_entry items[6];
};

/* s_profile_list_entry as this screen holds it: retail builds it with the
   entry constructor written inline */
struct s_profile_list_entry_inline
{
    __forceinline s_profile_list_entry_inline()
    {
        profile_index = NONE;
        memset(&settings, 0, sizeof(settings));
    }
    long profile_index;
    s_player_profile_settings settings;
    byte unknown1e4[0x248 - 0x1e4];
};

/* the screen of the table at 0x45b0b8: its list at +0x614, the chosen profile's
   entry (0x248 bytes) at +0x176c and a flag at +0x19b4 */
class c_profile_select_screen : public c_screen_with_menu
{
public:
    c_profile_select_screen(long a, long b, word user_flags);
    virtual void v3();
    virtual void v25(s_screen_focus *arg_0);
    virtual screen_load_proc get_load_proc();
    s_profile_list_cached_entry *profile_select_get_current_entry();
    bool profile_select_is_new_entry();
    c_profile_select_list profile_choices;
    s_profile_list_entry_inline selected;
    bool is_new_entry_focused;
};

class c_profile_mode_screen : public c_screen_with_menu
{
public:
	c_profile_mode_screen(long a, long b, word user_flags);
	virtual void v17();
	virtual void v19();
	virtual screen_load_proc get_load_proc();
	c_profile_mode_list menu;
	/* choosing a profile also signs it in online */
	bool sign_in_online;
};

#endif
