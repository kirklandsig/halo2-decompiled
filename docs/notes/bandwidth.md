# Channel bandwidth

A channel has three limits. Its budget is in bits per second, its burst in bytes and its packet
rate in packets per second. The send rate counts all bytes sent. The delivery rate counts
only acknowledged bytes. Sending more packets can raise the send rate without improving
delivery.

`network_observer_update_channel_budgets` divides the budget equally among established
channels whose connections have a simulation callback. An inactive callback limits the
rate to one packet every two frames. For a nonnegative budget the burst
covers the average round trip plus twice its deviation. Multiply that time in milliseconds by
the budget and divide by 8000 to get bytes. The configured minimum still applies. Probes and
cuts use a separate set of limits for each channel.

## Trying a higher limit

A sustained constraint moves a channel from idle to ready. A longer wait raises priority and a
larger budget lowers it. `network_observer_channel_start_probe` tries burst, budget and packet
rate in that order. A false return can mean the channel must wait. Only `exhausted_out` says
none can rise.

| Result of `network_observer_channel_judge_probe` | Action |
| --- | --- |
| 0 | Keep the improvement in delivery at acceptable delay |
| 1 | Undo the trial, even if it was too short |
| 2 | Cut the budget because delay has grown too far |

The observer measures elapsed time from the start of its measurement cycle. Before
`probe_readiness_time` elapses, result 1 does not count as a failure. After that, result 1
counts as a failure only if the smoothed round trip time minus the smoothed interval
between acknowledgements exceeds the baseline plus the allowed tolerance. Repeated
failures can raise the baseline or cut the budget below its saved value.

A new low round trip time resets the baseline and failure count. A cut during backoff also
lowers the saved limits, so restoring them cannot undo the cut. Only a sufficiently long sample
without loss penalties contributes to peak delivery.

In `packet_acknowledged` the arguments after the connection index are size, then delay.
The observer adds the size to the receive statistics even for an inactive channel. An
active channel also gets a sample with both the packet delay and a separate stream delay.

[session_channel_observer.cpp](../../src/session_channel_observer.cpp)
