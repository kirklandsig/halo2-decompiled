/* The actions that the online menus call for the selected player. They answer requests, join games, send messages,
   give feedback and manage a clan. A dialog can pause a join or a clan change until the player chooses what to do.
   The caller first stores the player with window_manager_set_target_player. An action on a player needs a user or
   friend record there. A typed gamertag or an empty selection can be misread as a friend record.
   Before an answer to a clan invitation, the caller stores the clan's ID in g_window_manager.inviting_clan. */

#ifndef ONLINE_PLAYER_ACTIONS_H
#define ONLINE_PLAYER_ACTIONS_H

/* A message as the message screen reads it, defined in profile_and_variant_screens.cpp. */
struct s_online_message_view;

/* What happens to the squad, the party of consoles that plays together, when the user joins a friend. The mode
   matters only while the squad has other machines.
   _friend_join_ask shows a dialog with the choices. _friend_join_leave_squad lets a member leave the squad.
   _friend_join_bring_squad lets the leader bring the squad along. _friend_join_choose_leader opens the screen on
   which the leader chooses a successor, and _friend_join_after_leader_choice then leaves the squad and joins.
   A member who passes a leader's mode, or a leader who passes the member's, gets the dialog instead.
   Both roles can use _friend_join_ask or _friend_join_after_leader_choice. */
enum e_friend_join_mode
{
	_friend_join_ask = 0,
	_friend_join_leave_squad,
	_friend_join_bring_squad,
	_friend_join_choose_leader,
	_friend_join_after_leader_choice
};

/* Opens the composer for a message, friend request, clan invite or game invite to the selected player.
   Other e_online_message_kind values open nothing. */
void __fastcall online_message_open_composer(long controller_index, long message_kind);

/* Opens the feedback dialog for the selected player. */
void __fastcall live_feedback_open_for_player(long controller_index);

/* Opens the feedback dialog for the sender of the selected message. */
void __fastcall live_feedback_open_for_message(long controller_index);

/* Declines the selected player's game invitation while connected. message is the invitation and session_id the
   session it invites to. With both supplied, the reply gives the title and time of the message.
   With a null message or zero session ID, only a friend record showing an online player
   and a received invitation permits a reply. */
void __stdcall online_message_decline_game_invite(
	s_online_message_view *message, long controller_index, unsigned __int64 session_id);

/* Takes back the invitation to the current session that the user sent to the selected player, who need not be on the
   friends list.
   While connected, the caller must have a live party session with a listing ID, the session ID that an
   invitation carries.
   Otherwise this dereferences a null pointer. */
void __fastcall online_player_cancel_game_invite(long controller_index);

/* Sends acceptance of the selected player's friend request while connected. */
void __fastcall online_friend_request_accept(long controller_index);

/* Sends a refusal of the selected player's friend request while connected. */
void __fastcall online_friend_request_decline(long controller_index);

/* While connected, asks the service to decline and block the selected player's friend requests. */
void __fastcall online_friend_request_block(long controller_index);

/* Cancels the user's friend request by asking the service to remove the player from the friends list. */
void __fastcall online_friend_request_cancel(long controller_index);

/* Starts joining the selected player's game using e_friend_join_mode for the squad.
   Requires an online friend record, possibly a clan member's. Ignores the joinable flag.
   Matchmaking on this machine blocks the join, and so does a match that it found while that starts or runs.
   The party's own running game only delays the join until the next map loads. For another title,
   the game reports the direct join after squad prompts and shows a notice instead of joining. */
void __stdcall online_friend_join_with_mode(long controller_index, long mode);

/* Starts joining the selected friend's game with _friend_join_ask. If the join checks pass and the squad has
   other machines, the user is asked what to do with it. Does nothing unless the selection holds a friend record. */
void __stdcall online_friend_join_selected(long controller_index);

/* Starts joining the game in the selected player's invitation. message is the invitation or null, and session_id is
   the session it invites to.
   If the selection is a user record, both a message and a nonzero session ID are required, or no join starts.
   The game then tries to accept the invitation before the join checks.
   If the selection is a friend record, a null message or zero session ID leaves that record as the join target.
   If the join passes the checks and squad prompts, the game tries to accept a game invitation from the friend
   if the record shows one. */
void __stdcall online_message_join_invited_game(
	long controller_index, s_online_message_view *message, unsigned __int64 session_id);

/* Declines the selected clan invitation for a nonzero clan ID.
   Opens the task screen if the request starts. */
void __stdcall clan_invite_decline(long controller_index);

/* Requests refusal of this and future invitations from the clan. Requires a nonzero clan ID.
   Opens the task screen if the request starts. */
void __stdcall clan_invite_block(long controller_index);

/* Returns true if the menu allows squad invitations. Requires an active Xbox Live party
   with no campaign difficulty, outside matchmaking and starting or active matches.
   An open or invite-only lobby needs a free slot among the 16, regardless of lower game limits.
   A dialog explains failure. */
bool __fastcall online_squad_can_invite_players(long controller_index);

/* Asks the user to confirm removal of the selected friend. Confirmation also requests deletion
   of plain messages received from that player, even if removal fails. */
void __fastcall online_friend_prompt_removal(long controller_index);

/* Begins accepting the selected clan invitation, directly if no current clan data is cached.
   A leader gets a warning and cannot leave if the roster exists, shows no other leader and the member count
   differs from one. The roster can be incomplete.
   Otherwise the game asks whether to leave and checks leadership again on confirmation. */
void __fastcall clan_invite_begin_acceptance(long controller_index);

/* Requests a change to the selected member's rank (e_clan_rank). NONE requests removal of the member
   or cancellation of a pending invitation. Changing or removing a member requires at least
   _clan_rank_may_change_members and a higher rank than the member's. Pending invitations bypass
   those checks. The new rank cannot exceed the caller's. Leadership requires confirmation. */
void __stdcall clan_member_change_rank(long controller_index, long rank);

#endif
