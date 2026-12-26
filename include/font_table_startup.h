/* The start of the fonts: they are copied to the utility drive (z:, room on the hard disk for copies) if needed,
   and the font table is read, which names the font file of each text style (slot). */

#ifndef FONT_TABLE_STARTUP_H
#define FONT_TABLE_STARTUP_H

/* Fills the font slots from the first 11 names of the table, loads the header of each font and sets up the
   character and pixel caches. Slots of the same name share a font. There is room for 10 different fonts,
   which the console does not check. The port uses the first font for an eleventh.
   The game calls this once. A second call would clear the slots without filling them again, even after a
   failed first read of the table. */
void __fastcall fonts_initialize(void);

/* where the fonts are copied to, and where they lie on the disc */
extern char const *g_font_cache_directory;
extern char const *g_font_disc_directory;

#endif
