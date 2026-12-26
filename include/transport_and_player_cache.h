/* The transport layer stores its addresses, quality of service probes and bandwidth estimate here.
   A separate cache keeps names, appearances and levels for local players, recent players and players
   looked up by the menus. */

#ifndef TRANSPORT_AND_PLAYER_CACHE_H
#define TRANSPORT_AND_PLAYER_CACHE_H

#include "base_definitions.h"
#include "layout_checks.h"
#include "machine_address.h"
#include "network_address_checks.h"

/* Preferences save three histories in one array. Each holds up to eight rates in bits per second. */
enum
{
	k_bandwidth_sample_limit = 8,

	k_probe_rate_count_slot = 0,
	k_probe_rates_slot = 1,
	k_measurement_count_slot = k_probe_rates_slot + k_bandwidth_sample_limit,
	k_peak_rates_slot,
	k_smoothed_rates_slot = k_peak_rates_slot + k_bandwidth_sample_limit,
	/* probes that beat the measured estimate by more than the margin since the last saved measurement */
	k_faster_probe_count_slot = k_smoothed_rates_slot + k_bandwidth_sample_limit,

	k_bandwidth_sample_slot_count
};

/* The transport keeps the console address and session registry as raw bytes. */
enum
{
	k_xnet_address_bytes = 36,
	k_session_key_registry_bytes = 256 /* eight s_xnet_registry_entry records in xnet_key_registry.h */
};

struct s_record_pool;
struct s_network_observer;

/* The estimator reads s_network_configuration starting at sample_trim_fraction. Rates are in bits per second. */
struct s_estimate_configuration
{
	real trim; /* the share of samples left out at each end */
	long minimum_samples; /* hosting measurements needed before using the peak and smoothed rates */
	long reserve; /* subtracted from the smoothed rate */
	long minimum; /* floor for either a measured or a probe-only estimate */
	long minimum_measurement_time; /* milliseconds */
	/* If either rate falls below the estimate, the fraction of unconstrained measurement periods
	   must be below this limit to save the sample. */
	real maximum_over_threshold_fraction;
	long probe_grace_count; /* faster probes that change nothing yet */
	long probe_growth_margin; /* how far a probe must beat the estimate to count */
	long step; /* increase per faster probe after the grace count, up to the trimmed mean probe rate */
};

/* The title addresses belong to this console. Check has_own_address before using them because
   transport_title_address_forget clears the flags but leaves the address bytes in place. */
struct s_transport_and_bandwidth_globals
{
	byte is_address_cache_ready; /* transport_get_random_bytes can use the network library */
	/* Tells that the query for the title address has finished and need not be repeated */
	bool is_title_address_resolved;
	/* Tells whether the title has a network address */
	bool has_own_address;
	/* Holds the full network address of this console as other consoles need it */
	byte title_xnet_address[k_xnet_address_bytes];
	byte field_27;
	/* An address lookup stores the IPv4 address with port zero or leaves this field zeroed. */
	s_network_address_and_port title_ip_address;
	/* Holds the six bytes of the Ethernet address that identify this machine */
	byte hardware_address[sizeof(s_machine_address)];
	byte field_42[2];
	byte key_registry[k_session_key_registry_bytes];
	/* Tells whether the pool of QoS attempts may be used */
	bool are_qos_attempts_available;
	byte field_145[3];
	/* Holds the pool of the QoS attempts, up to 32 at a time */
	s_record_pool *qos_attempts;
	long field_14c;
	/* Tells whether the bandwidth estimate has been set up */
	bool is_estimator_initialized;
	byte field_151[3];
	/* Points to the network observer whose traffic is measured and which receives the estimate */
	s_network_observer *observer;
	s_estimate_configuration *estimate_configuration;
	/* Tells whether the saved samples have been copied from the preferences */
	bool has_loaded_samples;
	byte field_15d[3];
	long bandwidth_samples[k_bandwidth_sample_slot_count];
	/* Tells whether the bandwidth is estimated, which is from online logon to logoff */
	bool is_estimation_enabled;
	/* set from bandwidth_estimate_begin_measurement to bandwidth_estimate_end_measurement */
	bool is_measuring;
	byte field_1ce[2];
	long measurement_start_time;  /* in milliseconds */
	bool has_measured_rate; /* the estimate uses hosting measurements */
	byte field_1d5[3];
	/* in bits per second, or NONE without an estimate (bandwidth_estimate_recalculate) */
	long estimated_bandwidth;
	/* the most players the estimate supports, 16 without one */
	long player_limit;
};

CHECK_OFFSET(s_transport_and_bandwidth_globals, title_ip_address, 0x28);
CHECK_LAYOUT(offsetof(s_transport_and_bandwidth_globals, key_registry) == 0x44 &&
	offsetof(s_transport_and_bandwidth_globals, qos_attempts) == 0x148 &&
	offsetof(s_transport_and_bandwidth_globals, estimated_bandwidth) == 0x1d8 &&
	sizeof(s_transport_and_bandwidth_globals) == 0x1e0);

/* The player cache saves this record as a single file. The entries stay sorted by player identifier.
   One list orders entries by last use for eviction. The other orders the recent-player menu.
   Both include players without the met flag. NONE marks the ends of an empty list. */
struct s_recent_players_file
{
	/* The file stores s_player_configuration_cache_entry records from recent_player_records.h. */
	enum
	{
		k_recent_player_limit = 350,
		k_recent_player_entry_bytes = 104
	};

	long format_version;
	/* Holds the checksum of the cache from its entry count on */
	long checksum;
	long entry_count;
	long newest_used_index;
	long oldest_used_index; /* a full cache evicts this entry first */
	long newest_met_index;
	long oldest_met_index;
	byte entries[k_recent_player_limit * k_recent_player_entry_bytes];
};

CHECK_LAYOUT(offsetof(s_recent_players_file, entry_count) == 0x8 &&
	offsetof(s_recent_players_file, entries) == 0x1c &&
	sizeof(s_recent_players_file) == 0x8e4c);

extern s_transport_and_bandwidth_globals g_transport_and_bandwidth_globals;
extern s_recent_players_file g_recent_players_file;

#endif
