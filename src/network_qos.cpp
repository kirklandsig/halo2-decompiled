// @flags /O2 /Ob1 /Gr
/* The game probes other machines and the online service to measure connection quality.
   One handle in the transport's probe pool tracks all the targets of a lookup. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "network_qos.h"
#include <xtl.h>
#include <string.h>
#include "record_pool.h"

/* Each entry in g_transport_and_bandwidth_globals.qos_attempts occupies eight bytes. The transport sets
   g_transport_and_bandwidth_globals.are_qos_attempts_available once the pool is ready. */
struct s_qos_handle
{
	short salt;
	short state;
	XNQOS *qos;
};

struct s_qos_target
{
	XNKID kid;
	XNKEY key;
	XNADDR xna;
};

/* The lookup kind selects the probe count per target and the default bandwidth in bits per second. */
static const long g_qos_lookup_probe_counts[2] = { 8, 0 };
static const long g_qos_lookup_bits_per_second[2] = { 16384, 4096 };

/* The original reads the pool pointer again after record_pool_allocate assigns a handle. */
PRIVATE s_record_pool **qos_handle_array(void)
{
	return &g_transport_and_bandwidth_globals.qos_attempts;
}

/* The low 16 bits select a slot. The salt in the high 16 bits rejects handles to reused slots. */
static __forceinline s_qos_handle *qos_handle_get(long handle)
{
	s_record_pool *data = g_transport_and_bandwidth_globals.qos_attempts;
	long index = handle & 0xffff;

	if (index < data->high_water_index)
	{
		s_qos_handle *element = (s_qos_handle *)(data->data + data->size * index);

		if (element->salt && element->salt == (handle >> 16))
		{
			return element;
		}
	}

	return 0;
}

/* The lookup probes up to 64 machines and returns NONE on failure. A bandwidth of NONE selects
   the default for kind 0 or 1. Results follow the order of the targets. */
// @retail 0x7b4c0
long qos_lookup(long kind, long count, long bits_per_second, s_qos_target *targets)
{
	long handle = NONE;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
	{
		long probes = g_qos_lookup_probe_counts[kind];
		long bandwidth = bits_per_second;
		XNQOS *qos;
		const XNKEY *keys[64];
		const XNKID *kids[64];
		const XNADDR *addresses[64];

		if (bits_per_second == NONE)
		{
			bandwidth = g_qos_lookup_bits_per_second[kind];
		}

		if (count > 64)
		{
			count = 64;
		}

		for (long i = 0; i < count; i++)
		{
			kids[i] = &targets[i].kid;
			keys[i] = &targets[i].key;
			addresses[i] = &targets[i].xna;
		}

		if (XNetQosLookup(count, addresses, kids, keys, 0, 0, 0, probes, bandwidth, 0, 0, &qos) == 0)
		{
			handle = record_pool_allocate(g_transport_and_bandwidth_globals.qos_attempts);
			if (handle != NONE)
			{
				s_qos_handle *element = &((s_qos_handle *)g_transport_and_bandwidth_globals.qos_attempts->data)[handle & 0xffff];

				element->state = 1;
				element->qos = qos;
			}
			else
			{
				XNetQosRelease(qos);
			}
		}
	}

	return handle;
}

/* The service probe uses the same handle pool as machine lookups and returns NONE on failure. */
// @retail 0x7b5e0
long qos_service_lookup(void)
{
	long handle = NONE;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available)
	{
		XNQOS *qos;

		if (XNetQosServiceLookup(0, 0, &qos) == 0)
		{
			handle = record_pool_allocate(g_transport_and_bandwidth_globals.qos_attempts);
			if (handle != NONE)
			{
				s_qos_handle *element = &((s_qos_handle *)g_transport_and_bandwidth_globals.qos_attempts->data)[handle & 0xffff];

				element->state = 1;
				element->qos = qos;
			}
			else
			{
				XNetQosRelease(qos);
			}
		}
	}

	return handle;
}

/* The slot returns to the pool even if the transport fails to release the probe. */
// @retail 0x7b650
void qos_release(long handle)
{
	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_qos_handle *element = qos_handle_get(handle);

		if (element)
		{
			if (XNetQosRelease(element->qos) == 0)
			{
				element->qos = 0;
			}

			record_pool_release(g_transport_and_bandwidth_globals.qos_attempts, handle);
		}
	}
}

/* The lookup finishes when no targets are pending. A missing or stale handle also counts as complete. */
// @retail 0x7b6c0
inline bool qos_is_complete(long handle)
{
	bool result = true;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_qos_handle *element = qos_handle_get(handle);

		if (element)
		{
			result = element->qos->cxnqosPending == 0;
		}
	}

	return result;
}

/* A target reports 0 before the first probe, 1 while probing and 2 for partial results.
   When that target finishes, it reports 4 if disabled, 5 for a reply or 3 for no contact.
   A missing or stale handle also returns 3. */
// @retail 0x7b720
long qos_target_status(long handle, long index)
{
	long result = 3;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_qos_handle *element = qos_handle_get(handle);

		if (element)
		{
			XNQOSINFO *info = &element->qos->axnqosinfo[index];

			if (info->bFlags & XNET_XNQOSINFO_COMPLETE)
			{
				if (info->bFlags & XNET_XNQOSINFO_TARGET_DISABLED)
				{
					result = 4;
				}
				else
				{
					result = (info->bFlags & XNET_XNQOSINFO_TARGET_CONTACTED) ? 5 : 3;
				}
			}
			else if (info->bFlags & XNET_XNQOSINFO_PARTIAL_COMPLETE)
			{
				result = 2;
			}
			else
			{
				result = info->cProbesXmit > 0;
			}
		}
	}

	return result;
}

/* A reply can supply measurements before the lookup finishes. The result points into the
   probe's data, so callers such as online_search_update read the reply before calling qos_release. */
// @retail 0x7b7b0
bool qos_target_result(long handle, long index, s_qos_result *result)
{
	bool success = false;

	if (g_transport_and_bandwidth_globals.are_qos_attempts_available && handle != NONE)
	{
		s_qos_handle *element = qos_handle_get(handle);

		if (element)
		{
			XNQOSINFO *info = &element->qos->axnqosinfo[index];

			if ((info->bFlags & XNET_XNQOSINFO_TARGET_CONTACTED) && (info->bFlags & (XNET_XNQOSINFO_COMPLETE | XNET_XNQOSINFO_PARTIAL_COMPLETE)))
			{
				memset(result, 0, sizeof(*result));

				result->probes_sent = info->cProbesXmit;
				result->probes_received = info->cProbesRecv;
				result->rtt_minimum = info->wRttMinInMsecs;
				result->rtt_median = info->wRttMedInMsecs;
				result->upstream_bits_per_second = info->dwUpBitsPerSec;
				result->downstream_bits_per_second = info->dwDnBitsPerSec;
				if (info->bFlags & XNET_XNQOSINFO_DATA_RECEIVED)
				{
					result->data_size = info->cbData;
					result->data = info->pbData;
				}
				success = true;
			}
		}
	}

	return success;
}
