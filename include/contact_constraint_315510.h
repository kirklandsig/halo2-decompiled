#ifndef CONTACT_CONSTRAINT_315510_H
#define CONTACT_CONSTRAINT_315510_H
#include "lane_b_constraint_leaves.h"

// Owned contact arrays use allocator tag 0x12; the capacity's sign bit means
// that storage belongs to someone else and must not be released here.
// Concrete array types keep their destructors inline with this compiler.
#define CONTACT_ARRAY_315510(name, type) \
struct name { \
	type *data; \
	long size, capacity_and_flags; \
	__forceinline ~name() { \
		if (!(capacity_and_flags & 0x80000000)) \
		{ \
			type *block = data; \
			g_memory_2d88a0->release_block(block, \
				(capacity_and_flags & 0x7fffffff) * sizeof(type), 0x12); \
		} \
	} \
}
#if GAME_BUILD
// For the console's own whole program, whose unwind table (0x460a60) names
// these types' destructors; the port frees the same arrays with either form.
#include "contact_array_storage.h"
typedef c_contact_id_storage contact_ids_315510;
typedef c_contact_point_storage contact_points_315510;
typedef char assert_contact_point_stride[sizeof(lane_b_contact_point) == 0x20 ? 1 : -1];
#else
CONTACT_ARRAY_315510(contact_ids_315510, unsigned char);
CONTACT_ARRAY_315510(contact_points_315510, lane_b_contact_point);
#endif
CONTACT_ARRAY_315510(contact_properties_315510, lane_b_contact_property);
#undef CONTACT_ARRAY_315510

class __declspec(novtable) c_havok_contact_constraint : public lane_a_constraint
{
public:
	unsigned long unknown1c;
	contact_ids_315510 ids;
	unsigned char unknown2c[8];
	contact_points_315510 points;
	union { float scale_a; void const *velocity; } modifier;
	float scale_b;
	unsigned char unknown48[8];
	__declspec(align(16)) lane_b_contact_solver_data solver_data;
	contact_properties_315510 properties;
	lane_b_contact_property inline_properties[4];
	__forceinline c_havok_contact_constraint() {}
	virtual ~c_havok_contact_constraint();
	virtual void *v3() { return 0; }
	// Contact prototypes use the empty listener operation in the secondary table.
	virtual void event_2(hkEntity *entity) { lane_a_constraint_interface::event_2(entity); }
	virtual lane_a_solver_result *runtime() { return 0; }
	virtual long result_count() const { return 0; }
	virtual s_havok_matrix_comparison_result valid() const { return true; }
	virtual long kind() const { return 11; }
	virtual void build(lane_a_solver_input const *, lane_a_solver_output *) = 0;
	virtual void info(lane_a_constraint_info *) const = 0;
};

// Concrete contact storage shares the existing out-of-line array teardown.
class c_havok_default_contact_constraint : public c_havok_contact_constraint
{
public:
	c_havok_default_contact_constraint();
	virtual void build(lane_a_solver_input const *input, lane_a_solver_output *output);
	virtual void info(lane_a_constraint_info *output) const;
};

// Both concrete modifiers share this out-of-line teardown wrapper.
class __declspec(novtable) c_havok_modified_contact_base : public c_havok_default_contact_constraint
{
public:
	virtual ~c_havok_modified_contact_base();
	virtual void build(lane_a_solver_input const *, lane_a_solver_output *) = 0;
};
class c_havok_velocity_bias_contact : public c_havok_modified_contact_base
{
public:
	c_havok_velocity_bias_contact();
	virtual void build(lane_a_solver_input const *, lane_a_solver_output *);
	virtual void info(lane_a_constraint_info *) const;
};
class c_havok_mass_scaled_contact : public c_havok_modified_contact_base
{
public:
	c_havok_mass_scaled_contact();
	virtual void build(lane_a_solver_input const *, lane_a_solver_output *);
	virtual void info(lane_a_constraint_info *) const;
};
#endif
