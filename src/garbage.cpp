// @flags /O2 /Gr
/* The garbage object type, which is temporary debris: the creation of such an object and the definition of
   the type. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "real_math_types.h"
#include "game_time_delay.h"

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

struct s_garbage_header_view
{
	byte unknown00[8];
	s_garbage_object_view *object;
};

void object_list_update(long object_index, bool add, long delta);

/* The creation callback: puts the object on the garbage list, sets its flags deleted_when_deactivated and
   shadowless, and lets it expire at a random time 10 to 20 seconds from now. The last two arguments are part
   of the callback's form and are not used. */
// @retail 0x11bb40
bool __stdcall garbage_create(long object_index, long creation_argument1, long creation_argument2)
{
	s_garbage_object_view *garbage =
		((s_garbage_header_view *)g_object_headers->data)[object_index & 0xffff].object;
	object_list_update(object_index, true, 0);
	dword *flags = &garbage->object_flag_bits;
	*flags |= 0x20000;
	real sample = random_next_real(&g_random_seeds->deterministic_seed, NULL, 0);
	real seconds = (sample + 1.0f) * 10.0f;
	garbage->expiration_tick = game_time_get_delayed_tick((byte const *)g_game_time_globals, seconds);
	*flags |= 0x10000;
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

struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;
struct s_item_type_definition;
extern s_item_type_definition g_object_type_item;
extern s_garbage_type_definition_view g_object_type_garbage;

s_garbage_type_definition_view g_object_type_garbage =
{
	"garbage", 'garb', 0x170, NONE, NONE, NONE,
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	garbage_create,
	{ NULL },
	{ &g_object_type_base, &g_object_type_item, &g_object_type_garbage }
};
