// The shapes of one body that moves. The game makes a new list of them that looks ahead along the way of the body, and
// it has places for 32. A physics model can put more into one body.

#include "../../../src/havok_component_shape_sweeps.cpp"
#include "../network_limits/limits.h"

enum { PLACES = 32 };

/* A shape that the body is made of, and one that the game makes for it. The key of a list's shape is its number. */
class c_test_shape : public c_extent_shape
{
public:
	long references;
	virtual long shape_kind() { return _havok_shape_type_sphere; }
};
class c_test_list : public c_extent_shape
{
public:
	long references, count;
	c_test_shape shape;
	virtual long shape_kind() { return _havok_shape_type_list; }
	virtual long first_key() { return 0; }
	virtual long next_key(long key) { return key + 1 < count ? key + 1 : NONE; }
	virtual c_extent_shape *child(long, void *) { return &shape; }
};
class c_test_memory : public c_havok_allocator
{
	virtual void *allocate(long, long) { return NULL; }
	virtual void deallocate(void *) {}
	virtual void *allocate_aligned(long, long, long) { return NULL; }
	virtual void deallocate_aligned(void *) {}
	virtual void *allocate_block(long, long) { static __m128 block[8]; return block; }
	virtual void release(void *, long, long) {}
};

c_havok_block_release_view *g_havok_memory_allocator;
real g_havok_contact_margin;
s_game_time_globals *g_game_time_globals;
static c_test_shape made;
static long made_count, listed, notes;

void port_game_note(char const *) { notes++; }
real __stdcall havok_shape_get_dimensions(c_extent_shape *, real *minimum, real *maximum)
{
	return *minimum = *maximum = 1.0f;
}
bool __fastcall havok_shape_is_convex(hkShape const *) { return true; }
c_havok_swept_shape *__fastcall havok_shape_create_swept_child(long, void *, real)
{
	made_count++;
	((c_havok_reference_counted *)&made)->reference_count = 100;
	return (c_havok_swept_shape *)&made;
}
c_physics_shape_list::c_physics_shape_list(c_havok_reference_counted **shapes, long count)
{
	listed = 0;
	for (long i = 0; i < count; i++)
		listed += shapes[i] == (c_havok_reference_counted *)&made;
}

/* Returns the number of shapes in the new list for a body with count shapes.
   Returns NONE if the number of shapes in the list differs from the number the game makes. */
static long shapes_of(long count)
{
	static c_test_list list;

	list.count = count;
	made_count = notes = 0;
	((s_havok_sweep_builder *)&list)->havok_shape_build_swept_tree(&list, NULL, 1.0f);
	return listed == made_count ? listed : NONE;
}

static void port_test(void)
{
	static s_game_time_globals time;
	static c_test_memory memory;

	g_game_time_globals = &time;
	g_havok_memory_allocator = (c_havok_block_release_view *)&memory;
	limit_check(shapes_of(1) == 1 && shapes_of(4) == 4 && notes == 0, "a body gets all of its shapes");
	limit_check(shapes_of(PLACES) == PLACES && notes == 0, "32 of them");
	limit_check(shapes_of(PLACES + 1) == PLACES && notes == 1, "the 33rd is left out, and the game says so");
	limit_check(shapes_of(200) == PLACES && notes == 1, "of 200 the first 32 stay");
}
