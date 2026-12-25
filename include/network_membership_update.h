#ifndef NETWORK_MEMBERSHIP_UPDATE_H
#define NETWORK_MEMBERSHIP_UPDATE_H

#include "network_session_records.h"
#include "layout_checks.h"

struct s_membership_update_snapshot
{
	long version;
	long leader_index;
	long member_count;
	s_session_member members[16];
	long player_count;
	dword player_mask;
	s_network_session_player players[16];
};
CHECK_SIZE(s_membership_update_snapshot, 0x2494);
CHECK_OFFSET(s_membership_update_snapshot, version, 0x0);
CHECK_OFFSET(s_membership_update_snapshot, leader_index, 0x4);
CHECK_OFFSET(s_membership_update_snapshot, member_count, 0x8);
CHECK_OFFSET(s_membership_update_snapshot, members, 0xc);
CHECK_OFFSET(s_membership_update_snapshot, player_mask, 0x10d0);
CHECK_OFFSET(s_membership_update_snapshot, players, 0x10d4);

/* Each 0x104-byte record in member_changes describes a member machine. A missing previous index
   marks an addition. A missing new index marks a removal. */
struct s_membership_member_change
{
	short previous_member_index;
	short new_member_index;
	dword machine_identity[9];
	union { bool has_property_update; byte has_property_update_byte; };
	union { bool has_valid_properties; byte has_valid_properties_byte; };
	byte unknown2a[2];
	s_session_parameters_update properties;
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

/* Each 0x140-byte record in player_changes changes one player. Kind 0 removes the player, kind 1
   adds the player to a local slot and kind 2 updates an existing player. */
struct s_membership_player_change
{
	short player_index;
	short kind;
	dword user_identity[3];
	short member_index;
	short local_user_index;
	byte has_property_update;
	byte unknown15[3];
	long controller_index;
	byte requested_properties[0x90];
	byte assigned_properties[0x90];
	union { long voice_flags; dword voice_bits; };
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

struct s_membership_update
{
	s_message_header header;
	long update_version;
	long base_version;
	short member_change_count;
	short player_change_count;
	s_membership_member_change member_changes[32];
	s_membership_player_change player_changes[32];
	union { bool has_leader; byte has_leader_byte; };
	byte unknown4895[3];
	long leader_index;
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
