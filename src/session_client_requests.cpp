// @flags /O2 /Ob1 /Gr
/* The match host checks incoming players against the published roster.
   While gathering players, it ranks parties that want to reserve places in the match. */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <stdlib.h>
#include "globals.h"
#include "session_states.h"
#include "party_and_match_sessions.h"
#include "network_configuration_records.h"
#include "online_tasks.h"
#include "window_channels.h"
#include "dialog_screens.h"

/* The roster groups players by machine and records when the host added each machine.
   The two player value arrays hold levels and ratings, respectively. */
struct s_session_summary
{
	long machine_count;
	s_session_id machine_ids[16];
	XUID machine_users[16];
	long machine_times[16];
	long player_count;
	XUID player_users[16];
	long player_values248[16];
	long player_values288[16];
	long player_machines[16];

	bool remove_machine(s_session_id *id);
};

struct s_surface_description;
struct s_session_join_request;
struct s_matchmaking_ratings;
long __stdcall session_summary_find_player(void *summary, long user);
bool network_session_host_set_summary(c_network_game_session *session, const s_session_summary *summary);
void session_client_remove_request(c_session_client *client, s_session_request *request);
long network_session_evaluate_join_request(c_network_game_session *session, const s_session_join_request *request);
bool network_session_reply_join_request(c_network_game_session *session, long address, const s_session_join_request *request, long reason);
long network_session_find_player(c_network_game_session *session, const dword *identity);
s_surface_description *matchmaking_hopper_get(long index);
long matchmaking_hopper_maximum_party_size(s_surface_description *variant);
bool matchmaking_session_rate_players(c_network_game_session *session, s_matchmaking_ratings *ratings);
long session_summary_find_machine_user(s_session_summary *summary, const XUID *user);
bool session_summary_add_machine(s_session_summary *summary, s_session_id *id, const XUID *machine_user,
 long player_count, XUID *players, const long *values288, const long *values248);
bool __stdcall network_session_admit_machine(c_network_game_session *session, const s_session_member_identity *identity,
 long player_count, const dword *identities, const long *values, bool reserve,
 long timeout, const s_session_id *id, long *reason);

/* The wait for a missing player uses the same network clock, in milliseconds, as the roster. */
static inline long network_session_time_since(long time)
{
 long now = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
 return now - time;
}

/* An unavailable host refuses the whole queue. Otherwise the host first checks requests
   that do not ask for reservations. Mode 0 keeps new reservations waiting, mode 1
   rejects them and mode 2 fills the remaining slots in score order. */
// @retail 0x6d4c0
void __stdcall session_client_update_requests(void *object)
{
 c_session_client *client = (c_session_client *)object;
 s_session_summary *summary = (s_session_summary *)session_get_data_4a00(client->session);
 if (!client->session->is_session_host())
 {
  session_client_answer_all_requests(client, 3);
  return;
 }
 c_network_game_session *session = client->session;
 if (network_session_has_begun_leaving(session) || session->state == 7 || session->state == 6 || session->state == 8 || !summary)
 {
  session_client_answer_all_requests(client, 3);
  return;
 }
 /* A party leader reserves places for the whole party. Followers can join only if the
    request names at least one player and the roster includes every player it names. */
 s_session_request *request = client->requests;
 while (request)
 {
  s_session_request *next = request->next;
  byte *data = (byte *)request;
  if (!*(bool *)(data + 0x164))
  {
   long count = *(long *)(data + 0x18);
   long reason = 0;
   if (count > 0)
   {
    for (long i = 0; i < count; i++)
    {
     if (session_summary_find_player(summary, (long)(data + 0x1c + i * 12)) == NONE)
     {
      reason = 11;
      break;
     }
    }
   }
   else
    reason = 12;
   if (!reason)
    reason = network_session_evaluate_join_request(client->session, (s_session_join_request *)(data + 0x18));
   network_session_reply_join_request(client->session, (long)request->sender_address, (s_session_join_request *)(data + 0x18), reason);
   session_client_remove_request(client, request);
  }
  request = next;
 }
 if (client->mode == 1)
  session_client_answer_all_requests(client, 3);
 if (client->mode == 2)
 {
  /* The host drops a remote machine if any of its players are still missing after the wait.
     The copy keeps machine indices stable as the published roster changes. */
  s_session_summary current = *summary;
  session = client->session;
  long host = session->current_member;
  for (long machine = 0; machine < current.machine_count; machine++)
  {
   if (memcmp(&session->members[host].id, &current.machine_ids[machine], sizeof(s_session_id)))
   {
    if (network_session_time_since(current.machine_times[machine]) >= g_network_configuration.missing_player_wait_time)
    {
     for (long player = 0; player < current.player_count; player++)
     {
      if (current.player_machines[player] == machine &&
       network_session_find_player(client->session, (const dword *)&current.player_users[player]) == NONE)
      {
       session_client_remove_machine(client, &current.machine_ids[machine]);
       break;
      }
     }
    }
   }
  }
 }
 if (client->mode != 2) return;
 session = client->session;
 s_surface_description *variant = matchmaking_hopper_get(session->get_value_49c8());
 while (client->request_count > 0)
 {
  /* A reserved slot counts as occupied even before its player joins. */
  session = client->session;
  long pending = 0;
  s_network_session_reservation *reservations = session->reservations;
  for (s_network_session_reservation *reservation = reservations; reservation < reservations + 16; reservation++)
  {
   if (reservation->active && !reservation->joined)
    pending++;
  }
  if (session->max_player_count - session->player_count - pending <= 0) break;
  request = client->requests;
  s_session_request *best = 0;
  summary = (s_session_summary *)session_get_data_4a00(session);
  /* Each admission can change which party sizes fit or can fill a missing team.
     Both masks use bit zero for a party of one. */
  byte ratings[0x364];
  bool valid = matchmaking_session_rate_players(session, (s_matchmaking_ratings *)ratings);
  while (request)
  {
   s_session_request *next = request->next;
   byte *data = (byte *)request;
   long reason = 0;
   if (!valid) reason = 3;
   else if (!summary) reason = 3;
   else if (*(long *)(data + 0x16c) != 2) reason = 10;
   else if (*(long *)(data + 0x18) > matchmaking_hopper_maximum_party_size(variant)) reason = 3;
   else if (!(*(dword *)(ratings + 0x35c) & (1 << (*(long *)(data + 0x18) - 1)))) reason = 4;
   /* In playlist type 5 each party must supply a distinct group ID. */
   else if (*(long *)variant == 5 && !memcmp(data + 0x18c, g_network_empty_identifier, 12)) reason = 14;
   else if (*(long *)variant == 5 && session_summary_find_machine_user(summary, (XUID *)(data + 0x18c)) != NONE) reason = 15;
   else reason = network_session_evaluate_join_request(client->session, (s_session_join_request *)(data + 0x18));
   if (reason)
   {
    network_session_reply_join_request(client->session, (long)request->sender_address, (s_session_join_request *)(data + 0x18), reason);
    session_client_remove_request(client, request);
   }
   else
   {
    /* The capped wait bonus uses the party's search time in seconds. A party that fills
       a missing team earns an extra bonus. The score falls as the party's average level
       moves away from the match average. */
    *(long *)(data + 0x1c4) = 0;
    long score = *(long *)(data + 0x178) * g_network_configuration.request_wait_weight;
    if (score < 0) score = 0;
    else if (score > g_network_configuration.maximum_wait_bonus) score = g_network_configuration.maximum_wait_bonus;
    *(long *)(data + 0x1c4) = score;
    if (*(dword *)(ratings + 0x360) & (1 << (*(long *)(data + 0x18) - 1)))
     *(long *)(data + 0x1c4) += g_network_configuration.party_team_bonus;
    *(long *)(data + 0x1c4) -= abs(*(long *)(data + 0x180) - *(long *)ratings) * g_network_configuration.rating_gap_penalty;
   }
   request = next;
  }
  /* New requests enter at the head, so the newest wins a tie. */
  for (request = client->requests; request; request = request->next)
   if (!best || *(long *)request->score > *(long *)best->score) best = request;
  if (!best) break;
  s_session_summary current = *summary;
  byte *data = (byte *)best;
  if (session_summary_add_machine(&current, (s_session_id *)(data + 0x15c), (XUID *)(data + 0x18c),
   *(long *)(data + 0x18), (XUID *)(data + 0x1c), (long *)(data + 0x11c), (long *)(data + 0xdc)))
  {
   /* The host tries to admit the machine even if publishing the updated roster fails. */
   network_session_host_set_summary(client->session, &current);
   network_session_reply_join_request(client->session, (long)best->sender_address, (s_session_join_request *)(data + 0x18), 0);
  }
  else
   network_session_reply_join_request(client->session, (long)best->sender_address, (s_session_join_request *)(data + 0x18), 3);
  session_client_remove_request(client, best);
 }
}
