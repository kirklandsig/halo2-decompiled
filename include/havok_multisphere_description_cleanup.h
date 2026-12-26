/* Discard the sphere array only if the description owns its storage. */

#ifndef HAVOK_MULTISPHERE_DESCRIPTION_CLEANUP_H
#define HAVOK_MULTISPHERE_DESCRIPTION_CLEANUP_H

class c_havok_multisphere_array_owner;

void __cdecl havok_multisphere_type_release_description(c_havok_multisphere_array_owner *array);

#endif
