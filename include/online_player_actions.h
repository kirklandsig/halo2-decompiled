/* What the online menus do with the player or friend the user has selected: friend requests, game
   invitations, joining a friend's game, messages, feedback and the clan actions, with their dialogs. */

#ifndef ONLINE_PLAYER_ACTIONS_H
#define ONLINE_PLAYER_ACTIONS_H

/* How online_friend_join_game treats the squad that the user is in: asks about it, leaves it to its leader, brings it
   along, asks for a new leader, or leaves it now that there is one. */
enum e_friend_join_mode
{
	_friend_join_ask = 0,
	_friend_join_leave_squad,
	_friend_join_bring_squad,
	_friend_join_choose_leader,
	_friend_join_after_new_leader
};

/* Opens the screen on which the user writes a message to the selected player. The type is an
   e_message_send_type. */
void __fastcall online_message_open_composer(long controller_index, long type);

void __fastcall live_feedback_open_for_player(long controller_index);

/* Opens the feedback dialog of the message screen about the sender of the message. */
void __fastcall live_feedback_open_for_message(long controller_index);

/* Declines the invitation using the message and session id. If either is missing, only an online friend
   with an invitation on record can receive a reply. */
void __stdcall online_message_decline_game_invite(
	void *message, long controller_index, unsigned __int64 session_id);

/* The invitation uses the current session even when the selected player is outside the friends list. */
void __fastcall online_player_send_game_invite(long controller_index);

void __fastcall online_friend_request_accept(long controller_index);
void __fastcall online_friend_request_decline(long controller_index);

/* Declines the selected player's friend request and blocks further ones. */
void __fastcall online_friend_request_block(long controller_index);

/* Takes back the user's friend request to the selected player by removing the player from the friends. */
void __fastcall online_friend_request_cancel(long controller_index);

/* Marks a direct join so the online service gets a join request even if the friend is playing another
   title. In that case the game shows a notice and skips the lobby join. */
void __stdcall online_friend_join_with_mode(long controller_index, long mode);

/* Starts joining the selected friend with the default squad options. */
void __stdcall online_friend_join_selected(long controller_index);

/* A user selection needs both a message and a session id to accept the invitation and become a friend
   record. An existing friend record supplies the join target if either is missing. */
void __stdcall online_message_join_invited_game(
	long controller_index, void *message, unsigned __int64 session_id);

/* Declines the selected clan invitation and opens the task screen if the request starts. */
void __stdcall clan_invite_decline(long controller_index);

/* Declines the selected clan invitation and blocks further ones from that clan. */
void __stdcall clan_invite_block(long controller_index);

/* Tells whether the user can invite others to the squad now. If not, a dialog gives the reason: no fitting
   online session, matchmaking or a match in progress (states 6 to 8), no free place, or a closed lobby. */
bool __fastcall online_squad_can_form(long controller_index);

/* Asks the user to confirm removal of the selected friend. */
void __fastcall online_friend_prompt_removal(long controller_index);

/* Checks whether the user can leave the current clan and asks first, or accepts directly without a clan. */
void __fastcall clan_invite_begin_acceptance(long controller_index);

/* Ranks run from 0 to 3. */
void __stdcall clan_member_change_rank(long controller_index, long rank);

#endif
