// @flags /O2 /Gr
#include "language.h"

// Returns the language the game's text is in, asking the console the first time.
// @retail 0x11cae0
long language_get_current(void)
{
	return get_current_language();
}
