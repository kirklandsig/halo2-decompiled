/* The AI's records of the players. The original saves two. With three or four campaign players the PC version keeps the
   others at the end of the saved memory, so that these two and all that follows keep their places.
   globals.h includes this header after s_ai_player and declares g_ai_player_records with the type AI_PLAYER_RECORDS.
   MAXIMUM_AI_PLAYERS is the number of slots to search. On the PC it calls campaign_ai_player_count,
   which returns two normally and four with extra players. */

#ifndef CAMPAIGN_AI_PLAYERS_H
#define CAMPAIGN_AI_PLAYERS_H

#if GAME_BUILD

extern s_ai_player *g_extra_ai_player_records;

/* The game reads the records through one pointer, and this takes its place. It has to stay as large as that pointer. */
struct s_ai_player_records
{
	s_ai_player *first_two;

	void operator=(s_ai_player *records) { first_two = records; }
	s_ai_player &operator[](long index) const
	{
		return index < k_default_campaign_players ? first_two[index] :
			g_extra_ai_player_records[index - k_default_campaign_players];
	}
};

#define AI_PLAYER_RECORDS s_ai_player_records
#define MAXIMUM_AI_PLAYERS campaign_ai_player_count()

#else

#define AI_PLAYER_RECORDS s_ai_player *
#define MAXIMUM_AI_PLAYERS 2

#endif

#endif
