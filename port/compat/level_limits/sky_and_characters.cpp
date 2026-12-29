// Tests a level whose sky has more bones than the 32 that the game keeps places for, and one with a character of a kind that
// the game does not have. The kind is a number from 0 to 19 and picks the character's behavior and default side
// from the game's tables. Both levels load.

#include "../../../src/maps/map_tags_and_load_progress.cpp"
#include "made_level.h"

enum { SKY_BONES = 32 };

static void port_test(void)
{
	s_render_model_tag_view const *drawn;
	s_character_definition const *character;

	make_level();
	drawn = in_the_game(&made_data.drawn);
	character = in_the_game(&made_data.character);
	made_data.sky.render_model_index = DRAWN_TAG;
	make_bones(SKY_BONES);
	limit_check(loads() && told == 0 && drawn->node_count == SKY_BONES, "a sky with 32 bones is loaded as it is");
	make_bones(SKY_BONES + 1);
	limit_check(loads() && told > 0 && drawn->node_count == SKY_BONES, "of 33 bones 32 stay, and the log says so");
	limit_check(in_the_game(made_data.bones)[SKY_BONES - 1].first_child_node_index == NONE, "the last one leads nowhere");
	made_data.sky.render_model_index = NONE;
	limit_check(loads() && told == 0 && drawn->node_count == SKY_BONES + 1, "a model that is no sky keeps them all");

	made_data.character_settings.type = k_character_default_team_count - 1;
	limit_check(loads() && told == 0 && in_the_game(&made_data.character_settings)->type == 19,
		"a character of the last kind is loaded as it is");
	limit_check(is_mended_with(made_data.character_settings.type, k_character_default_team_count, 0),
		"the first invalid character type falls back to type 0");
	limit_check(is_mended_with(made_data.character_settings.type, (dword)-1, 0), "so does one below zero");
	made_data.character.general_settings.address = NULL;
	limit_check(loads() && told > 0 && character->general_settings.address &&
		((s_actor_creation_definition const *)character->general_settings.address)->type == 0,
		"one whose settings are not there gets plain ones");
	made_data.character.general_settings.count = 0;
	limit_check(loads() && told == 0 && !character->general_settings.address,
		"one without settings of its own takes its parent's");
	limit_check(player_told == 0, "the player goes on without a message");
}
