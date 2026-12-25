/* The start of the fonts: they are copied to the utility drive, the font table is read, and the header of
   each font that it names is loaded. */

#ifndef FONT_TABLE_STARTUP_H
#define FONT_TABLE_STARTUP_H

/* Reads up to 11 font names and loads identical names once. */
void __fastcall fonts_initialize(void);

extern char const *g_font_cache_directory;
extern char const *g_font_disc_directory;

#endif
