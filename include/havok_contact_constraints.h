#ifndef HAVOK_CONTACT_CONSTRAINTS_H
#define HAVOK_CONTACT_CONSTRAINTS_H
// Havok (third-party physics library): the constraint that keeps two touching bodies apart. It holds the
// contact points of the pair, with a plain form and two modified ones: scaled masses and an added velocity.
#include "havok_constraint_aggregate.h"

// Declares an array that frees its storage, with the usage tag 0x12, when it is destroyed. The sign bit of
// the capacity marks storage that the array does not own and so does not free. A macro and not a template,
// because the destructors have to be inline to match the original's code.
#define HAVOK_DECLARE_CONTACT_ARRAY(name, type) \
struct name { \
	type *data; \
	long size, capacity_and_flags; \
	__forceinline ~name() { \
		if (!(capacity_and_flags & 0x80000000)) \
		{ \
			type *block = data; \
			g_havok_block_allocator->release_block(block, \
				(capacity_and_flags & 0x7fffffff) * sizeof(type), 0x12); \
		} \
	} \
}
#if GAME_BUILD
// The whole game uses these named types, because the original's unwind table refers to their destructors. The
// PC version works with either form.
#include "contact_array_storage.h"
typedef c_contact_id_storage s_havok_contact_id_slots;
typedef c_contact_point_storage s_havok_contact_point_array;
typedef char assert_contact_point_stride[sizeof(s_havok_solver_contact_point) == 0x20 ? 1 : -1];
#else
HAVOK_DECLARE_CONTACT_ARRAY(s_havok_contact_id_slots, unsigned char);
HAVOK_DECLARE_CONTACT_ARRAY(s_havok_contact_point_array, s_havok_solver_contact_point);
#endif
HAVOK_DECLARE_CONTACT_ARRAY(contact_property_array, s_havok_contact_property);
#undef HAVOK_DECLARE_CONTACT_ARRAY

// ids gives the index of a point for its contact id, and 0xff marks a free id. The ids start in inline_ids
// and the properties in inline_properties. modifier and scale_b belong to the modified contacts: the inverse
// mass scales of the two bodies, or a velocity and its sign.
class __declspec(novtable) c_havok_contact_constraint : public c_havok_constraint
{
public:
	unsigned long unknown1c;
	s_havok_contact_id_slots ids;
	unsigned char inline_ids[8];
	s_havok_contact_point_array points;
	union { float scale_a; void const *velocity; } modifier;
	float scale_b;
	unsigned char unknown48[8];
	__declspec(align(16)) s_havok_contact_solver_data solver_data;
	contact_property_array properties;
	s_havok_contact_property inline_properties[4];
	__forceinline c_havok_contact_constraint() {}
	virtual ~c_havok_contact_constraint();
	virtual void *v3() { return 0; }
	// Does nothing: it calls the interface's own empty function.
	virtual void event_2(hkEntity *entity) { s_havok_constraint_interface::event_2(entity); }
	virtual s_havok_solver_result *runtime() { return 0; }
	virtual long result_count() const { return 0; }
	virtual s_havok_matrix_comparison_result valid() const { return true; }
	virtual long kind() const { return 11; }
	virtual void build(s_havok_solver_input const *, s_havok_solver_output *) = 0;
	virtual void info(s_havok_constraint_info *) const = 0;
};

// The plain contact. c_havok_contact_constraint's destructor frees its arrays.
class c_havok_default_contact_constraint : public c_havok_contact_constraint
{
public:
	c_havok_default_contact_constraint();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	virtual void info(s_havok_constraint_info *output) const;
};

// The base of the two modified contacts, which share its destructor.
class __declspec(novtable) c_havok_modified_contact_base : public c_havok_default_contact_constraint
{
public:
	virtual ~c_havok_modified_contact_base();
	virtual void build(s_havok_solver_input const *, s_havok_solver_output *) = 0;
};

// Adds a velocity that body_a carries (its property 0x2003) to the friction rows.
class c_havok_velocity_bias_contact : public c_havok_modified_contact_base
{
public:
	c_havok_velocity_bias_contact();
	virtual void build(s_havok_solver_input const *, s_havok_solver_output *);
	virtual void info(s_havok_constraint_info *) const;
};

// Scales the inverse masses of the two bodies while the rows of this contact are solved.
class c_havok_mass_scaled_contact : public c_havok_modified_contact_base
{
public:
	c_havok_mass_scaled_contact();
	virtual void build(s_havok_solver_input const *, s_havok_solver_output *);
	virtual void info(s_havok_constraint_info *) const;
};
#endif
