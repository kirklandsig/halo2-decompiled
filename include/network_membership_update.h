/* The host sends a roster as changes to machines, then changes to players, then a leader if needed.
   A peer can apply a complete roster without having seen any earlier version. */

#ifndef NETWORK_MEMBERSHIP_UPDATE_H
#define NETWORK_MEMBERSHIP_UPDATE_H

#include "network_session_records.h"
#include "layout_checks.h"

enum { k_membership_update_maximum_changes = 32 };

/* Every change names a session player slot. Only an addition sends the user ID, machine and local slot. */
enum e_membership_player_change_kind
{
	_membership_player_change_remove,
	_membership_player_change_add,
	_membership_player_change_update,

	k_membership_player_change_kind_count
};

/* One machine in the host update. NONE for the previous index adds it, NONE for the new index removes it. */
struct s_membership_member_change
{
	short previous_member_index;
	short new_member_index;
	dword machine_identity[sizeof(s_session_member_identity) / sizeof(dword)];
	union
	{
		bool has_property_update;  /* The validity flag and property changes follow. New members include every group. */
		byte has_property_update_byte;
	};
	union
	{
		bool has_valid_properties;  /* the member has supplied its settings */
		byte has_valid_properties_byte;
	};
	byte unknown2a[2];
	s_session_member_properties_update properties;
};
CHECK_SIZE(s_membership_member_change, 0x104);
CHECK_OFFSET(s_membership_member_change, previous_member_index, 0x0);
CHECK_OFFSET(s_membership_member_change, new_member_index, 0x2);
CHECK_OFFSET(s_membership_member_change, machine_identity, 0x4);
CHECK_OFFSET(s_membership_member_change, has_property_update, 0x28);
CHECK_OFFSET(s_membership_member_change, has_property_update_byte, 0x28);
CHECK_OFFSET(s_membership_member_change, has_valid_properties, 0x29);
CHECK_OFFSET(s_membership_member_change, has_valid_properties_byte, 0x29);
CHECK_OFFSET(s_membership_member_change, properties, 0x2c);

/* One player slot in the session. Removing a machine implicitly removes all its players. */
struct s_membership_player_change
{
	short player_index;
	short kind;                     /* an e_membership_player_change_kind */
	dword user_identity[sizeof(XUID) / sizeof(dword)];
	short member_index;
	short local_user_index;  /* slot on the member machine, 0 through 3 */
	/* Even an addition omits the controller, properties and voice flags when the controller is NONE. */
	byte has_property_update;
	byte unknown15[3];
	long controller_index;
	byte requested_properties[sizeof(s_player_properties)];  /* requested by the player's machine */
	byte assigned_properties[sizeof(s_player_properties)];   /* assigned by the host */
	long voice_flags;  /* Low word lists muted players by bit. High word holds e_voice_player_flag bits. */
};
CHECK_SIZE(s_membership_player_change, 0x140);
CHECK_OFFSET(s_membership_player_change, player_index, 0x0);
CHECK_OFFSET(s_membership_player_change, kind, 0x2);
CHECK_OFFSET(s_membership_player_change, user_identity, 0x4);
CHECK_OFFSET(s_membership_player_change, member_index, 0x10);
CHECK_OFFSET(s_membership_player_change, local_user_index, 0x12);
CHECK_OFFSET(s_membership_player_change, has_property_update, 0x14);
CHECK_OFFSET(s_membership_player_change, controller_index, 0x18);
CHECK_OFFSET(s_membership_player_change, requested_properties, 0x1c);
CHECK_OFFSET(s_membership_player_change, assigned_properties, 0xac);
CHECK_OFFSET(s_membership_player_change, voice_flags, 0x13c);

/* A peer must have base_version to apply the changes. NONE means a full roster, including the leader. */
struct s_membership_update
{
	s_message_header header;
	long update_version;
	long base_version;
	short member_change_count;
	short player_change_count;
	s_membership_member_change member_changes[k_membership_update_maximum_changes];
	s_membership_player_change player_changes[k_membership_update_maximum_changes];
	union
	{
		bool has_leader;
		byte has_leader_byte;
	};
	byte unknown4895[3];
	long leader_index;  /* member index, sent only when has_leader is set */
};
CHECK_SIZE(s_membership_update, 0x489c);
CHECK_OFFSET(s_membership_update, header, 0x0);
CHECK_OFFSET(s_membership_update, update_version, 0x8);
CHECK_OFFSET(s_membership_update, base_version, 0xc);
CHECK_OFFSET(s_membership_update, member_change_count, 0x10);
CHECK_OFFSET(s_membership_update, player_change_count, 0x12);
CHECK_OFFSET(s_membership_update, member_changes, 0x14);
CHECK_OFFSET(s_membership_update, player_changes, 0x2094);
CHECK_OFFSET(s_membership_update, has_leader, 0x4894);
CHECK_OFFSET(s_membership_update, has_leader_byte, 0x4894);
CHECK_OFFSET(s_membership_update, leader_index, 0x4898);

#endif
