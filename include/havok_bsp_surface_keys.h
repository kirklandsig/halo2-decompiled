/* The base classes that the game gives to its physics shapes and to other counted objects of the physics
   library, and s_lookup, which finds the collision model of an object. */

#ifndef HAVOK_BSP_SURFACE_KEYS_H
#define HAVOK_BSP_SURFACE_KEYS_H

#include "base_definitions.h"
#include "globals.h"

class c_havok_type_descriptor;
extern c_havok_type_descriptor g_havok_base_type_descriptor;

/* An object with a reference count. The low 15 bits of flags are the size of its memory; the top bit is set
   while the object has a name in the registry of names. */
struct c_b
{
	virtual ~c_b() {}
	word flags;
	word reference_count;

	static __forceinline void __cdecl operator delete(void *block)
	{
		/* This gives the memory back, although the allocator's function is named allocate. */
		g_havok_memory_allocator->allocate((long)block, ((c_b *)block)->flags, 0x10);
	}
};

/* A counted object that can have a name: v1 copies it into the buffer and returns its length, v2 sets it or,
   with 0, takes it away. v3 returns the descriptor of the object's type. */
struct c_a : c_b
{
	c_a() {}
	c_a(unsigned short references) { reference_count = references; }

	virtual ~c_a()
	{
		if (flags & 0x8000)
		{
			flags &= 0x7fff;
			v2(0);
		}
	}

	virtual unsigned int v1(char *buffer, unsigned int size);
	virtual void v2(char const *name);
	virtual void *v3() { return &g_havok_base_type_descriptor; }
	virtual void v4(dword unused) {}
};

struct s_tag_ref_data;

/* The collision model of an object: tag_a is its model, tag_b the collision model, region_permutations the permutation
   of each region and matrices_by_node the transforms of the nodes. */
struct s_lookup
{
	long handle;
	s_tag_ref_data *tag_a;
	s_tag_ref_data *tag_b;
	void *region_permutations;
	void *matrices_by_node;

	bool initialize(long handle);
};

struct s_table_holder;
struct s_mix_output;
struct s_mix_source;
struct s_surface_key_array;

/* Returns the collision BSP at a position of s_iterator. The lowest byte, the node, is not needed for
   that. */
void *__fastcall collision_model_object_resolve_bsp_key(s_table_holder *holder, dword position);

/* Maps the selected permutations of up to 16 model regions to collision regions for s_iterator. */
void __fastcall collision_model_bsp_iterator_initialize(
	dword id, s_mix_output *output, s_mix_source *source, signed char *indices);

/* Whole instances always count. Breakable surfaces must be intact. Scenery needs a mapped object with the
   selected permutation and no pending deletion (header flag 0x10). The owner is unused. */
bool __fastcall havok_surface_key_is_active(void const *owner, dword key);

/* Takes the keys of things that are not there at the moment out of the list. The others keep their order. */
void __fastcall havok_bsp_filter_surface_keys(s_surface_key_array *array, void *owner);

/* Builds the empty shape in the caller's storage. */
c_a *__fastcall surface_empty_shape(void *storage);

#endif
