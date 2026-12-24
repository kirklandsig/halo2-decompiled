// @flags /O1 /Oi /Ob1 /Gr
/* GAME_VARIANT_PRESETS.CPP: the preset game variants of the game variant
   settings tag, added to the saved game files when the main menu starts */

#include "base_definitions.h"
#include <string.h>
#include "ui_widget_base.h"
#include "game_variant_validation.h"
#include <wchar.h>
#include "game_variant_presets.h"

long game_variant_get_file_type(long index);
void ui_game_variant_build_default(s_game_variant *variant, long type);
void localized_text_copy(long tag_index, long string_handle, word *buffer);
void game_variant_set_setting(long index, void *base, long value);
bool game_variant_validate_or_reset(s_game_variant *variant);
void __stdcall saved_game_add_builtin_variant(s_game_variant const *variant);

/* builds each preset: its engine's default variant, named from the preset
   string list, with the preset's settings stored over it; each preset that
   needs no clamping (game_variant_validate_or_reset) is added to the saved game files
   (saved_game_add_builtin_variant) */
// @retail 0x149f88
void __stdcall game_variant_settings_add_presets(void *settings_tag)
{
    s_game_variant_settings *settings = (s_game_variant_settings *)settings_tag;
    for (long index = 0; index < settings->preset_count; ++index)
    {
        s_game_variant_preset *preset = &settings->presets[index];
        if (preset->engine_index >= 0 && preset->engine_index < 7)
        {
            s_game_variant variant;
            ui_game_variant_build_default(&variant, game_variant_get_file_type(preset->engine_index));
            word name[0x100];
            name[0] = 0;
            localized_text_copy(settings->preset_string_list_index, preset->name_string, name);
            wcsncpy(variant.name, (wchar_t const *)name, 0x1f);
            variant.name[0x1f] = 0;
            long percentage = preset->percentage < 0 ? 0 : (preset->percentage > 100 ? 100 : preset->percentage);
            if (percentage == preset->percentage)
                variant.preset_text_index = preset->percentage;
            for (long setting = 0; setting < preset->setting_count; ++setting)
                game_variant_set_setting(preset->settings[setting].setting_index, &variant, preset->settings[setting].value);
            if (game_variant_validate_or_reset(&variant))
                saved_game_add_builtin_variant(&variant);
        }
    }
}
