# Channel bandwidth

The network observer adjusts how fast the game sends data to each remote machine.
A channel has three limits. Its budget is in bits per second, its burst in bytes and its packet
rate in packets per second. With a budget and burst limit in force, the
[packet sender](../../src/network/network_observer_packet_pacing.cpp) counts reliable bytes still in flight
against the burst before deciding whether to shorten or delay the next packet.

The observer measures send and delivery rates in bits per second over a measurement cycle.
The send rate counts all bytes sent. The delivery rate counts only acknowledged bytes.
Sending more packets can raise the send rate without improving delivery.
A measurement cycle normally lasts five seconds. The observer can end it early.

At each budget update, `network_observer_update_channel_budgets` clears the shared limits.
With bandwidth control enabled, it divides the shared budget equally among established
channels whose connections have a simulation callback. An inactive callback caps the
packet rate at one packet every two frames.

For a nonnegative share, the burst covers the average round trip plus twice its deviation.
Both times come from the acknowledgement stream. Both are zero unless the connection
is established and has that stream. Multiply the combined time in milliseconds by the
channel's share in bits per second and divide by 8000 to get bytes. The configured minimum
still applies.

Once measurement starts, budgeted packets use the channel's own limits. Host keepalives skip them.
With bandwidth control enabled, measurement can start on an established connection even
between budget updates. The observer can cut the limits or try higher ones in a trial called a probe.
By default it judges trials and starts new ones every two seconds. These probe rounds
and the measurement cycles run on separate clocks.

## Trying a higher limit

At the end of a cycle, a channel with a positive send rate records which limits held it
back. Once a limit is recorded, every cycle counts as constrained until a trial starts,
even a cycle with no traffic. By default an idle channel needs three consecutive
constrained cycles to become ready.

After a probe reset or the start of backoff, the channel must also wait eight seconds
by default. Backoff temporarily lowers the limits after packet loss. A channel that has
had neither a reset nor a backoff skips the wait.

The observer tries higher priorities first. A ready channel gets the maximum wait bonus
until its first chance to probe. After that the bonus grows with time since the last chance,
up to the maximum. The growth rate defaults to zero. A larger budget lowers priority.

A ready channel waits for backoff and any loss penalty to end. Excessive delay counts as a
failure before a trial can start.

`network_observer_channel_start_probe` needs a free trial slot and a measurement cycle
at least `probe_readiness_time` old. It picks the first limit that can rise and is holding
traffic back, in order of burst, budget and packet rate. The burst and the budget must have
held traffic back in the current cycle. For the packet rate, the observer uses the test
it made when it last set the limits, whether the rate fell short of its target.
A faster packet rate can also require a larger budget, and a larger budget can raise the burst. A false
return can mean that the channel must wait or that no limit holds it back now. Only
`exhausted_out` says none of the three limits can rise.

| Result of `network_observer_channel_judge_probe` | Action |
| --- | --- |
| 0 | Keep the higher limits if delivery improves at acceptable delay |
| 1 | Undo the trial, even if the measurement cycle was too short |
| 2 | Undo the trial and cut the budget, possibly on the busiest channel too |

A success is not final. A budget cut in the same round undoes it, and so does too much delay
later on.

Before the measurement cycle reaches `probe_readiness_time`, the judge returns 1 without
counting a failure. After that it first compares the smoothed round trip time with the
value saved at the start of the trial. An increase beyond the tolerance gives result 2.

For the other results, the judge subtracts the smoothed interval between acknowledgements
from the smoothed round trip time. If the difference exceeds the baseline delay plus the
tolerance, the judge counts a failure and returns 1. Otherwise it returns 0 if delivery
beats the saved rate and 1 if it does not. The simulation callback determines which
tolerance applies.

By default, the third failure cuts the budget and resets the count. If the configured
threshold for raising the baseline comes first, each failure from that threshold onward
raises the baseline instead.

At the end of a cycle, a smoothed round trip time below the baseline replaces it and
clears the failure count. A cut during backoff also updates the limits saved for recovery,
so restoring them cannot undo the cut.

The observer skips the delivery sample when a cut requires it to undo outstanding trials.
Otherwise, if the cycle lasts at least `rate_measurement_time`, it saves each active
channel's send and delivery rates. The sum of their delivery rates can raise the peak
only if no active channel has a loss penalty.

The link calls `packet_acknowledged` with the connection index, packet size in bytes and
round trip time in milliseconds, in that order. The observer adds the size to the receive
statistics even for an inactive channel. An active channel also gets a sample with the
packet delay and the acknowledgement stream's average round trip time. The latter is zero
unless the connection is established and has an acknowledgement stream.

[session_channel_observer.cpp](../../src/network/session_channel_observer.cpp) · [network_tuning_defaults.cpp](../../src/network/network_tuning_defaults.cpp) · [network_observer_configuration.h](../../include/network/network_observer_configuration.h)
