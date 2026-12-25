// @flags /O2 /Gr
/* Provides the cached text language to callers that do not use the inline function in language.h. */

#include "language.h"
#include "cached_language.h"

// Returns the language as an e_language value. Only an empty cache requires a console lookup.
// @retail 0x11cae0
long language_get_current(void)
{
	return get_current_language();
}
