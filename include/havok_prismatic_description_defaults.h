/* A sliding joint starts without friction or a practical limit on travel. */

#ifndef HAVOK_PRISMATIC_DESCRIPTION_DEFAULTS_H
#define HAVOK_PRISMATIC_DESCRIPTION_DEFAULTS_H

/* Construct in the supplied storage with zero pivots and axes and travel from -FLT_MAX to FLT_MAX. */
void __cdecl havok_prismatic_description_initialize(void *storage);

#endif
