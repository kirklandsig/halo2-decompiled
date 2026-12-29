/* Script globals share a pool of eight-byte slots. Engine globals, called external globals here,
   can mirror a live value, while scenario globals keep their values in the pool itself. */

#ifndef HS_GLOBAL_VALUES_H
#define HS_GLOBAL_VALUES_H

#include "hs_scheduler.h"
#include "layout_checks.h"

enum
{
	/* The global_index of the functions below has this bit set for an external global. The other 15 bits
	   number the external globals and the scenario's globals separately, each from zero. */
	k_hs_external_global_flag = 0x8000,
	k_hs_global_index_mask = 0x7fff,
	/* This is a bit of object_flags in s_object_common_datum, not of a global index.
	   hs_global_commit_value sets it and hs_on_object_deleted tests it. */
	_hs_object_referenced_bit = 28,
	k_hs_object_referenced_flag = 1 << _hs_object_referenced_bit
};

/* Engine globals occupy the first slots. Scenario indices start at zero again.
   Pass an index without side effects. The test and the selected arm both read it. */
#define HS_GLOBAL_SLOT(index) \
	(((index) & k_hs_external_global_flag) ? ((index) & k_hs_global_index_mask) : \
		((index) & k_hs_global_index_mask) + k_hs_engine_global_count)

/* Each slot in g_hs_global_values holds a full script value even for booleans and shorts. */
struct s_hs_global_value
{
	short salt; /* Pool tag that changes on reuse so stale indices fail lookup. Freeing the slot sets it to zero. */
	byte pad_02[2];
	script_value value;
};
CHECK_SIZE(s_hs_global_value, 8);
CHECK_OFFSET(s_hs_global_value, value, 4);

/* Each entry in g_hs_builtin_global_lookup_table points to the type and address of an
   engine global. The address can be null. */
struct s_hs_external_global
{
	short type;
	byte unknown02[2];
	void *address;
};
CHECK_SIZE(s_hs_external_global, 8);
CHECK_OFFSET(s_hs_external_global, address, 4);

/* Return the slot's 32-bit value. For an external global, refresh only the bytes its type uses.
   The remaining bytes retain their previous contents. */
long __fastcall hs_global_get_value(short global_index);

/* Copies an external global's value from the engine into its slot, changing only the bytes
   its type uses. A null engine address supplies zero, an empty string or NONE.
   Scenario globals stay unchanged. */
void __fastcall hs_global_refresh_external(short global_index);

/* Copies a slot's value to the engine variable if bound, writing only the bytes its type uses.
   For both kinds of global, it marks referenced objects, including list members, so deletion
   can clear their references. */
void __fastcall hs_global_commit_value(short global_index);

#endif
