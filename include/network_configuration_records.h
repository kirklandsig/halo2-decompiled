#ifndef NETWORK_CONFIGURATION_RECORDS_H
#define NETWORK_CONFIGURATION_RECORDS_H

#include "base_definitions.h"
#include <wchar.h>

// The network configuration (retail 0x4ce040, 0x1730 bytes): the tuning values of the
// network session, the simulation and the bandwidth controller. network_configuration_set_defaults
// fills it in; it can be replaced by a .dat configuration file (the wide string in
// src/network_tuning_defaults.cpp), downloaded from Xbox Live title storage through the online file g_network_configuration_online_file. The field names give their offsets.

struct s_connection_config
{
	long retry_interval;
	long retry_count;
	long connect_timeout;
	long establish_timeout;
};

struct s_network_configuration_levels
{
	long base;
	long values[17];
};

struct s_network_configuration_entry_d20
{
	real real0;
	long value4;
	real real8;
	real realc;
	real real10;
};

/* The handler passes the 32 bits at +8 as an integer argument. */
struct s_simulation_event_configuration
{
	real unknown00;
	long unknown04;
	long unknown08;
	real unknown0c;
	real unknown10;
};

typedef char assert_network_event_record_size[(sizeof(s_network_configuration_entry_d20) == 0x14 &&
	sizeof(s_simulation_event_configuration) == 0x14) ? 1 : -1];

struct s_network_configuration_entry_f28
{
	real real0;
	real real4;
	real real8;
	real realc;
	byte unknown10[0x4];
	real real14;
	real real18;
	real real1c;
	long value20;
	long value24;
	real real28;
	real real2c;
	long value30;
	real real34;
	real real38;
	real real3c;
	real real40;
	real real44;
	real real48;
};

/* Entity readers use the weight, the maximum distance and the update block at +0x10. */
struct s_creation_weight
{
	real weight;
	real maximum_distance;
	byte unknown08[8];
	byte update[0x3c];
};

typedef char assert_creation_weight_size[(sizeof(s_network_configuration_entry_f28) == 0x4c &&
	sizeof(s_creation_weight) == 0x4c) ? 1 : -1];

struct s_network_configuration
{
	byte unknown0[0x10];
	real real10;
	long value14;
	long value18;
	long value1c;
	long value20;
	real real24;
	long value28;
	long value2c;
	long value30;
	real real34;
	real real38;
	real real3c;
	long value40[17];
	long value84[17];
	long valuec8;
	long valuecc;
	long valued0;
	long valued4;
	long valued8;
	long valuedc;
	long valuee0;
	long valuee4;
	s_network_configuration_levels levels[2];
	long value178;
	long value17c;
	long value180;
	long value184;
	long value188;
	long value18c;
	long value190;
	long value194;
	long value198;
	long value19c;
	long value1a0;
	long value1a4;
	long value1a8;
	bool flag1ac;
	byte unknown1ad[0x3];
	long value1b0;
	byte unknown1b4[0x4];
	long value1b8;
	long value1bc;
	long value1c0[10];
	long value1e8;
	long value1ec;
	long value1f0;
	long value1f4;
	long value1f8;
	long value1fc[9][9];
	long value340;
	long value344;
	double value348;
	long value350;
	long value354;
	long value358;
	long value35c;
	long value360;
	long value364;
	long value368;
	long value36c;
	long value370;
	long value374;
	short value378[255];
	short value576[255];
	long value774[128];
	char value974[128];
	char value9f4[128];
	long valuea74[64];
	long valueb74[64];
	long valuec74;
	long valuec78;
	long valuec7c;
	long valuec80;
	long valuec84;
	long valuec88;
	long valuec8c;
	long valuec90;
	long valuec94;
	long valuec98;
	long valuec9c;
	long valueca0;
	long valueca4;
	real realca8;
	real realcac;
	real realcb0;
	real realcb4;
	real realcb8;
	real realcbc;
	real realcc0;
	long valuecc4;
	long valuecc8;
	real realccc;
	real realcd0;
	real realcd4;
	real realcd8;
	long valuecdc;
	union
	{
		struct
		{
			long valuece0;
			long valuece4;
			long valuece8;
			long valuecec;
			long valuecf0;
			long valuecf4;
			long valuecf8;
			long valuecfc;
		};
		long quality_ranges[4][2];
	};
	long valued00;
	real reald04;
	long valued08;
	long valued0c;
	long valued10;
	long valued14;
	long valued18;
	long valued1c;
	union
	{
		s_network_configuration_entry_d20 entries_d20[26];
		s_simulation_event_configuration event_definitions[26];
	};
	union
	{
		s_network_configuration_entry_f28 entries_f28[17];
		s_creation_weight creation_weights[17];
	};
	long value1434;
	real real1438;
	long value143c;
	real real1440;
	real real1444;
	real real1448;
	real real144c;
	real real1450;
	long value1454;
	long value1458;
	long value145c;
	long value1460;
	long value1464;
	long value1468;
	long value146c;
	long value1470;
	long value1474;
	long value1478;
	long value147c;
	long value1480;
	long value1484;
	long value1488;
	long value148c;
	long value1490;
	long value1494;
	long value1498;
	long value149c;
	long value14a0;
	long value14a4;
	byte unknown14a8[0x1c];
	long value14c4;
	long value14c8;
	long value14cc;
	long value14d0;
	byte unknown14d4[0x14];
	long value14e8;
	long value14ec;
	long value14f0;
	long value14f4;
	long value14f8;
	byte unknown14fc[0x10];
	long value150c;
	long value1510;
	long value1514;
	long value1518;
	long value151c;
	long value1520;
	long value1524;
	long value1528;
	long value152c;
	real real1530;
	real real1534;
	real real1538;
	long value153c;
	real real1540;
	real real1544;
	real real1548;
	real real154c;
	real real1550;
	real real1554;
	real real1558;
	byte unknown155c[0x24];
	long value1580;
	real real1584;
	real real1588;
	real real158c;
	real real1590;
	long value1594;
	long value1598;
	long value159c;
	long value15a0;
	real real15a4;
	long value15a8;
	long value15ac;
	real real15b0;
	long value15b4;
	long value15b8;
	real real15bc;
	long value15c0;
	long value15c4;
	long value15c8;
	long value15cc;
	long value15d0;
	long value15d4;
	long value15d8;
	long value15dc;
	long value15e0;
	bool flag15e4;
	byte unknown15e5[0x3];
	long value15e8;
	long value15ec;
	long value15f0;
	long value15f4;
	long value15f8;
	long value15fc;
	long value1600;
	long value1604;
	long value1608;
	long value160c;
	long value1610;
	long value1614;
	real real1618;
	long value161c;
	real real1620;
	long value1624;
	long value1628;
	long value162c;
	real real1630;
	long value1634;
	real real1638;
	long value163c;
	long value1640;
	long value1644;
	long value1648;
	real real164c;
	long value1650;
	long value1654;
	long value1658;
	long value165c;
	long value1660;
	real real1664;
	real real1668;
	long value166c;
	real real1670;
	long value1674;
	long value1678;
	long value167c;
	long value1680;
	long value1684;
	long value1688;
	long value168c;
	long value1690;
	union
	{
		struct
		{
			long value1694;
			long value1698;
			long value169c;
			long value16a0;
		};
		s_connection_config connection;
	};
	long value16a4;
	long value16a8;
	long value16ac;
	long value16b0;
	long value16b4;
	long value16b8;
	long value16bc;
	long value16c0;
	long value16c4;
	long value16c8;
	long value16cc;
	long value16d0;
	long value16d4;
	long value16d8;
	long value16dc;
	long value16e0;
	long value16e4;
	real real16e8;
	long value16ec;
	long value16f0;
	real real16f4;
	real real16f8;
	bool flag16fc;
	byte unknown16fd[0x3];
	long value1700;
	long value1704;
	bool flag1708;
	byte unknown1709[0x3];
	dword value170c;
	dword value1710;
	real real1714;
	long value1718;
	real real171c;
	long value1720;
	long value1724;
	long value1728;
	long value172c;
};

typedef char assert_network_configuration_size[(sizeof(s_network_configuration) == 0x1730) ? 1 : -1];

// an online file: a buffer that can be refreshed from Xbox Live title storage
struct s_online_file;

struct s_online_file_definition
{
	long unknown0;
	wchar_t const *file_name;
	long unknown8;
	long unknownc;
	bool (__stdcall *initialize_defaults)(s_online_file *file);
	long unknown14;
	long unknown18;
};

struct s_online_file
{
	s_online_file_definition const *definition;
	union
	{
		struct
		{
			byte flags;
			byte unknown5[3];
		};
		struct
		{
			word field_4;
			word field_6;
		};
	};
	long unknown8;
	long unknownc;
	long unknown10;
	long unknown14;
	long unknown18;
	long unknown1c;
	long unknown20;
	void *buffer;
	long buffer_size;
	long unknown2c;
};

extern s_network_configuration g_network_tuning_configuration;
#define g_network_configuration g_network_tuning_configuration
extern s_online_file g_network_configuration_online_file;

/* The event senders read the timeout at +4 in each 0x14-byte entry. */
#define g_simulation_event_damage_aftermath_timeout (g_network_configuration.entries_d20[0].value4)
#define g_simulation_event_section_damage_timeout (g_network_configuration.entries_d20[1].value4)
#define g_simulation_event_surface_damage_timeout (g_network_configuration.entries_d20[2].value4)
#define g_simulation_event_projectile_attached_timeout (g_network_configuration.entries_d20[3].value4)
#define g_simulation_event_projectile_effect_timeout (g_network_configuration.entries_d20[4].value4)
#define g_simulation_event_projectile_impact_timeout (g_network_configuration.entries_d20[5].value4)
#define g_simulation_event_projectile_object_impact_timeout (g_network_configuration.entries_d20[6].value4)
#define g_simulation_event_game_engine_timeout (g_network_configuration.entries_d20[7].value4)
#define g_simulation_event_vehicle_board_timeout (g_network_configuration.entries_d20[8].value4)
#define g_simulation_event_pickup_timeout (g_network_configuration.entries_d20[9].value4)
#define g_simulation_event_weapon_effect_timeout (g_network_configuration.entries_d20[10].value4)
#define g_simulation_event_vehicle_exit_timeout (g_network_configuration.entries_d20[11].value4)
#define g_simulation_event_weapon_fire_timeout (g_network_configuration.entries_d20[12].value4)
#define g_simulation_event_weapon_reload_timeout (g_network_configuration.entries_d20[13].value4)
#define g_simulation_event_grenade_start_timeout (g_network_configuration.entries_d20[14].value4)
#define g_simulation_event_melee_start_timeout (g_network_configuration.entries_d20[15].value4)
#define g_simulation_event_weapon_pickup_timeout (g_network_configuration.entries_d20[16].value4)
#define g_simulation_event_weapon_put_away_timeout (g_network_configuration.entries_d20[17].value4)
#define g_simulation_event_weapon_drop_timeout (g_network_configuration.entries_d20[18].value4)
#define g_simulation_event_vehicle_flip_timeout (g_network_configuration.entries_d20[19].value4)
#define g_simulation_event_vehicle_trick_timeout (g_network_configuration.entries_d20[20].value4)
#define g_simulation_event_device_touch_timeout (g_network_configuration.entries_d20[21].value4)
#define g_simulation_event_grenade_release_timeout (g_network_configuration.entries_d20[22].value4)
#define g_simulation_event_vehicle_entry_timeout (g_network_configuration.entries_d20[24].value4)
#define g_simulation_event_player_boot_timeout (g_network_configuration.entries_d20[25].value4)

void network_configuration_initialize();
void network_configuration_set_defaults();

#endif
