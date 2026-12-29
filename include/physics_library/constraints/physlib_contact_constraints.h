/* The solver keeps touching bodies apart. A contact can also change how their masses affect the
   response or carry one body along a moving surface. */

#ifndef PHYSLIB_CONTACT_CONSTRAINTS_H
#define PHYSLIB_CONTACT_CONSTRAINTS_H

#include "physlib_contact_constraint_sizes.h"
#include "layout_checks.h"

enum
{
	_physlib_constraint_kind_contact = 11
};

/* Declares an array that frees its storage, with the usage tag 0x12, when it is destroyed. The sign bit of
   the capacity marks storage that the array does not own and so does not free. A macro and not a template,
   because the destructors have to be inline to match the original's code. */
#define PHYSLIB_DECLARE_CONTACT_ARRAY(name, type) \
struct name { \
	type *data; \
	long size; \
	long capacity_and_flags; \
	__forceinline ~name() { \
		if (!(capacity_and_flags & k_physlib_array_unowned_flag)) \
		{ \
			type *block = data; \
			g_physlib_block_allocator->release_block(block, \
				(capacity_and_flags & k_physlib_array_capacity_mask) * sizeof(type), \
				k_physlib_array_block_tag); \
		} \
	} \
}
#if GAME_BUILD
/* These arrays share storage with the update view in physlib_contact_constraint_sizes.h.
   The original's unwind table refers to the array destructors. Keep the two forms for matching. */
#include "contact_array_storage.h"
typedef c_contact_id_storage s_physlib_contact_id_slots;
typedef c_contact_point_storage s_physlib_contact_point_array;
CHECK_SIZE(s_physlib_solver_contact_point, 0x20);
#else
PHYSLIB_DECLARE_CONTACT_ARRAY(s_physlib_contact_id_slots, unsigned char);
PHYSLIB_DECLARE_CONTACT_ARRAY(s_physlib_contact_point_array, s_physlib_solver_contact_point);
#endif
PHYSLIB_DECLARE_CONTACT_ARRAY(contact_property_array, s_physlib_contact_property);
#undef PHYSLIB_DECLARE_CONTACT_ARRAY

/* The constraint maps IDs to point slots, with 0xff for a free ID. IDs and properties start in
   inline storage. Modified contacts store either two inverse mass scales or a velocity and its sign. */
class __declspec(novtable) c_physlib_contact_constraint : public c_physlib_constraint
{
public:
	unsigned long unknown1c;
	s_physlib_contact_id_slots ids;
	unsigned char inline_ids[k_physlib_contact_id_slots];
	s_physlib_contact_point_array points;
	union
	{
		float scale_a;
		void const *velocity;
	} modifier;
	float scale_b;
	unsigned char unknown48[8];
	__declspec(align(16)) s_physlib_contact_solver_data solver_data;
	contact_property_array properties;
	s_physlib_contact_property inline_properties[k_physlib_contact_property_slots];

	__forceinline c_physlib_contact_constraint() {}
	virtual ~c_physlib_contact_constraint();
	virtual void *get_type_descriptor() { return 0; }
	/* Contacts ignore the notification that a body is leaving the world.
	   A joint asks its owning island to remove it on the same event. */
	virtual void on_entity_removed(c_physlib_entity_view *entity) { s_physlib_constraint_interface::on_entity_removed(entity); }
	virtual s_physlib_solver_result *runtime() { return 0; }
	virtual long result_count() const { return 0; }
	virtual s_physlib_bool_result valid() const { return true; }
	virtual long kind() const { return _physlib_constraint_kind_contact; }
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output) = 0;
	virtual void info(s_physlib_constraint_info *output) const = 0;
};

/* The plain contact reserves a normal row per point and two friction rows. A second point adds
   space for turning friction. The builder skips all friction rows unless mean friction times total
   impulse is positive. The base destructor releases the arrays. */
class c_physlib_default_contact_constraint : public c_physlib_contact_constraint
{
public:
	c_physlib_default_contact_constraint();
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output);
	virtual void info(s_physlib_constraint_info *output) const;
};

/* The base of the two modified contacts, which share its destructor. */
class __declspec(novtable) c_physlib_modified_contact_base : public c_physlib_default_contact_constraint
{
public:
	virtual ~c_physlib_modified_contact_base();
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output) = 0;
};

/* Uses body A's surface velocity property and the stored sign to bias both friction rows.
   The solver ignores the stored velocity pointer and skips the bias if there are no friction rows. */
class c_physlib_velocity_bias_contact : public c_physlib_modified_contact_base
{
public:
	c_physlib_velocity_bias_contact();
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output);
	virtual void info(s_physlib_constraint_info *output) const;
};

/* Scales both bodies' inverse mass and inverse inertia while building and solving this contact.
   Restores the original values after the contact is built and again after it is solved. */
class c_physlib_mass_scaled_contact : public c_physlib_modified_contact_base
{
public:
	c_physlib_mass_scaled_contact();
	virtual void build(s_physlib_solver_input const *input, s_physlib_solver_output *output);
	virtual void info(s_physlib_constraint_info *output) const;
};

#endif
