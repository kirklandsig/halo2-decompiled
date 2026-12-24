// @flags /O2 /GL-
// Havok (third-party physics library): two spheres reported as a pair when
// their centres are closer than the sum of their radii, as a method and as a
// free function, each bracketed by two marks in the timing stream.
#include "sphere_pair_2ef970.h"
#include "timer_mark_2ebc80.h"
#include <xmmintrin.h>
#include "agent_table_2e5d50.h"

struct s_havok_sphere_overlap_shape
{
	char unknown0[0xc];
	float radius;
};

struct s_havok_sphere_overlap_motion
{
	char unknown0[0x50];
	__m128 position;
};

struct s_havok_sphere_overlap_body
{
	s_havok_sphere_overlap_shape const *shape;
	long key;
	s_havok_sphere_overlap_motion const *motion;
};

class c_havok_sphere_overlap_collector
{
public:
	virtual void slot_0() {}
	virtual void add_pair(s_havok_sphere_overlap_body const *a, s_havok_sphere_overlap_body const *b) {}
};



// whether two spheres overlap: the squared distance of their centres against
// the squared sum of their radii
__forceinline bool havok_spheres_overlap(s_havok_sphere_overlap_body const *a, s_havok_sphere_overlap_body const *b)
{
	__m128 const offset = _mm_sub_ps(b->motion->position, a->motion->position);
	__m128 const squares = _mm_mul_ps(offset, offset);
	float distance_squared;
	_mm_store_ss(&distance_squared, _mm_add_ss(_mm_shuffle_ps(squares, squares, 0xaa), _mm_add_ss(_mm_shuffle_ps(squares, squares, 0x55), squares)));
	float const radius = a->shape->radius + b->shape->radius;
	return distance_squared < radius * radius;
}

// @retail 0x2efc80
void c_havok_sphere_pair_agent::get_penetrations(s_havok_sphere_overlap_body const *a, s_havok_sphere_overlap_body const *b, void const *input, c_havok_sphere_overlap_collector *collector)
{
	timer_add_2ebc80("TtSphereSphere");
	if (havok_spheres_overlap(a, b))
	{
		collector->add_pair(a, b);
	}
	timer_add_2ebc80("Et");
}

// Reports two spheres whose centers are closer than the sum of their radii.
// @retail 0x2efd50
void __cdecl havok_sphere_sphere_penetrations(s_havok_sphere_overlap_body const *a, s_havok_sphere_overlap_body const *b, void const *input, c_havok_sphere_overlap_collector *collector)
{
	timer_add_2ebc80("TtSphereSphere");
	if (havok_spheres_overlap(a, b))
	{
		collector->add_pair(a, b);
	}
	timer_add_2ebc80("Et");
}

struct s_havok_sphere_contact_body;
struct s_havok_sphere_overlap_body;
class c_havok_sphere_contact_collector;
class c_havok_sphere_overlap_collector;
class c_havok_sphere_pair_agent;
struct s_havok_sphere_contact_input;
c_havok_sphere_pair_agent *__cdecl havok_sphere_sphere_agent_create(long arg_0, long arg_1, long arg_2, long value);
void __cdecl havok_sphere_sphere_penetrations(s_havok_sphere_overlap_body const *a, s_havok_sphere_overlap_body const *b, void const *input, c_havok_sphere_overlap_collector *collector);
void __cdecl havok_sphere_sphere_closest_points(s_havok_sphere_contact_body const *a, s_havok_sphere_contact_body const *b, s_havok_sphere_contact_input const *input, c_havok_sphere_contact_collector *collector);
void __cdecl havok_pair_linear_cast(void const *a, void const *b, void const *input, void *collector, void *second_collector);

// registers handlers for pairs of shape types, each pair both ways round
// where the pair differs
// @retail 0x2efe20
void __cdecl havok_sphere_sphere_agent_register(s_havok_collision_dispatcher *table)
{
	s_havok_agent_callbacks handlers;
	handlers.handler[0] = (handler_2e5d50)havok_sphere_sphere_agent_create;
	handlers.handler[1] = (handler_2e5d50)havok_sphere_sphere_penetrations;
	handlers.handler[2] = (handler_2e5d50)havok_sphere_sphere_closest_points;
	handlers.handler[3] = (handler_2e5d50)havok_pair_linear_cast;
	table->havok_agent_table_register_pair(&handlers, 4, 4);
}
