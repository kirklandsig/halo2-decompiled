/* Defines the table of callbacks that each object kind has and declares the calls that run them for movement,
   animation, physics and sound. A biped, for example, uses the callbacks for objects, then units, then bipeds.
   All these calls follow that order. object_dispatch_sse.h has the calls for creation, scenario placement,
   updates, removal, queries and network entities. object_type_linking.h has those for placement adjustment
   and map structures. */

#ifndef OBJECT_DISPATCH_H
#define OBJECT_DISPATCH_H

#include "object_kinds.h"
#include "base_definitions.h"
#include "object_datum.h"
#include "globals.h"
#include "object_tag_definitions.h"
#include <stddef.h>
#include "layout_checks.h"

enum { k_object_type_hierarchy_size = 16 };

/* An object type: its name, data size, place in the scenario and callbacks. There is one definition for each
   concrete type and one for each base type ("object", "unit", "item", "device").
   Dispatch visits base types first and skips NULL callbacks. Creation stops on failure. Visibility and
   function queries stop at the first answer.
   Per-object callbacks take the object index first. adjust_placement runs before allocation and takes the
   placement alone.
   Several files use their own layouts for this table. For example, object_base_type.cpp takes the callbacks
   as a pointer array (s_object_base_type_definition), and garbage.cpp groups the slots that it leaves empty
   (s_garbage_type_definition_view). */
struct s_object_type_definition
{
	char const *name;  /* "object", "unit", "biped", ... */
	union
	{
		long group_tag;  /* 'obje', 'unit', 'bipd', ... */
		dword group_tag_bits;
	};
	word datum_size;  /* fixed bytes before the variable blocks */
	short scenario_datums_offset;  /* byte offset of the placement block in the scenario, or NONE */
	short scenario_palette_offset;  /* byte offset of the palette block in the scenario, or NONE */
	short scenario_datum_size;  /* bytes per placement */
	union
	{
		/* The span covers all callbacks before create. Several types use it to size their tables. */
		byte callbacks_before_create[0x2c - 0x10];
		struct
		{
			void (*initialize)(void);
			void (*dispose)(void);
			void (*map_begin)(void);
			void (*map_end)(void);
			void (__stdcall *on_structure_loaded)(long object_index);
			void (__stdcall *on_structure_unloading)(long object_index);
			void (__stdcall *adjust_placement)(void *placement);
		};
	};

	/* Sets up the new object for this type and returns true on success.
	   A false result tells the caller to undo creation. The last two arguments are the addresses
	   of the placement and a flag the type can set to report a memory shortage. */
	bool (__stdcall *create)(long object_index, long placement, long out_of_memory_address);
	/* places the object from its scenario datum */
	void (__stdcall *place)(long object_index, long scenario_datum);
	/* Devices release their private power and position groups here (device_release_groups). */
	void (__stdcall *release_groups)(long object_index);
	/* Lets the type finish setting up the new object after it enters the physics world.
	   The base type creates the objects specified by the model variant. */
	void (__stdcall *finish_creation)(long object_index);
	void (__stdcall *remove_object)(long object_index);
	/* Updates the object for this tick and returns true if it must stay awake. */
	bool (__stdcall *update)(long object_index);
	/* Runs the second update of a tick after physics and any rebuild of the node matrices. */
	void (__stdcall *late_update)(long object_index);
	/* Tests cluster visibility and returns true if the machine has portals to test.
	   Only machines are asked. clusters points to a bit vector. visible points to a bool that the
	   caller initializes to false. The machine sets it to true if either side of a portal is visible. */
	bool (__stdcall *test_cluster_visibility)(long object_index, long clusters, long visible);
	/* Looks up the named function value and returns true if this type recognizes the name.
	   A recognized function can be off. *enabled tells whether it is on. */
	bool (__stdcall *query_function_value)(long object_index, long name, real *value, bool *enabled);
	/* Tell the type when the object gains or loses the simulation entity that shares its state
	   over the network. Both callbacks run while the object still holds the entity index. */
	void (__stdcall *attach_simulation_entity)(long object_index);
	void (__stdcall *detach_simulation_entity)(long object_index);
	/* Tell every object which object or player is being removed so it can drop its references. */
	void (__stdcall *on_object_removed)(long object_index, long deleted_object_index);
	void (__stdcall *on_player_removed)(long object_index, long player_index);
	/* Ignores all three arguments in the unit table. The purpose of this callback is unknown. */
	void (__stdcall *unknown_callback_60)(long, long, long);
	/* Handles the destruction of the object's parent by damage and returns true if the caller
	   should skip notifying this object's own children. */
	bool (__stdcall *on_parent_destroyed)(long object_index);
	/* The type can adjust the proposed position and axes before the move. Omitted vectors have address zero. */
	void (__stdcall *adjust_move)(long object_index, long position, long forward, long up);
	/* Adjusts the sampled node orientations before pose blending. The root callback then adjusts
	   the first matrix before the game builds the other node matrices. The last callback can
	   change the finished array of matrices. */
	void (__stdcall *adjust_node_orientations)(long object_index, long node_mask, long node_count,
		long orientations);
	void (__stdcall *adjust_root_matrix)(long object_index, long matrices);
	void (__stdcall *adjust_node_matrices)(long object_index, long node_count, long nodes);
	/* Tells the type that the object's physics has been detached. */
	void (__stdcall *on_physics_detached)(long object_index);
	/* Tells the type which sound starts playing on the object.
	   sound_tag_index identifies the definition and sound_index identifies the playing sound. */
	void (__stdcall *on_sound_started)(long object_index, long sound_tag_index, long sound_index);
	/* Ignores its argument in every table that supplies this callback. Its purpose is unknown. */
	void (__stdcall *callback_80)(dword);

	/* base type first and this type last, followed by NULL */
	s_object_type_definition *type_hierarchy[k_object_type_hierarchy_size];
	s_object_type_definition *next;  /* next type in g_object_type_list, NULL at the end */
};
CHECK_OFFSET(s_object_type_definition, group_tag_bits, 0x4);
CHECK_OFFSET(s_object_type_definition, datum_size, 0x8);
CHECK_OFFSET(s_object_type_definition, initialize, 0x10);
CHECK_OFFSET(s_object_type_definition, dispose, 0x14);
CHECK_OFFSET(s_object_type_definition, map_begin, 0x18);
CHECK_OFFSET(s_object_type_definition, map_end, 0x1c);
CHECK_OFFSET(s_object_type_definition, on_structure_loaded, 0x20);
CHECK_OFFSET(s_object_type_definition, on_structure_unloading, 0x24);
CHECK_OFFSET(s_object_type_definition, adjust_placement, 0x28);
CHECK_OFFSET(s_object_type_definition, next, 0xc4);
CHECK_OFFSET(s_object_type_definition, scenario_datums_offset, 0xa);
CHECK_OFFSET(s_object_type_definition, scenario_palette_offset, 0xc);
CHECK_OFFSET(s_object_type_definition, scenario_datum_size, 0xe);
CHECK_OFFSET(s_object_type_definition, create, 0x2c);
CHECK_OFFSET(s_object_type_definition, type_hierarchy, 0x84);
CHECK_SIZE(s_object_type_definition, 0xc8);

#define OBJECT_TYPE_DEFINITION_FOR(object_index) (g_object_type_definition_table[OBJECT_DATUM_AT(object_index)->signed_object_type])

/* Lets each type adjust the sampled node orientations before pose blending. node_mask is the address of a
   bit vector selecting nodes, or zero for all nodes. orientations is the address of the array. */
void __fastcall object_dispatch_adjust_node_orientations(
	long object_index, long node_mask, long node_count, long orientations);

/* Passes the address of the array of node_count finished matrices to each type for adjustment. */
void __fastcall object_dispatch_adjust_node_matrices(long object_index, long node_count, long nodes);

/* Tells each of the object's types that its physics was detached. */
void __fastcall object_dispatch_physics_detached(long object_index);

/* Tells each of the object's types that a sound started playing on it. */
void __fastcall object_dispatch_sound_started(long object_index, long sound_tag_index, long sound_index);

/* Lets each type adjust the proposed position and axes before the move.
   position, forward and up are addresses, or zero for omitted vectors. */
void __fastcall object_dispatch_adjust_move(long object_index, long position, long forward, long up);

#endif
