/* Restore hinge settings and priority while keeping the current bodies. Both imports keep the settings
   even when validation fails. */

#ifndef PHYSLIB_LIMITED_HINGE_IMPORT_H
#define PHYSLIB_LIMITED_HINGE_IMPORT_H

class c_physlib_limited_hinge;
struct s_physlib_limited_hinge_description;
class c_physlib_hinge;
struct s_physlib_hinge_description;

/* The limited hinge import also resets the previous angle to zero. The solver saves the hinge angle
   at each step to detect crossings of plus or minus pi. */
void __cdecl physlib_import_limited_hinge(
	c_physlib_limited_hinge *object, s_physlib_limited_hinge_description const *description);
void __cdecl physlib_import_hinge(c_physlib_hinge *object, s_physlib_hinge_description const *description);

#endif
