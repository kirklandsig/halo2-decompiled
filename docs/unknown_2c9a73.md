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

## Direct lookup and call effects

The 120-byte retail lookup at `0x19c5f0` reads the table rooted at `0x4e034c`. It has no calls or non-stack stores. Both returns pop four argument bytes. Every return path restores EBX, ESI, EDI and EBP. ECX and EDX can change.

Two private full links used the same caller objects and the actual lookup symbol. Both emitted identical 131-byte lookup bodies with a pinned stdcall declaration. LTCG visibility gave an 80-byte walk. Hiding that body gave the 81-byte walk with all three calls correct, but lost 16 existing matches. At `0x194660`, retail keeps the map count in EBX across the lookup. The opaque build reloads it from a stack block whose address was passed to the file reader.

A separate full link kept the ordinary matched lookup. With the guard reading the preference field again, a compiler-only ordering probe immediately before the lookup reproduced the walk. All 33 instructions, five local edges and three direct destinations agreed. The full report gained only `0x2c9a73`, reaching 12,516 matches. The field guard alone and the ordering probe with the saved-local guard each reproduced the 12,515-match baseline. These controls establish that memory ordering at this call can change the entry allocation. The retail walk supplies no independent evidence for a source-level barrier.

## Lookup result and map-entry types

With the ordinary repeated-field guard and no compiler barrier, making the lookup's existing return layout visible to the caller and reading its key member directly retained the 80-byte walk (score 30). Copying the iterator's eight-byte map entry by value before the lookup grew the stack frame by eight bytes and the walk to 85 bytes (score 34), with either result type. Comparing key representations with `memcmp` in either operand order also produced 85 bytes (score 33). The two neighboring functions and the lookup still matched in all five reduced checks. None of the trials was retained.
