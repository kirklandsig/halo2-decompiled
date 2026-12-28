/* The online menus let players reply to requests, join games, send messages, give feedback and manage
   their clan. A dialog can pause a join or a clan change until the player chooses what to do. */

#ifndef ONLINE_PLAYER_ACTIONS_H
#define ONLINE_PLAYER_ACTIONS_H

/* When joining a friend, a squad member can leave the squad and a leader can bring it or choose a successor. */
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

/* Declines the selected player's game invitation while connected. Pass an s_online_message_view
   and session ID. The title ID and time use the matching s_online_message_entry fields.
   With a null message or zero session ID, only a friend record showing an online player
   and a received invitation permits a reply. */
void __stdcall online_message_decline_game_invite(
	void *message, long controller_index, unsigned __int64 session_id);

/* Takes back the invitation to the current session that the user sent to the selected player, who need not be on the
   friends list.
   While connected, the caller must have a live party session with a listing ID.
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
   Local matchmaking or a starting or active match blocks the join. For another title,
   the game reports the direct join after squad prompts and shows a notice instead of joining. */
void __stdcall online_friend_join_with_mode(long controller_index, long mode);

/* Starts joining the selected friend with the default squad options. */
void __stdcall online_friend_join_selected(long controller_index);

/* Starts joining the game in the selected player's invitation. A user record needs an s_online_message_view
   and a nonzero session ID to build a friend record and try to accept before the join checks.
   An existing friend record remains the join target without both inputs. Any reply then follows the squad prompts. */
void __stdcall online_message_join_invited_game(
	long controller_index, void *message, unsigned __int64 session_id);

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
   A sole leader gets a warning and cannot leave unless the member count is one.
   Otherwise the game asks whether to leave and checks leadership again on confirmation. */
void __fastcall clan_invite_begin_acceptance(long controller_index);

/* Requests a change to the selected member's rank (e_clan_rank). NONE requests removal of the member
   or cancellation of a pending invitation. Changing or removing a member requires at least
   _clan_rank_may_change_members and a higher rank than the member's. Pending invitations bypass
   those checks. The new rank cannot exceed the caller's. Leadership requires confirmation. */
void __stdcall clan_member_change_rank(long controller_index, long rank);

#endif
