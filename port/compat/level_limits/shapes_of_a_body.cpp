// Tests that each list of shapes for collision checks along a moving body's path keeps at most 32 children.
// The builder should take the first 32 children and report the limit once.

#include "../../../src/physics/physlib_component_shape_sweeps.cpp"
#include "../network_limits/limits.h"

enum { PLACES = k_maximum_swept_list_children };

/* The test uses one sphere for all the original children and another for all the shapes
   the game makes for the sweep. Each child's key is its position in the list, starting at zero.
   The field references of c_test_shape holds the place of the game's allocation size and reference count.
   shapes_of sets that count through a cast. */
class c_test_shape : public c_extent_shape
{
public:
	long references;
	virtual long shape_kind() { return _physlib_shape_type_sphere; }
};
class c_test_list : public c_extent_shape
{
public:
	long references, count, next_child_key;
	c_test_shape shape;
	virtual long shape_kind() { return _physlib_shape_type_list; }
	virtual long first_key() { return 0; }
	virtual long next_key(long key) { return key + 1 < count ? key + 1 : NONE; }
	virtual c_extent_shape *child(long key, void *)
	{
		if (key == next_child_key)
			next_child_key++;
		return &shape;
	}
};
class c_test_memory : public c_physlib_allocator
{
	virtual void *allocate(long, long) { return NULL; }
	virtual void deallocate(void *) {}
	virtual void *allocate_aligned(long, long, long) { return NULL; }
	virtual void deallocate_aligned(void *) {}
	virtual void *allocate_block(long, long)
	{
		static __declspec(align(16)) byte block[k_physics_shape_list_size];
		return block;
	}
	virtual void release(void *, long, long) {}
};

c_physlib_block_release_view *g_physlib_memory_allocator;
real g_physlib_contact_margin;
s_game_time_globals *g_game_time_globals;
static c_test_shape made;
static long made_count, listed, notes;

void port_game_note(char const *) { notes++; }
real __stdcall physlib_shape_get_dimensions(c_extent_shape *, real *minimum, real *maximum)
{
	return *minimum = *maximum = 1.0f;
}
bool __fastcall physlib_shape_is_convex(c_physlib_shape_view const *) { return true; }
c_physlib_swept_shape *__fastcall physlib_shape_create_swept_child(long, void *, real)
{
	made_count++;
	return (c_physlib_swept_shape *)&made;
}
c_physics_shape_list::c_physics_shape_list(c_physlib_reference_counted **shapes, long count)
{
	listed = 0;
	for (long i = 0; i < count; i++)
		listed += shapes[i] == (c_physlib_reference_counted *)&made;
}

/* Counts entries in the new list that point to the shared sweep shape.
   Returns NONE unless that count matches both the number of shapes the game makes
   and the number of expected child keys the test sees. The test expects keys in order
   starting at zero. It ignores other keys while waiting for the next one. */
static long shapes_of(long count)
{
	static c_test_list list;

	list.count = count;
	list.next_child_key = 0;
	made_count = listed = notes = 0;
	/* All children share one shape. The builder drops one reference per child. */
	((c_physlib_reference_counted *)&made)->reference_count = (short)(count + 1);
	((s_physlib_sweep_builder *)&list)->physlib_shape_build_swept_tree(&list, NULL, 1.0f);
	return listed == made_count && list.next_child_key == made_count ? listed : NONE;
}

static void port_test(void)
{
	static s_game_time_globals time;
	static c_test_memory memory;

	g_game_time_globals = &time;
	g_physlib_memory_allocator = (c_physlib_block_release_view *)&memory;
	limit_check(shapes_of(1) == 1 && shapes_of(4) == 4 && notes == 0, "a body gets all of its shapes");
	limit_check(shapes_of(PLACES) == PLACES && notes == 0, "32 of them");
	limit_check(shapes_of(PLACES + 1) == PLACES && notes == 1, "the 33rd is left out, and the game says so");
	limit_check(shapes_of(200) == PLACES && notes == 1, "of 200 the first 32 stay");
}
