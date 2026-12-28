/* The base of the saved settings (the description) of a deactivator. A deactivator decides when a resting body
   can sleep. The shared deactivator keeps bodies awake and needs no settings, so this base is empty.
   The motion deactivator adds a squared radius and strict and relaxed motion limits to this base. */

#ifndef HAVOK_DEACTIVATOR_DESCRIPTION_H
#define HAVOK_DEACTIVATOR_DESCRIPTION_H

/* Memory allocation tag passed to the physics allocator for deactivator blocks. */
#define k_havok_deactivator_tag 0x26

/* The type registry constructs this base in place without writing any fields. */
struct s_havok_shared_deactivator_description
{
	s_havok_shared_deactivator_description();
};

#endif
