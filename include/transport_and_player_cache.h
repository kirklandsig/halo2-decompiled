/* The transport layer stores its addresses, quality of service probes and bandwidth estimate here.
   A separate cache tracks recently met players. */
#ifndef TRANSPORT_AND_PLAYER_CACHE_H
#define TRANSPORT_AND_PLAYER_CACHE_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_record_pool;
struct s_network_observer;

/* What the saved preferences keep of the bandwidth estimate, as places in one list of numbers: the last eight
   rates of probes, and the peak and the smoothed rate of the last eight measurements while hosting. */
enum
{
	k_bandwidth_sample_limit = 8,

	k_probe_rate_count_slot = 0,
	k_probe_rates_slot = 1,
	k_measurement_count_slot = k_probe_rates_slot + k_bandwidth_sample_limit,
	k_peak_rates_slot,
	k_smoothed_rates_slot = k_peak_rates_slot + k_bandwidth_sample_limit,
	/* counts the probes since the last measurement that beat the estimate by a margin */
	k_faster_probe_count_slot = k_smoothed_rates_slot + k_bandwidth_sample_limit,

	k_bandwidth_sample_slot_count
};

/* The settings of the estimate, from s_network_configuration::sample_trim_fraction on. Rates are in bits per
   second. */
struct s_estimate_configuration
{
	real trim;                      /* the share of samples left out at each end */
	long minimum_samples;
	long reserve;
	long minimum;
	long minimum_measurement_time;  /* in milliseconds */
	real maximum_over_threshold_fraction;
	long probe_grace_count;         /* faster probes that change nothing yet */
	long probe_growth_margin;
	long step;                      /* what each further one adds */
};

/* The title addresses belong to this console. Check has_own_address before using them because
   transport_title_address_forget clears the flags but leaves the address bytes in place. */
struct s_transport_and_bandwidth_globals
{
	byte is_address_cache_ready;
	/* Tells that the query for the title address has finished and need not be repeated */
	bool is_title_address_resolved;
	/* Tells whether the title has a network address */
	bool has_own_address;
	/* Holds the full network address of this console as other consoles need it */
	byte title_xnet_address[36];
	byte field_27;
	/* An address lookup stores the IPv4 address with port zero or leaves this field zeroed. */
	byte title_ip_address[20];
	/* Holds the six bytes of the Ethernet address that identify this machine */
	byte hardware_address[6];
	byte field_42[2];
	/* Each of the eight slots holds one s_xnet_registry_entry. */
	byte key_registry[256];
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
	bool has_measured_rate;
	byte field_1d5[3];
	/* in bits per second, or NONE without an estimate (bandwidth_estimate_recalculate) */
	long estimated_bandwidth;
	/* the most players the estimate supports, 16 without one */
	long player_limit;
};

CHECK_LAYOUT(offsetof(s_transport_and_bandwidth_globals, key_registry) == 0x44 &&
    offsetof(s_transport_and_bandwidth_globals, qos_attempts) == 0x148 &&
    offsetof(s_transport_and_bandwidth_globals, estimated_bandwidth) == 0x1d8 &&
    sizeof(s_transport_and_bandwidth_globals) == 0x1e0);

extern s_transport_and_bandwidth_globals g_transport_and_bandwidth_globals;

/* The cache of recently met players (src/recent_players_cache.cpp), laid out as in the file that
   player_configuration_cache_load reads and player_configuration_cache_save writes. The checksum covers the
   0x8e44 bytes from entry_count on. The four indices are the ends of two lists that run through the entries:
   by last use and by last meeting. */
struct s_recent_players_file
{
	long format_version;
	/* Holds the checksum of the cache from its entry count on */
	long checksum;
	/* Holds the number of players in the cache, 350 at most */
	long entry_count;
	/* Holds the index of the entry used last, the head of the use order, or -1 */
	long newest_used_index;
	/* Holds the index of the entry unused for longest, which a full cache drops first, or -1 */
	long oldest_used_index;
	/* Holds the index of the player met last, where lists of recent players start, or -1 */
	long newest_met_index;
	/* Holds the index of the entry at the end of the order of last meeting, or -1 */
	long oldest_met_index;
	/* Holds the entries of the cache, sorted by player identifier */
	byte entries[350 * 104];
};

CHECK_LAYOUT(offsetof(s_recent_players_file, entry_count) == 0x8 &&
    offsetof(s_recent_players_file, entries) == 0x1c &&
    sizeof(s_recent_players_file) == 0x8e4c);

extern s_recent_players_file g_recent_players_file;


#endif
