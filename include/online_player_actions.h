/* The online menus let players reply to requests, join games, send messages, give feedback and manage
   their clan. A dialog can pause a join or a clan change until the player chooses what to do. */

#ifndef ONLINE_PLAYER_ACTIONS_H
#define ONLINE_PLAYER_ACTIONS_H

/* When joining a friend, the player can bring the squad along or leave it with a leader. */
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

/* Declines the selected player's game invitation. The message screen passes an s_online_message_view.
   The game reads its title ID and time through the matching fields of s_online_message_entry and uses
   them with the supplied session ID. With a null message or zero ID, only an online friend with an
   invitation on record can receive a reply. */
void __stdcall online_message_decline_game_invite(
	void *message, long controller_index, unsigned __int64 session_id);

/* Takes back the invitation to the current session that the user sent to the selected player, who need not be on the
   friends list.
   While connected, the caller must have a live party session with a listing ID.
   Otherwise this dereferences a null pointer. */
void __fastcall online_player_cancel_game_invite(long controller_index);

/* Accepts the selected player's friend request. */
void __fastcall online_friend_request_accept(long controller_index);

/* Declines the selected player's friend request. */
void __fastcall online_friend_request_decline(long controller_index);

/* Declines the selected player's friend request and blocks further ones. */
void __fastcall online_friend_request_block(long controller_index);

/* Takes back the user's friend request to the selected player by removing the player from the friends list. */
void __fastcall online_friend_request_cancel(long controller_index);

/* Starts joining the selected player's game. The e_friend_join_mode determines what happens to the squad.
   The selection must hold a friend record, which can also represent a clan member.
   The record must mark the player online and the session must allow joining.
   After any squad prompts, a player in another title causes the game to show a notice and skip
   the lobby join. */
void __stdcall online_friend_join_with_mode(long controller_index, long mode);

/* Starts joining the selected friend with the default squad options. */
void __stdcall online_friend_join_selected(long controller_index);

/* Starts joining the game in the selected player's invitation. The message screen passes
   an s_online_message_view. The game reads its title ID and time through the matching fields of
   s_online_message_entry. If the selection holds a user record, the game needs both the message
   and a nonzero session ID to accept the invitation and build a friend record for the join.
   If the selection already holds a friend record, a null message or zero ID leaves that record
   as the join target. */
void __stdcall online_message_join_invited_game(
	long controller_index, void *message, unsigned __int64 session_id);

/* Declines the selected clan invitation and opens the task screen if the request starts. */
void __stdcall clan_invite_decline(long controller_index);

/* Declines the selected clan invitation and blocks further ones from that clan. */
void __stdcall clan_invite_block(long controller_index);

/* Returns true if the user can invite others to the squad. The party must be online in multiplayer,
   outside matchmaking and matches, with an open or invite-only lobby and a free slot among the 16
   session slots. The check ignores a lower player limit set by the game. On failure, shows the user
   a dialog explaining why. */
bool __fastcall online_squad_can_form(long controller_index);

/* Asks the user to confirm removal of the selected friend. Confirmation also deletes plain messages
   received from that player. */
void __fastcall online_friend_prompt_removal(long controller_index);

/* Begins to accept the selected clan invitation. A user without a clan accepts it directly.
   The only leader of a clan with other members gets a warning and cannot leave.
   Other clan members are asked whether to leave their current clan. */
void __fastcall clan_invite_begin_acceptance(long controller_index);

/* Requests a change to the selected member's rank (e_clan_rank). NONE requests removal of the member
   or cancellation of a pending invitation. Changing or removing a member requires at least
   _clan_rank_may_change_members and a higher rank than the member's. Pending invitations bypass
   those checks. The new rank cannot exceed the caller's. Leadership requires confirmation. */
void __stdcall clan_member_change_rank(long controller_index, long rank);

#endif
