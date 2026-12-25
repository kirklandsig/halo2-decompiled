/* The variant menus use this table to read and write settings by index. */

#ifndef GAME_VARIANT_FIELDS_H
#define GAME_VARIANT_FIELDS_H

/* Writes a menu value to the variant's setting with this index, changing a flag or scaling a number as its
   type asks. An index without a setting is ignored. */
void __fastcall game_variant_set_setting(long setting_index, void *variant, long field_store_amount);

/* Returns the menu value for this setting, or zero if the variant or setting is missing. */
long __fastcall game_variant_read_menu_option(void *variant, long setting_index);

#endif
