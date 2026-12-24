// @flags /O2 /Ob1 /arch:SSE /Gr
/* NETWORK_SESSION_BROWSER_SUMMARY.CPP: the session browser's summary of the current game
   session (the manager's session_a). The other queries on that session are in
   src/session_local_users.cpp; this one is built with SSE code, as retail's is. */

#include "base_definitions.h"
#include <string.h>
#include <wchar.h>
#include "globals.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"

#define SESSION_STATE_IS_LIVE(state) ((state) > 2 && (state) <= 8)

/* src/session_local_users.cpp */
long network_session_interface_get_value_49a4(void);

/* a 12-byte key compared from its last dword to its first (src/session_local_users.cpp) */
struct s_sort_key
{
	long low;
	long middle;
	long high;
};
bool __stdcall sort_key_less_than(const s_sort_key *a, const s_sort_key *b, void *context);

/* the session's membership, from its value4c on (src/session_local_users.cpp) */
struct s_session_membership_view
{
    long field_0;
    long leader_index;
    long member_count;
    s_session_member members[16];
    long player_count;
    dword player_mask;
    s_network_session_player players[16];
};

typedef bool (__stdcall *t_session_summary_compare)(const void *, const void *, const void *);
void array_quicksort(void *elements, unsigned long count, unsigned long element_size,
 t_session_summary_compare compare, const void *context);
long network_session_get_maximum_players(c_network_game_session *session);
long player_index_from_absolute_index(long index);
long game_engine_get_individual_score(long player_index);
long statborg_get_team_score(long team);
void game_engine_get_clock_for_summary(long *type, long *count);

#pragma pack(push, 1)
struct s_session_browser_summary
{
 short version;
 short unlisted;
 long protocol;
 long build;
 long compatible_build;
 short type;
 short local;
 short mode;
 short field_16;
 wchar_t name[32];
 s_session_id id;
 byte key[16];
 dword identity[9];
 short public_open;
 short private_open;
 short public_used;
 short private_used;
 short variant;
 short state;
 long game_type;
 long map;
 long option;
 long map_variant;
 bool teams;
 byte field_b1[3];
 long score_type;
 long score_limit;
 short player_count;
 byte player_keys[16][12];
 wchar_t player_names[16][32];
 short field_57e;
 long scores[16];
 short player_teams[16];
 byte player_appearances[16][16];
 dword team_mask;
 long team_scores[8];
 byte field_704[16];
};
#pragma pack(pop)

struct s_summary_player
{
 dword key[3];
 byte properties[0x90];
};

struct s_summary_player_sort_entry
{
 s_sort_key sort;
 s_summary_player player;
};

// Matches now that it is built with /arch:SSE in its own file (339 in src/session_local_users.cpp, whose flags lack it):
// retail sets the summary's state with a conditional move (cmovne at 0x64fac), which this compiler emits only for
// the SSE architecture. Retail also holds the session twice (ECX up to the map query, copied to EBX inside the
// state test for the code after that call), so the body reads it into two locals: `current`, used up to the
// query (state, type pointer, member index, membership, variant), and `session`, read again for what follows.
// The membership's fields, the id and key through network_session_get_key and the switch on the mode in the
// full-session arm are retail's loads and tests in retail's order.
// @retail 0x64d70
bool __stdcall network_session_build_browser_summary(s_session_browser_summary *output)
{
 bool result = false;
 if (g_session_lifecycle_state.initialized)
 {
  c_network_game_session *current = (c_network_game_session *)g_session_lifecycle_state.session_a;
  long state = current->state;
  if (state)
  {
   c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.session_a;
   const long *type = &current->network_type;
   if (*type)
   {
    if (state > 2)
    {
     if (state <= 8)
     {
   long map = NONE;
   long map_variant = NONE;
   byte *map_data;
   bool statistics = false;
   dword team_mask = 0;
   long member_index = current->member_index;
   s_session_membership_view *membership = (s_session_membership_view *)&current->membership_version;
   byte *variant = 0;
   if (SESSION_STATE_IS_LIVE(current->state)) variant = current->multiplayer_rules;
   const wchar_t *name = membership->members[membership->leader_index].properties.description;
   current->get_values_4d08(&map, &map_variant, &map_data);
   memset(output, 0, sizeof(*output));
   output->version = 2;
   output->unlisted = 0;
   output->protocol = 4;
   output->build = 0x2651;
   output->compatible_build = 0x2651;
   output->type = (short)*type;
   output->local = (short)session->session_kind;
   long mode = 0;
   if (SESSION_STATE_IS_LIVE(session->state)) mode = session->privacy;
   output->mode = (short)mode;
   if (*name)
   {
    wchar_t *summary_name = output->name;
    wcsncpy(summary_name, name, 31);
    summary_name[31] = 0;
   }
   network_session_get_key(session, &output->id, output->key, 0, 0);
   memcpy(output->identity, membership->members[member_index].words, sizeof(output->identity));
   long maximum = 16;
   if (SESSION_STATE_IS_LIVE(session->state)) maximum = session->max_member_count;
   if (membership->member_count >= maximum)
   {
    long used = membership->player_count;
    switch (output->mode)
    {
    case 0: output->public_used = (short)used; break;
    case 1: case 2: output->private_used = (short)used; break;
    }
   }
   else
   {
    long used = membership->player_count;
    long available = network_session_get_maximum_players(session) - used;
    switch (output->mode)
    {
    case 0: output->public_used = (short)used; output->public_open = (short)available; break;
    case 1: output->private_used = (short)used; output->private_open = (short)available; break;
    case 2: output->private_used = (short)used; break;
    }
   }
   output->variant = network_session_interface_get_value_49a4() == 2 ? 2 : 1;
   short state = 0;
   if (g_session_lifecycle_state.initialized) state = (short)g_session_lifecycle_state.state;
   output->state = state;
   output->game_type = *(long *)(variant + 0x44);
   output->map = map;
   short option = NONE;
   if (SESSION_STATE_IS_LIVE(session->state)) option = session->selected_difficulty;
   output->option = option;
   output->map_variant = map_variant;
   output->teams = (variant[0x48] & 1) != 0;
   if (g_current_game_options && g_current_game_options->is_running && g_current_game_options->state == 2 && state == 3)
   {
    statistics = true;
    game_engine_get_clock_for_summary(&output->score_type, &output->score_limit);
   }
   s_summary_player_sort_entry entries[16];
   long count = 0;
   for (long i = 0; i < 16; i++)
   {
    if (membership->player_mask & (1 << i))
    {
     const s_network_session_player *source = &membership->players[i];
     s_summary_player *player = &entries[count].player;
     memcpy(player->key, source, sizeof(player->key));
     memcpy(player->properties, source->assigned_properties, sizeof(player->properties));
     entries[count].sort.low = i;
     entries[count].sort.middle = 0;
     entries[count].sort.high = 0;
     if (statistics && i != NONE && i >= 0 && i < g_player_records->high_water_index)
     {
      byte *datum = (byte *)g_player_records->data + i * g_player_records->size;
      if (*(word *)datum && datum[0xc0] != 0xff)
      {
       entries[count].sort.middle = game_engine_get_individual_score(player_index_from_absolute_index(i));
       entries[count].sort.high = statborg_get_team_score(*(signed char *)(datum + 0xc0));
       team_mask |= 1 << datum[0xc0];
      }
     }
     count++;
    }
   }
   array_quicksort(entries, count, sizeof(entries[0]), (t_session_summary_compare)sort_key_less_than, 0);
   output->player_count = (short)count;
   for (long j = 0; j < count; j++)
   {
    memcpy(output->player_keys[j], entries[j].player.key, sizeof(entries[j].player.key));
    memcpy(output->player_names[j], entries[j].player.properties, sizeof(output->player_names[j]));
    output->scores[j] = entries[j].sort.middle;
    output->player_teams[j] = *(signed char *)(entries[j].player.properties + 0x7c);
    memcpy(output->player_appearances[j], entries[j].player.properties + 0x40, sizeof(output->player_appearances[j]));
   }
   if ((variant[0x48] & 1) && statistics)
   {
    output->team_mask = 0;
    for (long team = 0; team < 8; team++)
    {
     long score = statborg_get_team_score(team);
     output->team_scores[team] = score;
     if (score || (team_mask & (1 << team))) output->team_mask |= 1 << team;
    }
   }
   result = true;

     }
    }
   }
  }
 }
 return result;
}
