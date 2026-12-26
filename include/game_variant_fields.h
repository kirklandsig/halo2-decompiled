/* Reads and writes fields of a game variant by setting index.
   The variant menus, presets and game type defaults share indices 0 through 111. */

#ifndef GAME_VARIANT_FIELDS_H
#define GAME_VARIANT_FIELDS_H

/* Writes a menu value to the setting at this index in an s_game_variant.
   A nonzero menu value sets a flag and zero clears it. Numeric values are stored in the
   field's own units without checking the permitted range.
   Does nothing for a null variant, an unused setting or an index outside the table. */
void __fastcall game_variant_set_setting(long setting_index, void *variant, long menu_value);

/* Returns the menu value for this setting, or zero if the variant or setting is missing. */
long __fastcall game_variant_read_menu_option(void *variant, long setting_index);

#endif
