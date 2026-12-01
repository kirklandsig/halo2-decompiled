# Lookup visibility in select_last_map (0x2c9a73)

The matched function at `0x14a08f` snapshots a global field, tests a second read of the field, then uses the snapshot after a call. VC7.1 loads EAX, tests it and copies it to ESI before branching. A minimal reproduction with a -1 sentinel still gives a compare followed by the copy. A second assignment to the snapshot is therefore unnecessary for this instruction order.

A private copy of the map walk used the original iterator and selection calls, saved the preference once, and guarded on a second read of the preference field. Only the map-definition lookup passed through a separate C++ forwarder. The forwarder had one `long` stack argument, returned the lookup pointer, and called an out-of-line LTCG helper that invoked `function_19c5f0`. Both links used the same walk object.

| Lookup visible to the walk | Guard | Walk size | Entry |
| --- | --- | ---: | --- |
| Original direct call | Field | 80 | Load EBX |
| Forwarder built with /GL | Field | 80 | Load EBX |
| Native __stdcall forwarder | Field | 81 | Load EAX, compare, copy to EBX |
| Same native forwarder | Saved local | 80 | Load EBX |

The reduced and full links agree. In the 81-byte case all 33 instructions align after relocation. The five internal branch targets agree. The preference address agrees with the matched reader at `0x19a864` and writer at `0x19a6f2`. **The call at +0x2d reaches the forwarder.** Retail calls `0x19c5f0` directly. This isolates a compiler condition that produces the handoff while leaving the original source boundary unresolved.

Removing only the generated stand-in call leaves the real caller and walk unchanged in reduced and full links. An inline entry-key projection that took the actual lookup as a function pointer retained the 80-byte walk and lost 19 matches in the full check. The restored full report has 12,515 matches.
