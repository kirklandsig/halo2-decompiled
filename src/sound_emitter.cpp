// @flags /O2 /Gr
/* The sound scenery object type: its definition and the callbacks that create and place an object. */

#include "sound_emitter.h"

/* the object casts no shadow; garbage.cpp and equipment.cpp name the bit shadowless */
enum
{
	_sound_emitter_object_flag_16 = 0x10000
};

/* The creation callback: makes the object shadowless. The last two arguments are part of the callback's form
   and are not used. */
// @retail 0x207b90
bool __stdcall sound_emitter_create(long object_index, long creation_argument1, long creation_argument2)
{
	s_sound_emitter_datum *scenery = sound_emitter_get(object_index);
	dword *flags = &scenery->object_flags;
	*flags |= _sound_emitter_object_flag_16;
	return true;
}

/* The placement callback: copies the settings of the object's sounds from the scenario. */
// @retail 0x207bc0
void __stdcall sound_emitter_place(long object_index, s_sound_emitter_placement *placement)
{
	s_sound_emitter_datum *scenery = sound_emitter_get(object_index);
	scenery->sound_emitter_datum_of[0] = placement->sound_emitter_datum_of[0];
	scenery->sound_emitter_datum_of[1] = placement->sound_emitter_datum_of[1];
	scenery->sound_emitter_datum_of[2] = placement->sound_emitter_datum_of[2];
	scenery->sound_emitter_datum_of[3] = placement->sound_emitter_datum_of[3];
	scenery->sound_emitter_datum_of[4] = placement->sound_emitter_datum_of[4];
	scenery->sound_emitter_datum_of[5] = placement->sound_emitter_datum_of[5];
	scenery->sound_emitter_datum_of[6] = placement->sound_emitter_datum_of[6];
}

/* An object type definition as the sound scenery fills it in: name, tag group, object size, the callbacks for
   creation and placement, one empty callback, and the list of the types it is built from: object, sound
   scenery. */
struct s_sound_emitter_type_definition
{
	char const *name;
	dword group_tag;
	short datum_size;
	short unknown0a;
	short unknown0c;
	short unknown0e;
	void *unknown10[7];
	bool (__stdcall *create)(long, long, long);
	void (__stdcall *place)(long, s_sound_emitter_placement *);
	void *unknown34[19];
	void (__stdcall *handler80)(dword);
	void *types[2];
	byte unknown8c[0xc8 - 0x8c];
};

void __stdcall callback_ignore_argument(dword value);
struct s_object_base_type_definition;
extern s_object_base_type_definition g_object_type_base;
extern s_sound_emitter_type_definition g_object_type_sound_scenery;

s_sound_emitter_type_definition g_object_type_sound_scenery =
{
	"sound_scenery", 'ssce', 0x148, 0xd8, 0xe0, 0x50,
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	sound_emitter_create,
	sound_emitter_place,
	{ NULL },
	callback_ignore_argument,
	{ &g_object_type_base, &g_object_type_sound_scenery }
};
