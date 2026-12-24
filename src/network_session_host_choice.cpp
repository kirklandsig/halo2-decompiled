// @flags /O2 /arch:SSE /Gr
#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include "network_session_records.h"
#include "network_configuration_records.h"
#include <math.h>

inline long count_bits(dword value);

static __forceinline bool session_member_score_order(const s_session_member *first, const s_session_member *second, long player_count)
 {
  long local_3 = *(const long *)(first->properties.member_latency + 8);
  long maximum = g_network_configuration.host_bandwidth_caps[player_count];
  long first_value = first->bandwidth_estimate;
  long local_4 = *(const long *)(second->properties.member_latency + 8);
  if (first_value > maximum) first_value = maximum;
  long second_value = second->bandwidth_estimate;
  if (second_value <= maximum) maximum = second_value;
  real score = (real)(first_value - maximum) * g_network_configuration.host_bandwidth_weight;
  real delta = (real)(local_4 - local_3) * g_network_configuration.host_latency_scale;
  if (delta > 0.f)
   score += (real)pow(delta, g_network_configuration.host_latency_exponent);
  else
   score -= (real)pow(-delta, g_network_configuration.host_latency_exponent);
  return score > 0.3f;
 }

// Tells whether the first member would host better: peers reached, fewer players, bandwidth and latency.
// @retail 0x619b0
bool network_session_member_is_better_host(const s_session_member *members, long first_index, long second_index, long player_count)
{
 const s_session_member *first = &members[first_index];
 const s_session_member *second = &members[second_index];
 long first_bits = count_bits(*(const dword *)first->properties.member_latency);
 long second_bits = count_bits(*(const dword *)second->properties.member_latency);
 long local_1 = first->player_count;
 long local_2 = second->player_count;
 bool result;
 if (first_bits > second_bits)
  result = true;
 else if (first_bits < second_bits)
  result = false;
 else if (local_1 < local_2)
  result = true;
 else if (local_1 > local_2)
  result = false;
 else
  result = session_member_score_order(first, second, player_count);
 return result;
}
