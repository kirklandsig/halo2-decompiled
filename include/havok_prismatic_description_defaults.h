/* The prismatic joint description table uses this initializer to build a description in supplied storage. */

#ifndef HAVOK_PRISMATIC_DESCRIPTION_DEFAULTS_H
#define HAVOK_PRISMATIC_DESCRIPTION_DEFAULTS_H

/* The slide axes start at zero, with travel limits of -FLT_MAX and FLT_MAX and no friction. */
void __cdecl havok_prismatic_description_initialize(void *storage);

#endif
