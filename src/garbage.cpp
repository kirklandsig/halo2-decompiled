// @flags /O2 /Gr
/* The garbage object type, which is temporary debris: the creation of such an object and the definition of
   the type. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "game_time_delay.h"
#include "object_datum.h"
#include "garbage.h"
#include "object_base_type.h"
#include "items.h"

enum
{
	_tag_code_garbage = 'garb'
};

#define k_object_shadowless_flag 0x10000
#define k_object_deleted_when_deactivated_flag 0x20000
#define k_garbage_minimum_lifetime_seconds 10.0f

/* The part of a garbage object used here; expiration_tick is a game time in ticks. */
struct s_garbage_object_view
{
	long definition_index;
	union
	{
		struct
		{
			dword : 16;
			dword shadowless : 1;
			dword deleted_when_deactivated : 1;
			dword : 14;
		} object;
		dword object_flag_bits;
	};
	byte unknown008[0x16c - 8];
	long expiration_tick;
};

/* Adds the object to the garbage list unless it is exempt from cleanup. Sets deleted_when_deactivated
   and shadowless and schedules expiration 10 to 20 seconds from now, rounded to the nearest tick.
   The last two callback arguments are unused. */
// @retail 0x11bb40
bool __stdcall garbage_create(long object_index, long placement, long failed)
{
	s_garbage_object_view *garbage = (s_garbage_object_view *)OBJECT_DATUM_AT(object_index);
	object_garbage_update(object_index, true, 0);
	dword *flags = &garbage->object_flag_bits;
	*flags |= k_object_deleted_when_deactivated_flag;
	real sample = random_next_real(&g_random_seeds->deterministic_seed, NULL, 0);
	real seconds = (sample + 1.0f) * k_garbage_minimum_lifetime_seconds;
	garbage->expiration_tick = game_time_get_delayed_tick((byte const *)g_game_time_globals, seconds);
	*flags |= k_object_shadowless_flag;
	return true;
}

/* An object type definition as the garbage type fills it in: name, tag group, object size, callbacks (garbage
   has only the one for creation) and the list of the types it is built from: object, item, garbage. */
struct s_garbage_type_definition_view
{
	char const *name;
	dword group_tag;
	short datum_size;
	short unknown0a;
	short unknown0c;
	short unknown0e;
	void *unknown10[7];
	bool (__stdcall *create)(long, long, long);
	void *unknown30[21];
	void *types[3];
	byte unknown90[0xc8 - 0x90];
};

s_garbage_type_definition_view g_object_type_garbage =
{
	"garbage", _tag_code_garbage, (short)sizeof(s_garbage_object_view), NONE, NONE, NONE,
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	garbage_create,
	{ NULL },
	{ &g_object_type_base, &g_object_type_item, &g_object_type_garbage }
};
