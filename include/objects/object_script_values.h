/* Scripts blend named object functions (values that drive tints, sounds and effects) in a shared table.
   A separate fade on the object itself controls its recent shield damage. */

#ifndef OBJECT_SCRIPT_VALUES_H
#define OBJECT_SCRIPT_VALUES_H

#include "base_definitions.h"
#include "object_datum.h"
#include "object_function_lookup.h"
#include "layout_checks.h"

#define k_object_script_frames_per_second 30.0f
enum { k_object_interpolated_value_count = 32 };

/* One object function in the script table. After duration ticks it holds final_value. */
struct s_interpolated_value
{
	long name;
	real initial_value;
	real final_value;
	long start_time; /* Game tick when the blend began. */
	long duration;
};

/* All objects share this table in g_object_interpolated_values. NONE in object_indices frees that slot. */
struct s_interpolated_values
{
	s_interpolated_value entries[k_object_interpolated_value_count];
	long object_indices[k_object_interpolated_value_count];
};
CHECK_SIZE(s_interpolated_values, 0x300);

/* The fields of s_object_common_datum that script blends and shield damage fades use.
   may_have_interpolated_values is one bit of rigid_body_flags in that record.
   A scripted fade reads shield_damage_ticks as a signed count, with NONE for no fade. */
struct s_scripted_object
{
	byte unknown000[0xc0];
	word : _object_may_have_interpolated_values_bit;
	word may_have_interpolated_values : 1; /* Clearing one value leaves this bit set. */
	word : 6;
	byte unknown0c2[0xf4 - 0xc2];
	real recent_shield_damage;
	byte unknown0f8[4]; /* Recent body damage in s_object_common_datum. */
	real lingering_shield_damage; /* Change per tick during a fade. */
	byte unknown100[8]; /* Lingering body damage and the shield and body stun timers. */
	char shield_damage_ticks; /* Ticks left, zero to hold the value, NONE when cleared. */
	byte body_damage_ticks; /* Counts up from the last body damage to 127. Unset (0xff) after both amounts fade. */
	word : 11;
	word overrides_shield_damage_decay : 1;
	word : 4;
};
CHECK_OFFSET(s_scripted_object, recent_shield_damage, 0xf4);
CHECK_OFFSET(s_scripted_object, shield_damage_ticks, 0x108);
CHECK_SIZE(s_scripted_object, 0x10c);

/* Each slot in g_object_headers points to the corresponding object. */
struct s_scripted_object_header
{
	byte unknown00[8];
	s_scripted_object *object;
};

/* The object index must be valid. Its low word selects the header. */
#define SCRIPTED_OBJECT_GET(index) (((s_scripted_object_header *)g_object_headers->data)[(index) & k_object_pool_index_mask].object)

/* Frees the named blend, leaving the object flag set. Ignores object NONE and names zero and NONE. */
void object_interpolated_value_clear(long object_index, long name);

/* Fades recent shield damage over at most 127 ticks. A time that rounds to zero sets the target at once.
   The target is held until another call. Zero for both target and seconds clears the value and restores
   normal decay. Ignores object NONE. */
void object_recent_shield_damage_fade_start(long object_index, real target, real seconds);

#endif
