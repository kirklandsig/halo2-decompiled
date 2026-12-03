// @flags /O2 /Ob1 /Gr
/* UNKNOWN_06D4C0.CPP: the session host's join-request queue (retail's neighbours 0x6d380, 0x6dc60 and 0x6ddb0
   are in src/network_session_client.cpp, which has an older draft of this function) */

#include "unknown_11c920.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include <stdlib.h>
#include "globals.h"
#include "unknown_058dd0.h"
#include "unknown_058ee0.h"
#include "unknown_0662e0.h"
#include "online_tasks.h"
#include "unknown_234c64.h"
#include "unknown_19b510.h"

/* the published session summary (src/network_session_client.cpp has the same layout) */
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
long __stdcall function_063190(void *summary, long user);
bool network_session_host_set_summary(c_class_58d20 *session, const s_session_summary *summary);
void session_client_remove_request(c_session_client *client, s_session_request *request);
long network_session_evaluate_join_request(c_class_58d20 *session, const s_session_join_request *request);
bool function_630f0(c_class_58d20 *session, long address, const s_session_join_request *request, long reason);
long network_session_find_player(c_class_58d20 *session, const dword *identity);
s_surface_description *function_192e60(long index);
long function_193250(s_surface_description *variant);
bool function_7e210(c_class_58d20 *session, s_matchmaking_ratings *ratings);
long session_summary_find_machine_user(s_session_summary *summary, const XUID *user);
bool session_summary_add_machine(s_session_summary *summary, s_session_id *id, const XUID *machine_user,
 const long *values288, long player_count, XUID *players, const long *values248);
bool __stdcall function_5c720(c_class_58d20 *session, const s_session_member_identity *identity,
 long player_count, const dword *identities, const long *values, bool reserve,
 long timeout, const s_session_id *id, long *reason);

/* Answers the join requests queued at the session host: while the session cannot take players, every request is
   refused; otherwise each request is checked against the summary and scored, and the best one is added to the
   summary and to the session, as long as there are free slots. Machines that left the summary are dropped. */
// @retail 0x6d4c0
void __stdcall function_6d4c0(void *object)
{
 c_session_client *client = (c_session_client *)object;
 c_class_58d20 *session = client->session;
 s_session_summary *summary = 0;
 if (session_state_is_live(session) && session->flag49fd)
  summary = (s_session_summary *)session->data4a00;
 long state = session->state;
 if (!(state == 5 || state == 6 || state == 7 || state == 8))
 {
  function_06dc60(client, 3);
  return;
 }
 if (function_058d90(session) || session->state == 7 || session->state == 6 || session->state == 8 || !summary)
 {
  function_06dc60(client, 3);
  return;
 }
 s_session_request *request = client->requests;
 while (request)
 {
  s_session_request *next = request->next;
  byte *data = (byte *)request;
  if (!*(bool *)(data + 0x164))
  {
   long count = *(long *)(data + 0x18);
   long reason = 0;
   if (count <= 0)
    reason = 12;
   else
   {
    for (long i = 0; i < count; i++)
    {
     if (function_063190(summary, (long)(data + 0x1c + i * 12)) == NONE)
     {
      reason = 11;
      break;
     }
    }
    if (!reason)
     reason = network_session_evaluate_join_request(client->session, (s_session_join_request *)(data + 0x18));
   }
   function_630f0(client->session, (long)request->key04, (s_session_join_request *)(data + 0x18), reason);
   session_client_remove_request(client, request);
  }
  request = next;
 }
 if (client->mode == 1)
  function_06dc60(client, 3);
 if (client->mode == 2)
 {
  s_session_summary current = *summary;
  for (long machine = 0; machine < current.machine_count; machine++)
  {
   if (memcmp(&client->session->members[client->session->current_member].id, &current.machine_ids[machine], sizeof(s_session_id)))
   {
    long now = g_510548 ? g_51054c : GetTickCount();
    if (now - current.machine_times[machine] >= g_network_configuration.value360)
    {
     for (long player = 0; player < current.player_count; player++)
     {
      if (current.player_machines[player] == machine &&
       network_session_find_player(client->session, (const dword *)&current.player_users[player]) == NONE)
      {
       function_06d380(client, &current.machine_ids[machine]);
       break;
      }
     }
    }
   }
  }
 }
 if (client->mode != 2) return;
 session = client->session;
 s_surface_description *variant = function_192e60(session_state_is_live(session) ? session->value49c8 : NONE);
 while (client->request_count > 0)
 {
  session = client->session;
  long reserved = 0;
  for (long r = 0; r < 16; r++)
  {
   byte *reservation = (byte *)session + 0x7668 + r * 0x24;
   if (reservation[0] && !reservation[1]) reserved++;
  }
  if (session->value4994 - session->player_count - reserved <= 0) break;
  summary = 0;
  if (session_state_is_live(session) && session->flag49fd)
   summary = (s_session_summary *)session->data4a00;
  byte ratings[0x364];
  bool valid = function_7e210(session, (s_matchmaking_ratings *)ratings);
  request = client->requests;
  while (request)
  {
   s_session_request *next = request->next;
   byte *data = (byte *)request;
   long reason = 0;
   if (!valid || !summary) reason = 3;
   else if (*(long *)(data + 0x16c) != 2) reason = 10;
   else if (*(long *)(data + 0x18) > function_193250(variant)) reason = 3;
   else if (!(*(dword *)(ratings + 0x35c) & (1 << (*(long *)(data + 0x18) - 1)))) reason = 4;
   else if (*(long *)variant == 5 && !memcmp(data + 0x18c, g_440070, 12)) reason = 14;
   else if (*(long *)variant == 5 && session_summary_find_machine_user(summary, (XUID *)(data + 0x18c)) != NONE) reason = 15;
   else reason = network_session_evaluate_join_request(client->session, (s_session_join_request *)(data + 0x18));
   if (reason)
   {
    function_630f0(client->session, (long)request->key04, (s_session_join_request *)(data + 0x18), reason);
    session_client_remove_request(client, request);
   }
   else
   {
    *(long *)(data + 0x1c4) = 0;
    long score = *(long *)(data + 0x178) * g_network_configuration.value368;
    if (score < 0) score = 0;
    else if (score > g_network_configuration.value364) score = g_network_configuration.value364;
    *(long *)(data + 0x1c4) = score;
    if (*(dword *)(ratings + 0x360) & (1 << (*(long *)(data + 0x18) - 1)))
     *(long *)(data + 0x1c4) += g_network_configuration.value36c;
    *(long *)(data + 0x1c4) -= abs(*(long *)(data + 0x180) - *(long *)ratings) * g_network_configuration.value370;
   }
   request = next;
  }
  s_session_request *best = 0;
  for (request = client->requests; request; request = request->next)
   if (!best || *(long *)request->unknown1c4 > *(long *)best->unknown1c4) best = request;
  if (!best) break;
  s_session_summary current = *summary;
  byte *data = (byte *)best;
  if (session_summary_add_machine(&current, (s_session_id *)(data + 0x15c), (XUID *)(data + 0x18c),
   (long *)(data + 0x11c), *(long *)(data + 0x18), (XUID *)(data + 0x1c), (long *)(data + 0xdc)))
  {
   network_session_host_set_summary(client->session, &current);
   session = client->session;
   long reason = 0;
   if (!function_5c720(session, (s_session_member_identity *)(data + 0x1a0), *(long *)(data + 0x18),
    (dword *)(data + 0x1c), (long *)(data + 0xdc), *(bool *)(data + 0x164), *(long *)(data + 0x168),
    (s_session_id *)(data + 0x15c), &reason))
   {
    long reply[3];
    memset(reply, 0, sizeof(reply));
    reply[0] = session->unknown1c; reply[1] = session->unknown20; reply[2] = reason;
    function_07b140(session->unknown04, (long)best->key04, 10, sizeof(reply), reply);
   }
  }
  else
  {
   session = client->session;
   long reply[3];
   memset(reply, 0, sizeof(reply));
   reply[0] = session->unknown1c; reply[1] = session->unknown20; reply[2] = 3;
   function_07b140(session->unknown04, (long)best->key04, 10, sizeof(reply), reply);
  }
  session_client_remove_request(client, best);
 }
}
