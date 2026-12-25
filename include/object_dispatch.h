/* The object types and their definitions, which hold the functions that object_dispatch.cpp and
   object_dispatch_sse.cpp call for an object, and the parts of an object and its header that this needs. */

#ifndef OBJECT_DISPATCH_H
#define OBJECT_DISPATCH_H

#include "base_definitions.h"
#include "globals.h"
#include "object_tag_definitions.h"
#include <stddef.h>

/* The object types, in the order of g_object_type_definition_table. A type's bit in a mask is 1 << type. */
enum e_object_kind
{
	_object_kind_biped = 0,
	_object_kind_vehicle,
	_object_kind_weapon,
	_object_kind_equipment,
	_object_kind_garbage,
	_object_kind_projectile,
	_object_kind_scenery,
	_object_kind_machine,
	_object_kind_control,
	_object_kind_light_fixture,
	_object_kind_sound_scenery,
	_object_kind_crate,
	_object_kind_creature
};

/* An object type definition. There is one for each concrete type and one for each base type ("object",
   "unit", "item", "device"). Event callbacks take the object index first. Dispatch skips NULL callbacks
   and visits base types first. Queries stop at the first answer and creation stops on failure. */
struct s_object_type_definition
{
	char const *name;                     /* "object", "unit", "biped", ... */
	long group_tag;                       /* 'obje', 'unit', 'bipd', ... */
	short datum_size;                     /* bytes: 0x12c for "object", 0x13c for "scenery" */
	short unknown0a;
	long unknown0c;
	byte unknown10[0x2c - 0x10];

	/* A false result tells the caller to undo creation. The failed argument points to a flag
	   that can report a memory shortage. */
	bool (__stdcall *create)(long object_index, long placement, long failed);
	/* places the object from its scenario datum */
	void (__stdcall *place)(long object_index, long scenario_datum);
	byte unknown34[4];
	/* called once the new object is fully set up */
	void (__stdcall *finish_creation)(long object_index);
	void (__stdcall *remove_object)(long object_index);
	/* the update of each tick; true when the object must stay awake */
	bool (__stdcall *update)(long object_index);
	/* the second update of a tick, after the physics and after the node matrices are rebuilt */
	void (__stdcall *late_update)(long object_index);
	/* true when the type decides itself whether the object is in one of the clusters, a bit vector; the
	   answer goes to *visible. Only machines are asked */
	bool (__stdcall *test_cluster_visibility)(long object_index, long clusters, long visible);
	/* true when the type has the named function value; *enabled tells whether it is on */
	bool (__stdcall *query_function_value)(long object_index, long name, real *value, bool *enabled);
	/* the object gained or lost its simulation entity */
	void (__stdcall *attach_simulation_entity)(long object_index);
	void (__stdcall *detach_simulation_entity)(long object_index);
	/* An object or player is being removed. */
	void (__stdcall *on_object_removed)(long object_index, long deleted_object_index);
	void (__stdcall *on_player_removed)(long object_index, long player_index);
	byte unknown60[4];
	/* the object's parent was destroyed by damage; true keeps the news from the object's own children */
	bool (__stdcall *on_parent_destroyed)(long object_index);
	/* the object was moved to a position and orientation */
	void (__stdcall *on_moved)(long object_index, long position, long forward, long up);
	/* the animation's node orientations, the root matrix and the node matrices are ready to be adjusted */
	void (__stdcall *adjust_node_orientations)(long object_index, long node_mask, long node_count, long orientations);
	void (__stdcall *adjust_root_matrix)(long object_index, long matrices);
	void (__stdcall *adjust_node_matrices)(long object_index, long node_count, long nodes);
	/* the object's physics was detached */
	void (__stdcall *on_physics_detached)(long object_index);
	/* a sound started playing on the object */
	void (__stdcall *on_sound_started)(long object_index, long sound_tag_index, long sound_index);
	byte unknown80[4];

	/* the definitions whose functions are called, base type first and this one last; NULL ends the list */
	s_object_type_definition *type_hierarchy[16];
	byte unknownc4[4];
};
typedef char assert_object_type_definition_create[(offsetof(s_object_type_definition, create) == 0x2c) ? 1 : -1];
typedef char assert_object_type_definition_hierarchy[(offsetof(s_object_type_definition, type_hierarchy) == 0x84) ? 1 : -1];
typedef char assert_object_type_definition_size[(sizeof(s_object_type_definition) == 0xc8) ? 1 : -1];

/* the data that every object starts with */
struct s_object_common_datum
{
	long definition_index;
	byte unknown04[0xaa - 0x4];
	signed char type;
	byte unknownab[0xb8 - 0xab];
	long platform_index;                  /* the object that carries this one (object_list.cpp) */
	byte unknownbc[0xc0 - 0xbc];
	union
	{
		struct
		{
			word : 1;
			word was_carried_by_platform : 1;
			word carried_by_platform : 1;
			word : 3;
			word physics_active : 1;
			word : 9;
		};
		struct
		{
			byte : 3;
			byte in_object_list : 1;
			byte : 4;
		};
	};
	byte unknownc2[0x12a - 0xc2];
	short animation_state_offset;         /* NONE when the object has no animation state */
};
typedef char assert_object_common_datum_type[(offsetof(s_object_common_datum, type) == 0xaa) ? 1 : -1];
typedef char assert_object_common_datum_platform[(offsetof(s_object_common_datum, platform_index) == 0xb8) ? 1 : -1];
typedef char assert_object_common_datum_size[(sizeof(s_object_common_datum) == 0x12c) ? 1 : -1];

/* an element of the object header data (g_object_headers) */
struct s_object_header_datum
{
	short identifier;
	byte flags;                           /* 1: active; 2: awake; 0x10: to be deleted at the end of the tick */
	byte type;
	byte unknown04[4];
	s_object_common_datum *object;
};
typedef char assert_object_header_datum_size[(sizeof(s_object_header_datum) == 0xc) ? 1 : -1];

// The low half of the index selects the header that points to the object.
#define OBJECT_DATUM_GET(object_index) (((s_object_header_datum *)g_object_headers->data)[(object_index) & 0xffff].object)
#define OBJECT_TYPE_DEFINITION_FOR(object_index) (g_object_type_definition_table[OBJECT_DATUM_GET(object_index)->type])

/* Lets each of the object's types adjust the node orientations sampled from its animation. */
void __fastcall object_dispatch_adjust_node_orientations(
	long object_index, long node_mask, long node_count, long orientations);

/* Lets each of the object's types adjust its finished node matrices. */
void __fastcall object_dispatch_adjust_node_matrices(long object_index, long node_count, long nodes);

/* Tells each of the object's types that its physics was detached. */
void __fastcall object_dispatch_physics_detached(long object_index);

/* Tells each of the object's types that a sound started playing on it. */
void __fastcall object_dispatch_sound_started(long object_index, long sound_tag_index, long sound_index);

/* Tells each of the object's types that it was moved to a position and orientation. */
void __fastcall object_dispatch_moved(long object_index, long position, long forward, long up);

#endif
