// @flags /O2 /Gr
// Creates temporary debris and requests a place for it on the garbage list.
// object_garbage_update in object_base_type.cpp keeps the list.
// For the collector see objects_collect_garbage in object_memory_and_update.cpp.

#include "base_definitions.h"
#include "globals.h"
#include "layout_checks.h"
#include "real_math_types.h"
#include "game_time_delay.h"
#include "object_datum.h"
#include "garbage.h"
#include "object_base_type.h"
#include "object_dispatch.h"
#include "object_lifecycle.h"
#include "object_memory_and_update.h"
#include "items.h"

enum
{
	_tag_code_garbage = 'garb'
};

#define k_garbage_minimum_lifetime_seconds 10.0f

// The expiration tick follows the common item data (s_item in items.cpp).
struct s_garbage_object_view
{
	s_object_common_datum object;
	byte item[0x16c - sizeof(s_object_common_datum)];
	long expiration_tick;
};
CHECK_OFFSET(s_garbage_object_view, expiration_tick, 0x16c);
CHECK_SIZE(s_garbage_object_view, 0x170);

// Sets up new debris and always returns true. Sets its expiration 10 to 20 seconds ahead,
// disables shadows and marks it for deletion on deactivation. Adds it to the garbage list
// unless it is exempt from cleanup. Nothing in the source reads the expiration tick. Cleanup tests
// the object's separate garbage_time, which gets no added delay here.
// @retail 0x11bb40
bool __stdcall garbage_create(long object_index, long placement, long out_of_memory_address)
{
	s_garbage_object_view *garbage = (s_garbage_object_view *)OBJECT_DATUM_AT(object_index);
	object_garbage_update(object_index, true, 0);
	dword *flags = &garbage->object.object_flags;
	*flags |= 1 << (long)_object_delete_on_deactivation_bit;
	real sample = random_next_real(&g_random_seeds->deterministic_seed, NULL, 0);
	real seconds = (sample + 1.0f) * k_garbage_minimum_lifetime_seconds;
	garbage->expiration_tick = game_time_get_delayed_tick(g_game_time_globals, seconds);
	*flags |= (long)k_object_shadow_disabled;
	return true;
}

// This view of s_object_type_definition groups the unused callbacks for the initializer.
// Only the creation callback is specific to debris. The item creation callback runs first.
struct s_garbage_type_definition_view
{
	char const *name;
	dword group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *callbacks_before_create[
		sizeof(((s_object_type_definition *)0)->callbacks_before_create) / sizeof(void *)];
	bool (__stdcall *create)(long, long, long);
	void *callbacks_after_create[(offsetof(s_object_type_definition, type_hierarchy) -
		offsetof(s_object_type_definition, place)) / sizeof(void *)];
	void *type_hierarchy[k_object_type_hierarchy_size];
	s_object_type_definition *next;
};

CHECK_OFFSET(s_garbage_type_definition_view, create, 0x2c);
CHECK_OFFSET(s_garbage_type_definition_view, type_hierarchy, 0x84);
CHECK_SIZE(s_garbage_type_definition_view, sizeof(s_object_type_definition));

s_garbage_type_definition_view g_object_type_garbage =
{
	"garbage", _tag_code_garbage, (short)sizeof(s_garbage_object_view), NONE, NONE, NONE,
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	garbage_create,
	{ NULL },
	{ &g_object_type_base, &g_object_type_item, &g_object_type_garbage }
};
