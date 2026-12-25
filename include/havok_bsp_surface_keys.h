/* The base classes that the game gives to its physics shapes and to other counted objects of the physics
   library, and s_collision_model_lookup, which finds the collision model of an object. */

#ifndef HAVOK_BSP_SURFACE_KEYS_H
#define HAVOK_BSP_SURFACE_KEYS_H

#include "base_definitions.h"
#include "globals.h"

class c_havok_type_descriptor;
extern c_havok_type_descriptor g_havok_base_type_descriptor;

/* An object with a reference count. The low 15 bits of size_and_flags are the size of its memory; the top bit is set
   while the object has a name in the registry of names. */
struct c_havok_counted_object_base
{
	virtual ~c_havok_counted_object_base() {}
	word size_and_flags;
	word reference_count;

	static __forceinline void __cdecl operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block, ((c_havok_counted_object_base *)block)->size_and_flags, 0x10);
	}
};

/* Setting a null name removes the object from the name registry. */
struct c_havok_object_base : c_havok_counted_object_base
{
	c_havok_object_base() {}
	c_havok_object_base(unsigned short references) { reference_count = references; }

	virtual ~c_havok_object_base()
	{
		if (size_and_flags & 0x8000)
		{
			size_and_flags &= 0x7fff;
			set_name(0);
		}
	}

	virtual unsigned int copy_name(char *buffer, unsigned int size);
	virtual void set_name(char const *name);
	virtual void *get_type_descriptor() { return &g_havok_base_type_descriptor; }
	virtual void add_referenced_object(dword unused) {}
};

struct s_tag_ref_data;

/* The object supplies a permutation for each region and a transform for each node. */
struct s_collision_model_lookup
{
	long object_index;
	s_tag_ref_data *model_definition;
	s_tag_ref_data *collision_model_definition;
	void *region_permutations;
	void *matrices_by_node;

	bool initialize(long object_index);
};

struct s_table;
/* A negative permutation skips the region and the key packs node, BSP, permutation and region from low byte to high. */
struct s_collision_model_bsp_iterator
{
	s_table *collision_model;
	signed char region_permutations[16];
	union
	{
		dword bsp_key;
		struct
		{
			byte node_index;
			byte bsp_index;
			byte permutation_index;
			byte region_index;
		};
	};
	void *current_bsp;

	bool advance();
};

struct s_table_holder;
struct s_mix_output;
struct s_mix_source;
struct s_surface_key_array;

/* Returns the collision BSP at a position of s_collision_model_bsp_iterator. The lowest byte, the node, is not needed for
   that. */
void *__fastcall collision_model_object_resolve_bsp_key(s_table_holder *holder, dword position);

/* Maps the selected permutations of up to 16 model regions to collision regions for s_collision_model_bsp_iterator. */
void __fastcall collision_model_bsp_iterator_initialize(
	dword collision_model, s_mix_output *iterator, s_mix_source *model_definition, signed char *region_permutations);

/* Whole instances always count. Breakable surfaces must be intact. Scenery needs a mapped object with the
   selected permutation and no pending deletion (header flag 0x10). The owner is unused. */
bool __fastcall havok_surface_key_is_active(void const *owner, dword key);

/* Takes the keys of things that are not there at the moment out of the list. The others keep their order. */
void __fastcall havok_bsp_filter_surface_keys(s_surface_key_array *array, void *owner);

/* Builds the empty shape in the caller's storage. */
c_havok_object_base *__fastcall surface_empty_shape(void *storage);

#endif
