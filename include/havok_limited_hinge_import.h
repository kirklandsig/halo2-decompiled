/* Restore hinge settings and priority while keeping the current bodies. Both imports keep the settings
   even when validation fails. */

#ifndef HAVOK_LIMITED_HINGE_IMPORT_H
#define HAVOK_LIMITED_HINGE_IMPORT_H

class c_havok_limited_hinge;
struct s_havok_limited_hinge_description;
class c_havok_hinge;
struct s_havok_hinge_description;

/* Restore the limited hinge settings and priority while keeping both bodies.
   Reset the previous angle to zero before the solver next checks for a crossing of plus or minus pi. */
void __cdecl havok_import_limited_hinge(
	c_havok_limited_hinge *object, s_havok_limited_hinge_description const *description);
void __cdecl havok_import_hinge(c_havok_hinge *object, s_havok_hinge_description const *description);

#endif
