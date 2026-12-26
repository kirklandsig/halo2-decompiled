/* The variant menus, presets and game type defaults use the same setting indices, 0 through 111. */

#ifndef GAME_VARIANT_FIELDS_H
#define GAME_VARIANT_FIELDS_H

/* Stores a menu value as a flag or a number in the setting's own units.
   Does nothing for a null variant, an unused setting or an index outside the table. */
void __fastcall game_variant_set_setting(long setting_index, void *variant, long menu_value);

/* Returns the menu value for this setting, or zero if the variant or setting is missing. */
long __fastcall game_variant_read_menu_option(void *variant, long setting_index);

#endif
