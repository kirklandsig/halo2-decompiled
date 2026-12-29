/* The base of the saved settings (the description) of a deactivator. A deactivator decides when a resting body
   can sleep. The shared deactivator keeps bodies awake and needs no settings, so this base is empty.
   The motion deactivator adds a squared radius and strict and relaxed motion limits to this base. */

#ifndef PHYSLIB_DEACTIVATOR_DESCRIPTION_H
#define PHYSLIB_DEACTIVATOR_DESCRIPTION_H

/* Memory allocation tag passed to the physics allocator for deactivator blocks. */
#define k_physlib_deactivator_tag 0x26

/* The type registry constructs this base in place without writing any fields. */
struct s_physlib_shared_deactivator_description
{
	s_physlib_shared_deactivator_description();
};

#endif
