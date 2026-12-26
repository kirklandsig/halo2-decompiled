/* The start of the fonts: they are copied to the utility drive, the font table is read, and the header of
   each font that it names is loaded. */

#ifndef FONT_TABLE_STARTUP_H
#define FONT_TABLE_STARTUP_H

/* Reads up to 11 font names. Fonts of the same name are loaded once. */
void __fastcall fonts_initialize(void);

/* where the fonts are copied to, and where they lie on the disc */
extern char const *g_font_cache_directory;
extern char const *g_font_disc_directory;

#endif
