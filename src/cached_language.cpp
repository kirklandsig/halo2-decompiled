// @flags /O2 /Gr
/* the language of the game's text, as a function for callers that do not use the inline one of language.h */

#include "language.h"

// Returns the language as an e_language value. The first call asks the console for it.
// @retail 0x11cae0
long language_get_current(void)
{
	return get_current_language();
}
