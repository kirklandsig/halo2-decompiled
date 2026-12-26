/* Scripts blend named object functions in a shared table. A separate fade on the object itself
   controls its recent shield damage. */

#ifndef OBJECT_SCRIPT_VALUES_H
#define OBJECT_SCRIPT_VALUES_H

#include "base_definitions.h"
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

/* The damage update uses these fields of the object while a script overrides normal shield damage decay. */
struct s_scripted_object
{
	byte unknown000[0xc0];
	word : 9;
	word has_interpolated_values : 1; /* Clearing one value leaves this bit set. */
	word : 6;
	byte unknown0c2[0xf4 - 0xc2];
	real fade_value; /* Recent shield damage. */
	byte unknown0f8[4]; /* Recent body damage in s_object_common_datum. */
	real fade_rate; /* Each fade tick adds this amount. Normally this field holds lingering shield damage. */
	byte unknown100[8]; /* Lingering body damage and the shield and body stun timers. */
	char fade_ticks; /* Ticks left, zero to hold the value, NONE when cleared. */
	byte body_damage_ticks; /* Counts up from the last body damage to 127. Unset (0xff) after both amounts fade. */
	word : 11;
	word fading : 1;
	word : 4;
};
CHECK_OFFSET(s_scripted_object, fade_value, 0xf4);
CHECK_OFFSET(s_scripted_object, fade_ticks, 0x108);
CHECK_SIZE(s_scripted_object, 0x10c);

/* Each slot in g_object_headers points to the corresponding object. */
struct s_scripted_object_header
{
	byte unknown00[8];
	s_scripted_object *object;
};

/* The object index must be valid. Its low word selects the header. */
#define SCRIPTED_OBJECT_GET(index) (((s_scripted_object_header *)g_object_headers->data)[(index) & 0xffff].object)

/* Frees the named blend, leaving the object flag set. Ignores object NONE and names zero and NONE. */
void object_interpolated_value_clear(long object_index, long name);

/* Fades recent shield damage over at most 127 ticks. A time that rounds to zero sets the target at once.
   The target is held until another call. Zero for both target and seconds clears the value and restores
   normal decay. Ignores object NONE. */
void object_fade_start(long object_index, real target, real seconds);

#endif
