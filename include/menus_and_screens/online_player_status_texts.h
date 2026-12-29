/* The friends and clan lists share these status flags, text IDs and icon frames with the selected player screen.
   The file also holds the ranks of clan members (e_clan_rank) and the values for a friend's activity, lobby
   privacy and multiplayer mode (s_friend_presence_status in online_friends.h). */

#ifndef ONLINE_PLAYER_STATUS_TEXTS_H
#define ONLINE_PLAYER_STATUS_TEXTS_H

/* online_friend_get_flags sets the first nine bits. The lists also use flags from online_presence_get_flags,
   which can report a message and a received clan invitation. The menus track sent clan invitations too.
   Received requests and invitations come from the listed player. */
enum e_friend_flag_bit
{
	_friend_flag_online_bit = 0,
	_friend_flag_has_voice_bit,
	_friend_flag_playing_bit,
	_friend_flag_joinable_bit,
	_friend_flag_received_friend_request_bit,
	_friend_flag_sent_friend_request_bit,
	_friend_flag_received_game_invite_in_this_title_bit,
	_friend_flag_received_game_invite_bit,
	_friend_flag_sent_game_invite_bit,
	_friend_flag_has_message_bit,
	_friend_flag_received_clan_invite_bit,
	_friend_flag_sent_clan_invite_bit
};

/* The menus test these masks for presence, requests and invitations. */
enum
{
	k_friend_is_online_flag = 1 << _friend_flag_online_bit,
	k_friend_is_joinable_flag = 1 << _friend_flag_joinable_bit,
	k_friend_sent_game_invite_flag = 1 << _friend_flag_sent_game_invite_bit,
	k_friend_received_request_flag = 1 << _friend_flag_received_friend_request_bit,
	k_friend_sent_request_flag = 1 << _friend_flag_sent_friend_request_bit,
	k_friend_open_request_flags = k_friend_received_request_flag | k_friend_sent_request_flag,
	k_friend_received_game_invite_flags = (1 << _friend_flag_received_game_invite_in_this_title_bit) |
		(1 << _friend_flag_received_game_invite_bit),
	k_friend_received_clan_invite_flag = 1 << _friend_flag_received_clan_invite_bit,
	k_friend_sent_clan_invite_flag = 1 << _friend_flag_sent_clan_invite_bit,
	k_friend_open_clan_invite_flags = k_friend_received_clan_invite_flag | k_friend_sent_clan_invite_flag,
	/* On a matching presence result, the friends list clears these flags for a pending friend request and the
	   clan list for a pending clan invitation. If the player appears on both lists, neither clears them.
	   Both then use the flags from the friends list. */
	k_friend_presence_flags = k_friend_is_online_flag | (1 << _friend_flag_has_voice_bit) |
		(1 << _friend_flag_playing_bit) | k_friend_is_joinable_flag
};

/* The rank of a clan member, lowest first. Higher ranks keep the rights of lower ranks. The service supplies
   privilege bits in dwPrivileges. online_team_member_get_details replaces them with the clan rank. */
enum e_clan_rank
{
	_clan_rank_lowest = 0,
	_clan_rank_may_invite,         /* New members can invite players and message the clan. */
	_clan_rank_may_change_members, /* the rank of lower members, and remove them */
	_clan_rank_leader,             /* the user who made the clan has it first */

	k_clan_rank_count
};

/* What a friend is doing in this game (s_friend_presence_status::state). The local menus normally publish menus,
   campaign or multiplayer. Friends can also report the unused states 2 to 4. */
enum
{
	_friend_presence_in_menus = 1,
	_friend_presence_unused_2,
	_friend_presence_unused_3,
	_friend_presence_unused_4,
	_friend_presence_in_campaign,
	_friend_presence_in_multiplayer
};

/* s_friend_presence_status::lobby_privacy, the party's privacy plus one, or 0 without a party. */
enum
{
	_friend_lobby_none = 0,
	_friend_lobby_open,
	_friend_lobby_invite_only,
	_friend_lobby_closed
};

/* The multiplayer mode tells whether the friend uses matchmaking and whether the playlist limits
   party size. A hopper is a matchmaking playlist. The game sends zero outside multiplayer. */
enum
{
	_friend_not_in_multiplayer = 0,
	_friend_plays_without_hopper = 1,
	_friend_plays_in_limited_hopper,
	_friend_plays_in_open_hopper
};

/* String IDs for the player lists and the selected player screen. */
enum
{
	_player_text_offline = 0x700024e,
	_player_text_not_a_contact = 0x12000280,
	_player_text_no_activity = 0xe00024f,
	_player_text_name_and_clan = 0x220006bd,
	_player_text_name_and_clan_rank = 0x280006be,
	_player_text_activity_time = 0x13000264,
	_player_text_session_time = 0x15000265,
	_player_text_playing_title = 0x1500025d,
	_player_text_last_title = 0x1400025c,

	_player_text_in_lobby = 0x11000253,
	_player_text_in_menus = 0xe000258,
	_player_text_in_campaign = 0x17000259,
	_player_text_in_multiplayer_game = 0x1900025a,
	_player_text_in_hopper_game = 0x1500025b,
	_player_text_invite_only = 0x12000255,
	_player_text_closed = 0xd000254,
	_player_text_joinable = 0xf000256,
	_player_text_not_joinable = 0x13000257,

	/* These strings describe the friend's last activity by s_friend_presence_status::state.
	   The player row has code to append one to _player_text_last_title, but that branch is unreachable.
	   The earlier branch handles every recognized presence because recognition requires this title. */
	_player_text_last_in_menus = 0x1200025e,
	_player_text_last_unused_2 = 0x1600025f,
	_player_text_last_unused_3 = 0x11000260,
	_player_text_last_unused_4 = 0x1e000261,
	_player_text_last_in_campaign = 0x14000262,
	_player_text_last_in_multiplayer = 0x1b000263,

	_player_text_recent_player = 0xd00027f,

	/* the requests and invitations that a row tells about */
	_player_text_received_friend_request = 0x16000266,
	_player_text_sent_friend_request = 0x12000267,
	_player_text_invite_from_other_title = 0x1a000268,
	_player_text_invite_from_this_title = 0x15000269,
	_player_text_received_clan_invite = 0x140002e8,
	_player_text_sent_clan_invite = 0x100002e9,

	/* The empty row at the end of a list. The options of the friends and of the clan show the first two as well. */
	_player_text_add_friend = 0x1600029e,
	_player_text_invite_player_to_clan = 0x180002a2,
	_player_text_empty_row_without_clan = 0xb0002e7,

	_player_text_same_leader_machine = 0x18000250,
	_player_text_in_your_party = 0x14000251,
	_player_text_in_your_session = 0x13000252,

	_player_text_pre_game_open_slots = 0x1500026b,
	_player_text_pre_game_used_slots = 0x1700026c,
	_player_text_in_game_open_slots = 0x1500026f,
	_player_text_in_game_used_slots = 0x17000270,
	_player_text_post_game_open_slots = 0x1600026d,
	_player_text_post_game_used_slots = 0x1800026e,
	_player_text_joining = 0xe000271,
	_player_text_matchmaking_used_slots = 0x1300043d,
	_player_text_in_match_used_slots = 0x16000272,

	/* What the party is for, outside a game or match. Campaign and custom game share _party_purpose_own_game. */
	_player_text_campaign = 0xe000276,
	_player_text_custom_game = 0x12000273,
	_player_text_unused_party_purpose = 0xe000274,  /* for k_unused_party_purpose, which no host sends */
	_player_text_other_party_purpose = 0xf000275,   /* for the one purpose that remains, matchmaking */
	_player_text_level = 0x30005f4,
	_player_text_teams_and_game = 0x9000277,
	_player_text_teams = 0x4000278,
	_player_text_no_teams = 0x3000279,
	_player_text_time_left = 0x1400027c,
	_player_text_time_played = 0x1200027d,
	_player_text_player_scores = 0xc00027a,
	_player_text_team_scores = 0xa00027b,
	_player_text_player_name = 0x1200027e
};

/* find_child counts labels and images separately from zero in each player row. */
enum
{
	_row_label_name = 0,
	_row_label_status = 1,
	_row_image_messages = 3,
	_row_image_voice = 4,
	_row_image_session = 5
};

/* The frames of the message icon. Frames 9 to 16 show two to nine messages, frames 20 to 27 the same together with a
   game invitation from the player. */
enum
{
	_message_frame_received_request = 1,
	_message_frame_sent_request = 2,
	_message_frame_one_message = 6,
	_message_frame_sent_game_invite = 7,
	_message_frame_many_messages = 17,
	_message_frame_game_invite = 18,
	_message_frame_many_messages_with_invite = 28
};

/* From two messages on, one of the two offsets plus the number of messages gives the frame. From k_first_many_messages
   on, all numbers share one frame, or another one with a game invitation. */
enum
{
	k_message_frame_count_offset = 7,
	k_message_frame_invite_count_offset = 18,
	k_first_many_messages = 10
};

/* The frames of the session icon and of the voice icon. */
enum
{
	_session_frame_online = 0,
	_session_frame_in_party = 19,
	_session_frame_on_leader_machine = 29,

	_voice_frame_muted = 3,
	_voice_frame_can_talk = 4,
	_voice_frame_cannot_talk = 5,
	_voice_frame_speaking = 30
};

#endif
