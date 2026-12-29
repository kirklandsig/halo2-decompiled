/* The solver keeps touching bodies apart. A contact can also change how their masses affect the
   response or carry one body along a moving surface. */

#ifndef HAVOK_CONTACT_CONSTRAINTS_H
#define HAVOK_CONTACT_CONSTRAINTS_H

#include "havok_contact_constraint_sizes.h"
#include "layout_checks.h"

enum
{
	_havok_constraint_kind_contact = 11
};

/* Declares an array that frees its storage, with the usage tag 0x12, when it is destroyed. The sign bit of
   the capacity marks storage that the array does not own and so does not free. A macro and not a template,
   because the destructors have to be inline to match the original's code. */
#define HAVOK_DECLARE_CONTACT_ARRAY(name, type) \
struct name { \
	type *data; \
	long size; \
	long capacity_and_flags; \
	__forceinline ~name() { \
		if (!(capacity_and_flags & k_havok_array_unowned_flag)) \
		{ \
			type *block = data; \
			g_havok_block_allocator->release_block(block, \
				(capacity_and_flags & k_havok_array_capacity_mask) * sizeof(type), \
				k_havok_array_block_tag); \
		} \
	} \
}
#if GAME_BUILD
/* These arrays share storage with the update view in havok_contact_constraint_sizes.h.
   The original's unwind table refers to the array destructors. Keep the two forms for matching. */
#include "contact_array_storage.h"
typedef c_contact_id_storage s_havok_contact_id_slots;
typedef c_contact_point_storage s_havok_contact_point_array;
CHECK_SIZE(s_havok_solver_contact_point, 0x20);
#else
HAVOK_DECLARE_CONTACT_ARRAY(s_havok_contact_id_slots, unsigned char);
HAVOK_DECLARE_CONTACT_ARRAY(s_havok_contact_point_array, s_havok_solver_contact_point);
#endif
HAVOK_DECLARE_CONTACT_ARRAY(contact_property_array, s_havok_contact_property);
#undef HAVOK_DECLARE_CONTACT_ARRAY

/* The constraint maps IDs to point slots, with 0xff for a free ID. IDs and properties start in
   inline storage. Modified contacts store either two inverse mass scales or a velocity and its sign. */
class __declspec(novtable) c_havok_contact_constraint : public c_havok_constraint
{
public:
	unsigned long unknown1c;
	s_havok_contact_id_slots ids;
	unsigned char inline_ids[k_havok_contact_id_slots];
	s_havok_contact_point_array points;
	union
	{
		float scale_a;
		void const *velocity;
	} modifier;
	float scale_b;
	unsigned char unknown48[8];
	__declspec(align(16)) s_havok_contact_solver_data solver_data;
	contact_property_array properties;
	s_havok_contact_property inline_properties[k_havok_contact_property_slots];

	__forceinline c_havok_contact_constraint() {}
	virtual ~c_havok_contact_constraint();
	virtual void *get_type_descriptor() { return 0; }
	/* Contacts ignore the notification that a body is leaving the world.
	   A joint asks its owning island to remove it on the same event. */
	virtual void on_entity_removed(hkEntity *entity) { s_havok_constraint_interface::on_entity_removed(entity); }
	virtual s_havok_solver_result *runtime() { return 0; }
	virtual long result_count() const { return 0; }
	virtual s_havok_bool_result valid() const { return true; }
	virtual long kind() const { return _havok_constraint_kind_contact; }
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output) = 0;
	virtual void info(s_havok_constraint_info *output) const = 0;
};

/* The plain contact reserves a normal row per point and two friction rows. A second point adds
   space for turning friction. The builder skips all friction rows unless mean friction times total
   impulse is positive. The base destructor releases the arrays. */
class c_havok_default_contact_constraint : public c_havok_contact_constraint
{
public:
	c_havok_default_contact_constraint();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	virtual void info(s_havok_constraint_info *output) const;
};

/* The base of the two modified contacts, which share its destructor. */
class __declspec(novtable) c_havok_modified_contact_base : public c_havok_default_contact_constraint
{
public:
	virtual ~c_havok_modified_contact_base();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output) = 0;
};

/* Uses body A's surface velocity property and the stored sign to bias both friction rows.
   The solver ignores the stored velocity pointer and skips the bias if there are no friction rows. */
class c_havok_velocity_bias_contact : public c_havok_modified_contact_base
{
public:
	c_havok_velocity_bias_contact();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	virtual void info(s_havok_constraint_info *output) const;
};

/* Scales both bodies' inverse mass and inverse inertia while building and solving this contact.
   Restores the original values after the contact is built and again after it is solved. */
class c_havok_mass_scaled_contact : public c_havok_modified_contact_base
{
public:
	c_havok_mass_scaled_contact();
	virtual void build(s_havok_solver_input const *input, s_havok_solver_output *output);
	virtual void info(s_havok_constraint_info *output) const;
};

#endif
