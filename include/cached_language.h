/* The language currently in use. */

#ifndef CACHED_LANGUAGE_H
#define CACHED_LANGUAGE_H

/* Returns the language as an e_language value. Only an empty cache requires a console lookup. */
long __fastcall language_get_current(void);

#endif
