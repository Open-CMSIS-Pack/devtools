<!--
Copyright (c) 2026 Arm Limited. All rights reserved.
SPDX-License-Identifier: Apache-2.0
-->

# Known OpenCSD issues

Each correction below states its validation scope. The
[instruction-trace qualification status](instruction-trace-design.md#62-production-qualification) records the completed
macOS Release and Linux aarch64 Debug integration evidence and the still-open platform CI and release gates.
Shared decoder code does not extend the supported ctrace protocol profiles.

## Empty ITM unsynchronized-data buffer

The OpenCSD 1.8.3 revision pinned by devtools evaluates
`&m_packet_data[0]` in `TrcPktProcItm::flushUnsyncedBytes()`. The function can
be called with an empty `std::vector`, for example when the sync search flushes
an eight-byte unsynchronized block and then flushes again at the input-block
boundary. Indexing element zero of an empty vector has undefined behavior,
even though `outputRawPacketToMonitor()` returns immediately for a zero-length
packet and does not dereference the resulting pointer.

ctrace reaches this OpenCSD path during the initial hardware-sync search and
when recovering after an invalid ITM packet sequence. Common release builds
may show no failure, but checked standard-library implementations, sanitizers,
or compiler optimizations can expose the undefined behavior as an assertion,
crash, or other incorrect behavior.

The pinned revision still contains this issue. The ctrace build applies
[`OpenCSD.patch`](../cmake/dependencies/OpenCSD.patch) to use the vector data
pointer, which is valid to pass with a zero size:

```cpp
outputRawPacketToMonitor(
    m_packet_index,
    &m_curr_packet,
    m_dump_unsynced_bytes,
    m_packet_data.data());
```

The regression test
`testOpenCsdItmSessionRecoversAfterUnsynchronizedBlockEndsAtFlushBoundary`
exercises eight- and sixteen-byte unsynchronized input blocks followed by
hardware sync and a software packet. With checked standard-library access,
both this test and the malformed formatted-input integration test abort before
the patch and pass afterward.

The patch is applied idempotently without resetting the submodule or discarding
unrelated local changes. Once OpenCSD releases the fix, update the pinned
submodule revision and remove the local patch.

## Complete Thumb-16 instruction rejected after a short memory read

OpenCSD **1.8.3**, pinned at `59f15320637ce6e510604e7bed550d7ad109d15d`,
requests four bytes before decoding an instruction and treats a shorter read as
inaccessible code, even when the returned two bytes form a complete Thumb-16
instruction. This affects the ETMv3 code follower, the ETMv4 instruction-fetch
paths (including Q and shared ETE source-address handling), and PTM.

A synthetic Cortex-M4/ETMv3.5 trace reproduced the defect on 2026-11-09:
`00 bf fd e7` at `0x1000` contains `NOP; B 0x1000`. Six E atoms should produce
`0x1000, 0x1002` three times. The decoder instead emits only `0x1000`, then
`ADDR_NACC(0x1002)`, and still returns success. Adding two unexecuted bytes after
the branch restores all six PCs. Padding images is not a valid remedy: the
branch is already complete, and the image provider must preserve genuine gaps.

The ctrace build applies
[`OpenCSD-thumb-fetch.patch`](../cmake/dependencies/OpenCSD-thumb-fetch.patch)
independently of the ITM patch. Each affected fetch accepts a short read only
when at least two bytes are available, the ISA is Thumb, and the existing
`is_wide_thumb` predicate identifies a complete 16-bit instruction. Partial
Thumb-32, A32 and A64 instructions remain inaccessible. The opcode buffer is
cleared before each read; instruction decoding and its state changes occur only
after this completeness check.

The dependency regressions in
[`OpenCsdInstructionBoundaryTests.cpp`](../test/unit/src/decode/OpenCsdInstructionBoundaryTests.cpp)
exercise full ETMv3, ETMv4 atom, ETMv4 Q and PTM decoders with an exact memory
callback. They cover two- and three-byte Thumb-16 reads, zero/one-byte reads,
all three incomplete Thumb-32 prefix classes, complete Thumb-32 instructions,
and partial/complete A32 and A64 controls. On macOS arm64 Release, eight valid
Thumb-16 cases fail before the patch; all 21 cases pass afterward, together
with all seven ctrace CTest entries. Reconfiguration leaves the patched source
unchanged. Shared ETE source-address paths were source-reviewed, not runtime-qualified.

These dependency tests do not qualify ctrace support for PTM or ETE. Cancellation,
packet truncation and the IRQ8 field issue below are separate concerns.

### Memory cache suppresses short reads

The pinned `TrcMemAccCache::readBytesFromCache()` also requires the complete requested
block to fit the cached data. A callback returning two available bytes for a four-byte
read at the end of an image can therefore become a zero-byte decoder read. Testing
the fetch correction with a direct memory callback does not exercise this mapper path.

`OpenCsdTreeSession::addTraceIdMemoryAccessor()` disables the OpenCSD memory cache
before installing the shared Trace-ID-aware callback. Code bytes are already owned
in memory by ctrace; bypassing this cache preserves short reads and genuine image
gaps without padding. Production-session tests include a complete Thumb-16 instruction
at the exact image end. This is an integration setting, not another dependency patch.

## Operational errors discarded during ETMv3 atom decoding

The pinned `TrcPktDecodeEtmV3::processPHdr()` ignores the return value from
`OcsdCodeFollower::followSingleAtom()`. A successful short memory read sets the
follower's NACC state, which the caller handles. An operational memory error or
instruction-decoder error instead returns before creating a range, without setting
that state. The caller can continue with an unfinished `INSTR_RANGE` and stale
instruction/ISA information instead of reporting the original failure.

The ctrace build applies
[`OpenCSD-error-propagation.patch`](../cmake/dependencies/OpenCSD-error-propagation.patch).
The P-header decoder accepts `OCSD_OK`, or `OCSD_ERR_MEM_NACC` with the follower's
NACC flag set. Other results log the original code, source ID and atom-packet index,
discard unfinished output, and return a fatal datapath response. ISA transitions are
read only after successful instruction decoding. Genuine missing-image reads retain
the existing `ADDR_NACC`/unknown-address fallback and are not promoted to operational errors.

## Decoder creation ignores configuration errors

`DecoderMngrBase::createDecoder()` ignores both processor and full-decoder
`setProtocolConfig()` results in the same pin. An unsupported configuration can
appear to create successfully, followed later by `NOT_INIT` instead of the original
configuration error. Early allocation/type failures can also leave partially
constructed components unowned.

The error-propagation patch keeps both components in temporary ownership until
configuration and the processor-to-decoder attachment succeed. It returns the
original failure code, releases partial components, and publishes a handle only on
success. Successful packet-only, full-decoder and explicitly unconfigured creation
retain their existing ownership contract. A null output-handle pointer is rejected.

The 12 focused regressions in
[`OpenCsdErrorPropagationTests.cpp`](../test/unit/src/decode/OpenCsdErrorPropagationTests.cpp)
cover memory and instruction errors, packed-atom failure boundaries, missing-image
fallback, both configuration stages, allocation/type/attachment failures, exact
component destruction and genuine ETMv4 LSP0 configuration rejection. They pass on
macOS arm64 together with the 33 existing cancellation/EOT and instruction-boundary
dependency tests. This focused result does not replace the full integration and
platform qualification gates.

## ETM packet-error stop boundaries and recovery origins

Both ETM packet processors advertise `OCSD_OPFLG_PKTPROC_ERR_BAD_PKTS` in the pinned
revision but ignore it. They can consume the beginning of a following A-Sync before
returning control to the application. Resetting the affected source then discards
those bytes, preventing recovery at an otherwise complete synchronization boundary.

[`OpenCSD-etm-recovery.patch`](../cmake/dependencies/OpenCSD-etm-recovery.patch)
implements this opt-in stop after the packet monitor and downstream packet callback.
On a bad status or parser exception, a continue response becomes
`OCSD_RESP_FATAL_INVALID_DATA`; existing WAIT and fatal responses remain intact.
Parser exceptions also trigger this stop; the separate validation patch below
corrects their packet status before forwarding. No following packet bytes are consumed
before the caller can reset the source. Without the flag, DATA processing continues
as before. The caller remains responsible for deciding whether the particular
error permits recovery and for reestablishing complete source synchronization.

The patch also corrects two ETMv4 error locations independently of this flag. A commit
against an already empty P0 stack uses the commit packet index instead of zero.
Return-stack exhaustion uses the originating atom or exception index instead of
`OCSD_BAD_TRC_INDEX`. Cancel and mispredict overruns already use the current packet
index. These locations let the adapter retain the confirmed prefix without inventing
an earlier failure position or retaining the failing speculative range.

Finally, ETMv4 EOT distinguishes bytes still awaiting A-Sync from an unfinished packet
after synchronization. The former are emitted as `NOTSYNC` with invalidated semantic
fields; the latter remain `INCOMPLETE_EOT`. A capture that ends before recovery reaches
a new synchronization boundary must not acquire a spurious truncated-packet error.

The focused dependency regressions in
[`OpenCsdEtmRecoveryTests.cpp`](../test/unit/src/decode/OpenCsdEtmRecoveryTests.cpp)
check the exact consumed-byte boundary, an immediately following A-Sync after reset,
ordinary-type parser exceptions, callback ordering, downstream WAIT/fatal precedence,
continued DATA processing without the stop flag and both terminal synchronization states. Production
source recovery and diagnostic-origin handling are exercised separately by
[`EtmRecoveryTests.cpp`](../test/unit/src/decode/EtmRecoveryTests.cpp).

### Unqualified ETMv4 default error-reset path

Source review identified a potential lifetime hazard in the default error path:
`handlePacketErr()` can reset and delete the P0 stack before `commitElements()`
subsequently inspects `pAtomElem`. This path has not been runtime-qualified here;
the local patches do not repair it, and no runtime use-after-free reproduction is
claimed. ctrace's full ETM decoders always enable `OCSD_OPFLG_PKTDEC_HALT_BAD_PKTS`,
which prevents that internal reset while the native decoder call is active.
The adapter resets an affected source only after the call returns. That flag and
reset ordering are therefore part of ctrace's required integration contract.

## ETMv3 parser errors forwarded as valid packets

Two Cortex-M4 instruction-only regressions exposed a gap between detecting a parser
error and preventing the failed packet from changing full-decoder state:

| Input after a confirmed instruction at `0x1000` | Previous result | Required result |
| --- | --- | --- |
| Pending E atom, malformed branch, fresh sync | Includes pending `0x1002` | Only PCs `0x1000, 0x2000` |
| Disabled data header `02` or `50`, fresh sync | `HW_CFG_UNSUPP` abort | Report error, resume at `0x2000` |

The malformed branch `81 80 80 80 00` raises `BAD_PACKET_SEQ` for an unknown ISA encoding but previously
retained ordinary type `BRANCH_ADDRESS`. The full decoder accepts such a branch as
cancellation lookahead and commits the preceding pending range. Stopping after that
callback is too late: its older packet origin makes the incorrectly confirmed range
indistinguishable from the valid prefix to the adapter.

The disabled data headers already carry `BAD_TRACEMODE` and log `INVALID_PCKT_HDR`.
Forwarding that status to the full decoder adds `HW_CFG_UNSUPP`, which correctly remains
fatal for actual unsupported decoder configurations. Packet-only decoding did not
have this extra full-decoder failure.

[`OpenCSD-etm-packet-validation.patch`](../cmake/dependencies/OpenCSD-etm-packet-validation.patch)
normalizes ETMv3 parser exceptions that still have an ordinary type to `BAD_SEQUENCE`.
The original type is retained in `err_type`, and raw bytes remain unchanged. Existing
explicit error statuses, including `BAD_TRACEMODE` and `RESERVED`, are preserved.
This truthful status also makes the existing `OCSD_OPFLG_PKTPROC_NOFWD_BAD_PKTS` filter
effective. ctrace enables that flag together with `ERR_BAD_PKTS`: the packet monitor
retains the status and bytes, the full decoder never receives the invalid packet,
and input stops before the next packet so source-local recovery can reset safely.

Without these flags, the parser still continues and forwards error-status packets;
it no longer presents a failed ordinary packet as valid. The change does not qualify
data-trace decoding or make genuine `HW_CFG_UNSUPP` configuration failures recoverable.

The two new dependency regressions fail against the preceding five-patch OpenCSD
build and pass with this patch; all 54 focused dependency cases pass on macOS arm64.
They verify the original error type, exact bytes, default continuation, and independent
monitor/decoder forwarding with and without the stop flag. The production regressions
in [`EtmRecoveryTests.cpp`](../test/unit/src/decode/EtmRecoveryTests.cpp) exercise both
failures through the formatter and adapter at input chunks of 16, 32 and 65,536 bytes.
They require the confirmed prefix and recovered instruction, exclude pending `0x1002`,
and retain the malformed-packet diagnostic without the spurious configuration error.

## ETMv3 canceling exceptions after packed atoms

OpenCSD **1.8.3**, pinned at `59f15320637ce6e510604e7bed550d7ad109d15d`,
can emit the final instruction of a P-header even when the following exception
cancels it. A synthetic Cortex-M4 instruction-only trace reproduced the defect
with a freshly built host adapter on 2026-11-06:

| Atoms before the same canceling SysTick exception | Expected PCs | Observed PCs |
| --- | --- | --- |
| `88`: EE | `0x1000` | `0x1000`, **`0x1002`** |
| `84 66 84`: E, IGNORE, E | `0x1000` | `0x1000` |

Both decoder runs return success without diagnostics. The packet processor
correctly reports `Cancel prev instr` in both cases. [Arm IHI0014Q][etmv3-spec], section 7.3.1,
p.303 permits equivalent P-header encodings; pp.323 and 338 specify cancellation
for interrupted or continued M-profile instructions during instruction-only trace.

The [pending-list guard][etmv3-pending] uses `numPend >= getNumElem()`.
When multiple ranges are queued, `pendLastNElem(1)` therefore retains none.
The [ETMv3 P-header decoder][etmv3-retain] calls this method to protect the last
range, but the later [exception cancellation][etmv3-cancel] can remove only
pending elements. The canceled PC has already been exported.

Evidence and reproduction are retained in the separate `TraceBufferExamples` workspace:
`ReferenceTraces/OpenCSD-ETMv3-Cancellation/README.md` describes the reproduction script,
text fixtures, packet/element output, results and provenance. These artifacts are not included in this repository.
No executable or build directory is archived. The existing CM4 hardware reference contains no
canceling packets, so its successful decode does not validate this case.

The ctrace build applies
[`OpenCSD-etmv3-state.patch`](../cmake/dependencies/OpenCSD-etmv3-state.patch).
The pending-list guard accepts a count from zero through the number of queued elements,
and cancellation clears the pending count after removing those elements. The dependency
regressions in [`OpenCsdEtmStateTests.cpp`](../test/unit/src/decode/OpenCsdEtmStateTests.cpp)
compare packed and split atoms, cancellation, confirmation and input-chunk variants.

## ETMv3 pending results promoted at end of trace

The pinned full decoder calls `commitAllPendElem()` at EOT. This promotes the last
range or exception-return marker despite the missing packet that could still cancel
it. The prepared M4 hardware capture ends with a complete EE P-header: 7,933 ranges
are confirmed, while its final range at `0x08100e34` remains pending. The historical
7,934-range export includes that unconfirmed terminal occurrence.

The same state patch removes only the pending suffix at EOT, then emits the confirmed
queue and `EO_TRACE`. It attaches a typed `ocsd_eot_pending_t` through the existing
generic element `extended_data` pointer, without changing the generic element layout.
The extension contains `struct_size`, reason `OCSD_EOT_PENDING_ETMV3_CANCEL`, and exact
`pending_ranges` and `pending_exception_returns` counts. It is valid only on `EO_TRACE`,
is decoder-owned, and must be copied during the callback. Range counts are not instruction
counts or claims of execution.

ctrace copies these fields into its existing `eo_trace` record and reports a nonfailing
unresolved-reconstruction Info. Packet-only decoding still exports the complete P-header;
it has no reconstruction state to annotate. The 12 dependency regressions cover pending
ranges and returns, confirmed queues across callback WAIT, extension lifetime, reset
isolation, and incomplete packets that must not confirm the preceding pending result.

## ETMv3 IRQ8 structured packet field

In the same OpenCSD 1.8.3 pin, an M-profile exception with raw code `0x18`
sets `exception.bits.cm_irq_n` to **24**, although the correct IRQ number is 8.
The [parser conversion][etmv3-irq] subtracts `0x10` only when the raw value is
strictly greater than `0x18`. IRQ7 and IRQ9 controls produce their correct values.
The raw exception code remains correct, and the [independent text formatter][etmv3-irq-text]
correctly prints `Exception=IRQ8`; this is a structured-field defect, not a text
formatting error. IHI0014Q Table 7-11, pp.319–320 defines the raw-code mapping.

The minimal packet `95 49 90 01`, following A-Sync and I-Sync, reproduces the
error through `OCSD_C_API_CB_PKT_MON`. Consumers must normalize the raw exception
code using its protocol-specific mapping rather than trust this derived field
until it is corrected and qualified.

## ETMv3 unfinished packet emitted without EOT error status

The same pin's [ETMv3 EOT handler][etmv3-eot] emits pending bytes without changing
the packet type to `ETM3_PKT_INCOMPLETE_EOT`. A trace ending with only `95` after
A-Sync and I-Sync at `0x1000` produces a normal `BRANCH_ADDRESS` packet with
`err_type=NOERROR`; its display retains the previous address `0x1000`.
IHI0014Q Table 7-8, p.314 requires another address byte when bit 7 is set, so
this packet is incomplete. The probe nevertheless returns success.

The captured byte is preserved in the monitor callback; the defect is missing
truncation status and apparently valid stale packet fields, not lost input bytes.
The state patch emits `INCOMPLETE_EOT` for a synchronized unfinished packet, retains
its original type in `err_type`, and clears stale semantic fields before the callback.
Raw bytes remain intact. Unsynchronized bytes stay `NOTSYNC`; an incomplete packet
does not confirm the preceding cancellation-sensitive range. Packet and mixed-fallback
output therefore retain the bytes with explicit incomplete status and no stale address.

Both packet-field cases, including IRQ7/IRQ9 controls, are documented in the separate `TraceBufferExamples` workspace
at `ReferenceTraces/OpenCSD-ETMv3-PacketFields/README.md`. The C++ probe, reproduction script, fixtures, callback output,
results and provenance are maintained there, outside this repository. No compiled products are archived.

## ETMv4 instruction-range limit does not terminate the instruction walk

The pinned `traceInstrToWP()` checks `OPENCSD_INSTR_RANGE_LIMIT` only after decoding
another instruction, using `num_instr > limit`. On overrun it sets
`OCSD_ERR_I_RANGE_LIMIT_OVERRUN` (45) and logs an error without a source or packet
index, but continues the loop. A later memory or instruction decode call overwrites
the error. The optional limit therefore neither bounds the walk nor reliably reports
its cause; a long non-waypoint sequence can also produce repeated global diagnostics.

[`OpenCSD-instruction-range-limit.patch`](../cmake/dependencies/OpenCSD-instruction-range-limit.patch)
checks `num_instr >= limit` before the next memory read. A waypoint or exception
return address reached exactly at the limit remains valid. If another instruction
would be required, the walker returns code 45 without emitting its unfinished range.
The existing atom or exception caller emits one diagnostic with the originating
packet index and Trace ID. The Q instruction-count loop receives the same bound and
keeps its existing source-qualified error path. Earlier memory or instruction-decoder
errors, including the existing unsupported-ISA severities, retain their original code.

The limit remains opt-in through the existing environment variable; this patch does
not impose a default limit on normal captures. ctrace qualifies recovery only for
M7 instruction reconstruction with a code image and explicit `TRCCONFIGR` with Q
disabled. It resets that source and resumes PC output only after fresh A-Sync,
Trace Info, address and context. The confirmed prefix and other sources survive;
the reported decoding error still makes the CLI fail.

[`OpenCsdRangeLimitTests.cpp`](../test/unit/src/decode/OpenCsdRangeLimitTests.cpp)
exercises real ETMv4 atom, exception and Q packets with one-byte and whole-input
delivery. With a limit of three, it verifies exactly three memory reads and instruction
decodes, one source/index diagnostic and no partial range or exception. A different
memory error placed at the forbidden fourth read proves that the guard runs first:
the unpatched decoder performs that read and reports code 34 instead of code 45.
The tests also cover completion exactly at the limit, disabled limits, earlier consumer
errors, normal Q branch fallback, native reset mode, and reset followed by a new full
synchronization.

[`EtmRangeLimitRecoveryTests.cpp`](../test/unit/src/decode/EtmRangeLimitRecoveryTests.cpp)
checks real CLI/formatter/adapter recovery for both atom and exception walks. The
affected source retains its prefix, discards all PCs from the unfinished walk and from
incomplete synchronization, then resumes at the next complete synchronization.
A second M7 source continues without a reset or new A-Sync, using its own image at
the same addresses. A separate EOF case retains the healthy source even when the
affected source never resynchronizes; both cases retain the nonzero CLI result.

## ETMv3 cancellation metadata in generic output

This is an API information limitation, separate from the incorrect PC above.
Even when cancellation correctly removes the last range,
[ETMv3 generic EXCEPTION construction][etmv3-exception] preserves the exception
number but omits the cancellation reason. An instruction-output adapter that
promises to explain incomplete paths must retain this information through its
packet monitor, including when all code bytes are available.

A nonzero `Resume` field is not required for the initial instruction-only profile:
IHI0014Q p.323 specifies that exception information byte 2 is not emitted in this
mode. Preserve the actual cancellation indication without inventing complete
execution of a paused instruction.

## ETMv4 reset exception address validity

The pinned [ETMv4 exception decoder][etmv4-exception] sets `excep_ret_addr=1`
for non-tail-chained exception elements, including PE reset. This flag alone is
insufficient to establish an architectural return address: [IHI0064H.a][etmv4-spec],
p.270 defines the address accompanying a PE Reset exception element as UNKNOWN.
The transmitted address still updates protocol address registers; that does not
make it a valid execution or return address.

Consumers must suppress the generic reset return-address claim and retain any
transmitted address only with its protocol role and unknown exception-address
semantics. This is an interface-validity limitation identified from the specification
and decoder source, not a reproduced wrong-PC claim.

[etmv3-pending]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/include/common/ocsd_gen_elem_list.h#L124-L140
[etmv3-retain]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/etmv3/trc_pkt_decode_etmv3.cpp#L645-L651
[etmv3-cancel]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/etmv3/trc_pkt_decode_etmv3.cpp#L486-L490
[etmv3-exception]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/etmv3/trc_pkt_decode_etmv3.cpp#L529-L534
[etmv3-spec]: https://documentation-service.arm.com/static/5f90158b4966cd7c95fd5b5e

[etmv3-irq]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/etmv3/trc_pkt_proc_etmv3_impl.cpp#L989-L1013
[etmv3-irq-text]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/etmv3/trc_pkt_elem_etmv3.cpp#L669-L674
[etmv3-eot]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/etmv3/trc_pkt_proc_etmv3_impl.cpp#L129-L139

[etmv4-exception]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/etmv4/trc_pkt_decode_etmv4i.cpp#L1690-L1704
[etmv4-spec]: https://documentation-service.arm.com/static/60017fbb3f22832ff1d6872b
