/* Set up the running game for the checkpoint and campaign tests and check its contents after a load. */

enum { IN_THE_GAME = 0x03030303 };
static dword game[k_game_state_size / sizeof(dword)];

/* Fill the running game with a known pattern and give it a valid arena header. */
static s_arena_header *begin_level(void)
{
	s_arena_header *header = (s_arena_header *)game;

	for (dword i = 0; i < NUMBEROF(game); i++)
		game[i] = IN_THE_GAME;
	memset(header, 0, sizeof(*header));
	strcpy(header->map_name, "scenarios\\a\\level");
	header->base_address = (long)game;
	g_game_state_globals.base_address = (byte *)game;
	g_game_state_globals.arena = header;
	return header;
}

/* Return true if every word after the arena header has the expected value. */
static bool body_is_filled_with(dword value)
{
	for (dword i = sizeof(s_arena_header) / sizeof(dword); i < NUMBEROF(game); i++)
	{
		if (game[i] != value)
			return false;
	}
	return true;
}
