/* These callbacks restore ordinary and limited hinges from saved joint descriptions. */

#ifndef HAVOK_LIMITED_HINGE_IMPORT_H
#define HAVOK_LIMITED_HINGE_IMPORT_H

class c_havok_limited_hinge;
struct s_havok_limited_hinge_description;
class c_havok_hinge;
struct s_havok_hinge_description;

void __cdecl havok_import_limited_hinge(
	c_havok_limited_hinge *object, s_havok_limited_hinge_description const *d);
void __cdecl havok_import_hinge(c_havok_hinge *object, s_havok_hinge_description const *d);

#endif
