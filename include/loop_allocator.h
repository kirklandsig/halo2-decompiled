/* LOOP_ALLOCATOR.H: types shared by the memory, voice and callback-table sources and stubs, the
   callbacks and vtable at 0x453c00 */

#ifndef LOOP_ALLOCATOR_H
#define LOOP_ALLOCATOR_H

#include "screen_widgets.h"
#include "unknown_11c920.h"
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
	/* retail's g_476fbc and g_47d924 hold 2 here in the file; this inline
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
	byte field3c;
	byte field3d;
	byte field3e;
	bool debug_headers;
};

s_loop_allocator *function_18e1f0(long size, c_memory_source *source, const char *name);
void function_18e250(s_loop_allocator *loop, long size, const char *name, c_memory_source *source);
void function_18e230(s_loop_allocator *loop);
bool function_18eea0(long stage);

/* the class of the vtable at 0x453c48 (slot 0 is the deleting destructor at
   0x18f3d4), derived from a base whose destructor is 0x18f3f0; the slots
   after 0x24a01f are not decompiled yet */
/* the list's item widgets (screen_widgets.h) */
typedef c_class_14750b c_unknown_249fa3_entry;

class c_list_24a64d : public c_list_widget_with_items
{
public:
	c_list_24a64d(word arg_0);
	/* slots 1 to 3 are shared by the tables at 0x459e88, 0x453c48 and 0x45af88 */
	virtual void v1();
	virtual void v2();
	virtual void v3();
	virtual void *get_item_data() = 0;
	virtual long get_item_count() = 0;
	virtual void *get_items(long *count) = 0;
	virtual void v20(c_class_1a2c81 *item, long);
	virtual void *function_24a64d(long index);
	virtual void v24();
	virtual word const *function_24a691(long index, bool append);
	bool function_24a2e7(long controller);
	void function_24a30e(s_controller_reference **arg_0, long *arg_1);
	union { byte field_88; byte field88; };
	union { bool field_89; byte field89; };
	union { bool field_8a; bool field8a; };
	byte unknown8b;
	union { long field_8c; long field8c; };
	c_list_item_handler field_90;
};

typedef c_list_24a64d c_unknown_249fa3_base;

struct s_profile_list_entry
{
	s_profile_list_entry();
	long profile_index;
	s_player_profile_settings settings;
	byte unknown1e4[0x248 - 0x1e4];
};

class c_unknown_249fa3 : public c_unknown_249fa3_base
{
public:
	c_unknown_249fa3(word user_flags);
	virtual void *get_item_data();
	/* retail folds this onto the library's 0x334304 (push 4; pop eax; ret) */
	virtual long get_item_count() { return 4; }
	virtual void *get_items(long *count);

	c_unknown_249fa3_entry entries[4];
	s_profile_list_entry profiles[4];
};

struct s_entry_24a64d;

/* the 26-slot list at 0x45af88; its item count (6) is shared by the lists at
   0x45b370, 0x45bb78, 0x45bdb8, 0x45bea0, 0x45d020 and 0x45d240 */
class c_list_45af88 : public c_list_24a64d
{
public:
	c_list_45af88(word user_flags);
	/* folded with c_unknown_249fa3's (profile_mode_screen.cpp) */
	virtual void *get_item_data() { return entries; }
	virtual long get_item_count();
	virtual void *get_items(long *count);

	c_class_14750b entries[6];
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
class c_screen_45b0b8 : public c_screen_with_menu
{
public:
    c_screen_45b0b8(long a, long b, word user_flags);
    virtual void v3();
    virtual void v25(s_screen_focus *arg_0);
    virtual screen_load_proc get_load_proc();
    s_entry_24a64d *function_24a828();
    bool function_24a855();
    c_list_45af88 profile_choices;
    s_profile_list_entry_inline selected;
    bool value19b4;
};

class c_profile_mode_screen : public c_screen_with_menu
{
public:
	c_profile_mode_screen(long a, long b, word user_flags);
	virtual void v17();
	virtual void v19();
	virtual screen_load_proc get_load_proc();
	c_unknown_249fa3 menu;
	/* choosing a profile also signs it in online */
	bool sign_in_online;
};

#endif
