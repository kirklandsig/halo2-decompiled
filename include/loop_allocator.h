/* Loop allocators manage blocks in the object, voice and user interface pools.
   This header also defines the screens and lists for choosing a saved player profile. */

#ifndef LOOP_ALLOCATOR_H
#define LOOP_ALLOCATOR_H

#include "screen_widgets.h"
#include "base_definitions.h"
#include <string.h>

/* The memory source supplies the whole pool. The loop allocator manages individual blocks. */
class c_memory_source
{
public:
	virtual void *allocate(long size) { return 0; }
	virtual void release(void *block) {}
};

/* The voice and UI pools take whole pages from the top of the current physical memory stage.
   Releasing a pool does nothing. The pages become available again when the stage ends. */
class c_physical_memory_source : public c_memory_source
{
public:
	/* Both g_voice_physical_memory_source and g_ui_physical_memory_source store 2 after
	   the vtable pointer in the original's static data. */
	c_physical_memory_source() : unknown04(2) {}
	virtual void *allocate(long size);
	virtual void release(void *block) {}

	long unknown04;
};

/* The size includes this header and the optional debug header that precedes it.
   When a block moves, the allocator writes the new data address through owner. */
struct s_loop_block
{
	long size;
	void **owner;
	s_loop_block *next;
	s_loop_block *previous;
};

/* The 'head' signature marks a record of the allocation site and time in milliseconds. */
struct s_loop_block_debug_header
{
	dword signature;
	char const *file;
	long line;
	dword time;
};

/* Callers reserve 0x50 extra bytes for the 0x40-byte header and the padding needed
   to align the start of the pool to 16 bytes. */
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

typedef c_ui_list_entry c_unknown_249fa3_entry;

/* Both profile lists use the same callbacks to focus the last profile, refresh visible
   entries after edits or deletions and handle the row that creates a profile. */
class c_profile_selection_list_base : public c_list_widget_with_items
{
public:
	c_profile_selection_list_base(word user_flags);
	/* Both lists inherit slots 1 through 3 from this base. */
	virtual void initialize();
	virtual void dispose();
	virtual void update_tree();
	virtual void *get_item_data() = 0;
	virtual long get_item_count() = 0;
	virtual void *get_items(long *count) = 0;
	/* Each row shows a profile's name and appearance or the option to create a profile. */
	virtual void bind_item_row(c_ui_widget *item, long);
	virtual void *profile_list_get_appearance(long index);
	/* Only visible profiles need a place in the cache. */
	virtual void v24();
	virtual word const *profile_list_get_display_name(long index, bool append);
	bool profile_list_prompt_new_name(long controller);
	void profile_list_on_selection(s_controller_reference **controller, long *item);
	union { byte requires_online_sign_in; byte is_online_sign_in; };
	union { bool is_edit_mode; byte field89; };
	union { bool is_delete_pending; bool needs_delete_refresh; };
	byte unknown8b;
	union { long cached_edit_index; long previous_edit_index; };
	c_list_item_handler selection_callback;
};

typedef c_profile_selection_list_base c_unknown_249fa3_base;

/* Each cached row holds the profile's file index, its settings and space for the display name. */
struct s_profile_list_entry
{
	s_profile_list_entry();
	long profile_index;
	s_player_profile_settings settings;
	byte unknown1e4[0x248 - 0x1e4];
};

/* The sign-in screen shows four profiles at a time. Slot 0 of the list's table runs
   the deleting destructor, which also destroys the profile selection base. */
class c_profile_mode_list : public c_unknown_249fa3_base
{
public:
	c_profile_mode_list(word user_flags);
	virtual void *get_item_data();
	virtual long get_item_count() { return 4; }
	virtual void *get_items(long *count);

	c_unknown_249fa3_entry entries[4];
	s_profile_list_entry profiles[4];
};

struct s_profile_list_cached_entry;

/* The profile selection screen shows six rows. Its 26-slot table shares the count callback
   with the lists for friends, player actions, profile editing, variants and controller settings. */
class c_profile_select_list : public c_profile_selection_list_base
{
public:
	c_profile_select_list(word user_flags);
	/* Both profile lists use the same code to return their row widgets. */
	virtual void *get_item_data() { return entries; }
	virtual long get_item_count();
	virtual void *get_items(long *count);

	c_ui_list_entry entries[6];
	s_profile_list_entry items[6];
};

/* The screen builds its copy of s_profile_list_entry inline to match the original's code. */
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

/* The screen keeps the last focused profile for times when no saved profile has focus.
   The list starts at offset 0x614, the 0x248-byte copy at 0x176c and the focus flag at 0x19b4. */
class c_profile_select_screen : public c_screen_with_menu
{
public:
    c_profile_select_screen(long channel, long window_slot, word user_flags);
    virtual void update_tree();
    virtual void restore_focus(s_screen_focus *focus);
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
	c_profile_mode_screen(long channel, long window_slot, word user_flags);
	virtual void before_load();
	virtual void on_loaded();
	virtual screen_load_proc get_load_proc();
	c_profile_mode_list menu;
	/* When set, choosing a profile also signs it in online. */
	bool sign_in_online;
};

/* By default, new blocks go at the end. Pools that reuse gaps try interior gaps first, then the start and
   finally the end. If blocks can move, the caller must keep the pointer slot alive so compaction can
   update it. */
bool __fastcall loop_allocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);

/* Unlink the block without moving its neighbors or clearing the caller's pointer. */
void __fastcall loop_free(s_loop_allocator *loop, void **pointer);

/* The in-place size check starts at the regular header, even when the size includes a debug header. */
bool __fastcall loop_reallocate(s_loop_allocator *loop, void **pointer, long size, char const *file, long line);

/* Pack the live blocks against the start of the pool, leaving one free span at the end. Each moved block
   carries its debug header and supplies the pointer to update. */
void __fastcall loop_compact(s_loop_allocator *loop);

#endif
