/* Pass the whole sphere set description. Release its sphere storage only if the capacity's high bit is clear. */

#ifndef HAVOK_MULTISPHERE_DESCRIPTION_CLEANUP_H
#define HAVOK_MULTISPHERE_DESCRIPTION_CLEANUP_H

class c_havok_multisphere_array_owner;

void __cdecl havok_multisphere_type_release_description(c_havok_multisphere_array_owner *array);

#endif
