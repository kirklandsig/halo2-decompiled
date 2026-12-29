/* The transport layer stores the console's addresses, the session key registry, quality of service
   probes and the upload bandwidth estimate here. */

#ifndef TRANSPORT_AND_BANDWIDTH_H
#define TRANSPORT_AND_BANDWIDTH_H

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

/* The part of s_network_configuration that the estimator reads, from sample_trim_fraction to estimate_growth_step, with
   the same names. Rates are in bits per second. */
struct s_estimate_configuration
{
	real sample_trim_fraction; /* the share of samples left out at each end */
	long minimum_sample_count; /* hosting measurements needed before using the peak and smoothed rates */
	long bandwidth_reserve; /* subtracted from the smoothed rate */
	long minimum_bandwidth_estimate; /* floor for either a measured or a probe-only estimate */
	long minimum_measurement_time; /* milliseconds */
	/* Limit for the fraction of unconstrained periods in a hosting measurement. If either the peak
	   or the smoothed rate falls below the estimate, the fraction must be below this limit to save
	   the sample. A period is unconstrained when enough active channels meet their packet rate
	   targets. A channel limited by the bandwidth budget must also meet the required delivery rate
	   to count. network_observer_get_bandwidth reports the fraction. */
	real maximum_unconstrained_fraction;
	long probe_grace_count; /* faster probes that change nothing yet */
	long probe_growth_margin; /* how far a probe must beat the estimate to count */
	long estimate_growth_step; /* increase per faster probe after the grace count, up to the trimmed mean probe rate */
};

/* The title addresses belong to this console. Check has_own_address before using them because
   transport_title_address_forget clears the flags but leaves the address bytes in place. */
struct s_transport_and_bandwidth_globals
{
	byte is_address_cache_ready; /* set once startup has cleared the addresses and keys below. transport_get_random_bytes then uses the network library */
	/* Tells that the query for the title address has finished and need not be repeated */
	bool is_title_address_resolved;
	/* Tells whether the title has a network address */
	bool has_own_address;
	/* Holds the full network address of this console as other consoles need it */
	byte title_xnet_address[k_xnet_address_bytes];
	byte padding_before_title_ip_address;
	/* An address lookup stores the IPv4 address with port zero or leaves this field zeroed. */
	s_network_address_and_port title_ip_address;
	/* Holds the six bytes of the Ethernet address that identify this machine */
	byte hardware_address[sizeof(s_machine_address)];
	byte padding_before_key_registry[2];
	byte key_registry[k_session_key_registry_bytes];
	/* A quality of service (QoS) lookup measures connections to other consoles or to the online service.
	   This flag says whether the allocated pool is ready for either kind of lookup. */
	bool are_qos_attempts_available;
	byte padding_before_qos_attempts[3];
	/* Holds up to 32 simultaneous QoS lookups. */
	s_record_pool *qos_attempts;
	long unknown_between_qos_and_estimator;
	/* Tells whether the bandwidth estimate has been set up */
	bool is_estimator_initialized;
	byte padding_before_observer[3];
	/* Points to the network observer whose traffic is measured and which receives the estimate */
	s_network_observer *observer;
	s_estimate_configuration *estimate_configuration;
	/* Tells whether the saved samples have been copied from the preferences */
	bool has_loaded_samples;
	byte padding_before_bandwidth_samples[3];
	long bandwidth_samples[k_bandwidth_sample_slot_count];
	/* Tells whether the bandwidth is estimated, which is from online logon to logoff */
	bool is_estimation_enabled;
	/* set from bandwidth_estimate_begin_measurement to bandwidth_estimate_end_measurement */
	bool is_measuring;
	byte padding_before_measurement_start_time[2];
	long measurement_start_time;  /* in milliseconds */
	bool has_measured_rate; /* the estimate uses hosting measurements */
	byte padding_before_estimated_bandwidth[3];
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

extern s_transport_and_bandwidth_globals g_transport_and_bandwidth_globals;

#endif
