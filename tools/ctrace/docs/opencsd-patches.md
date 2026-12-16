<!--
Copyright (c) 2026 Arm Limited. All rights reserved.
SPDX-License-Identifier: Apache-2.0
-->

# OpenCSD patch specification

This document specifies the seven changes applied directly to the OpenCSD library.
The baseline is [OpenCSD v1.9.0][pin], commit `212cb7a24992c09c591425bfb78fb09de628ede4`,
the tip of upstream `master` on 2026-12-15. The [issue notes](opencsd-issues.md) contain the original
reproductions and limitations. The [instruction-trace design](instruction-trace-design.md) covers ctrace behavior.

## Application and verification

The devtools gitlink pins upstream source in `external/OpenCSD`. The patches live in
[`tools/ctrace/cmake/dependencies`](../cmake/dependencies/).
[`ConfigureOpenCSD.cmake`](../cmake/dependencies/ConfigureOpenCSD.cmake) processes the table in order before
adding the OpenCSD static library to the build. Each file is a separate patch against the preceding state.

| Order | Patch | Affected code | Regression tests |
| --- | --- | --- | --- |
| 1 | [OpenCSD.patch][p1] | ITM sync search | [Empty flush][t1] |
| 2 | [OpenCSD-thumb-fetch.patch][p2] | ETMv3, ETMv4, PTM instruction reads | [Instruction boundaries][t2] |
| 3 | [OpenCSD-etmv3-state.patch][p3] | ETMv3 decoder, packet processor and generic elements | [State and EOT][t3] |
| 4 | [OpenCSD-error-propagation.patch][p4] | Decoder factory and ETMv3 atoms | [Failure paths][t4] |
| 5 | [OpenCSD-etm-recovery.patch][p5] | ETMv3 and ETMv4 packet processors, ETMv4 decoder | [Stop boundary][t5] |
| 6 | [OpenCSD-etm-packet-validation.patch][p6] | ETMv3 packet processor | [Packet status][t5] |
| 7 | [OpenCSD-instruction-range-limit.patch][p7] | ETMv4 instruction walks | [Range limit][t7] |

For each patch, CMake runs `git apply --reverse --check` in the submodule. Success means the change is already
present. Otherwise CMake runs `git apply` and stops configuration on failure. It leaves the submodule HEAD and
index untouched. A patched working tree is expected. Reconfiguration must leave its contents byte-identical.
Patch 6 depends on the error path introduced by patch 5. Patch 7 uses the fetch code from patch 2.

## Required decoder behavior

### 1. Empty ITM buffer

`TrcPktProcItm::flushUnsyncedBytes()` passes `m_packet_data.data()` to the raw monitor. A zero-length flush
must avoid indexing an empty vector. After exactly 8 or 16 unsynchronized bytes, the next input block can
still synchronize and deliver its first software packet.

### 2. Complete Thumb instructions at a memory boundary

Clear the opcode buffer before reading. On a successful two- or three-byte read, accept the first halfword only
for Thumb when `is_wide_thumb()` identifies a 16-bit instruction. Shorter reads, incomplete Thumb-32 instructions
and partial A32/A64 instructions remain inaccessible. Apply this rule in the ETMv3 code follower, ETMv4
waypoint and Q walks, shared ETE source-address handling and PTM fetches. Preserve gaps in the supplied code.

### 3. ETMv3 cancellation and end of trace

`OcsdGenElemList::pendLastNElem()` accepts counts from zero through the queue length. Cancellation removes
the pending suffix and clears its count. Packed and split atoms must yield the same confirmed ranges when
the next exception cancels the last instruction.

At end of trace (EOT), emit the confirmed prefix and withhold elements still awaiting cancellation lookahead.
A complete terminal P-header remains a valid packet. For an unfinished synchronized packet, clear stale fields,
preserve the raw bytes and original type, and report `INCOMPLETE_EOT`. Such a packet cannot confirm a previous
range. Bytes awaiting synchronization retain `NOTSYNC` status.

#### Public end-of-trace extension

`decoder/include/opencsd/trc_gen_elem_types.h` declares `ocsd_eot_pending_t`. When the ETMv3 decoder withholds
pending elements, it supplies this optional payload via the existing `extended_data` pointer of
`OCSD_GEN_TRC_ELEM_EO_TRACE`. The generic element layout stays unchanged. The decoder owns the payload.
Consumers must copy it during the callback. Reset must clear pending state for subsequent decodes.

| Field | Type | Meaning |
| --- | --- | --- |
| `struct_size` | `uint32_t` | Size of the payload in bytes. |
| `reason` | `ocsd_eot_pending_reason_t` | `OCSD_EOT_PENDING_ETMV3_CANCEL` (1) indicates missing lookahead. |
| `pending_ranges` | `uint32_t` | Number of withheld ranges. A range can cover multiple instructions. |
| `pending_exception_returns` | `uint32_t` | Number of withheld exception-return markers. |

### 4. Decoder creation and ETMv3 atom errors

`DecoderMngrBase::createDecoder()` rejects a null output pointer and keeps temporary ownership of each component
until configuration and attachment succeed. On failure, release partial components, leave the output handle null
and return the original error. Preserve packet-only and explicitly unconfigured creation.

`TrcPktDecodeEtmV3::processPHdr()` checks `followSingleAtom()`. Preserve `ADDR_NACC` for a missing address when
the follower reports `OCSD_ERR_MEM_NACC` and sets its NACC flag. Other failures retain the original error code,
Trace ID and packet index, stop decoding and suppress the unfinished range. Update the ISA only after success.

### 5. Packet stop boundary and ETMv4 error locations

With `OCSD_OPFLG_PKTPROC_ERR_BAD_PKTS`, both ETM packet processors stop after reporting a bad packet or parser
exception and before consuming the next byte. After the applicable callbacks, convert a continue response to
`OCSD_RESP_FATAL_INVALID_DATA`. Preserve WAIT and fatal responses. With the flag clear, normal processing continues.
An immediately following A-Sync must remain available after reset.

ETMv4 reports an empty-stack commit at the commit packet index. Pass the originating index to `returnStackPop()`
for atoms, source addresses and exceptions. At EOT, distinguish bytes awaiting A-Sync (`NOTSYNC`) from a partial
synchronized packet (`INCOMPLETE_EOT`).

### 6. ETMv3 parser errors before forwarding

If a parser exception leaves an ordinary packet type, mark the packet `BAD_SEQUENCE` before dispatch.
Preserve the original type in `err_type`, the raw bytes and existing error statuses such as `BAD_TRACEMODE`
and `RESERVED`. With `OCSD_OPFLG_PKTPROC_NOFWD_BAD_PKTS`, the monitor sees the error and the full decoder
receives no invalid packet. This prevents a malformed branch from confirming a pending range. The stop flag
in patch 5 controls consumption independently.

### 7. ETMv4 instruction-range limit

When `OPENCSD_INSTR_RANGE_LIMIT` is positive, `traceInstrToWP()` and `processQElement()` check the instruction
count before the next memory read. Completion exactly at the limit is valid. If another read would be required,
return `OCSD_ERR_I_RANGE_LIMIT_OVERRUN` with no partial range. The caller reports one error at the originating
packet index and Trace ID. Preserve earlier failures and the default unlimited behavior.

## Maintenance across upstream revisions

The local series still contains all seven patches after the [update to 1.9.0][changes].
Patch 5 preserves upstream's
`commitOldest(original_atom)` and [post-error atom guard][guard]. Both the atom path and the new
`P0_SRC_ADDR` call pass the saved element index (`err_idx`) to `returnStackPop()`. The exception path passes
`excep_pkt_index`. Upstream ETMv3 sources are unchanged from 1.8.3 and lack the typed EOT payload.

For a new pin, compare the upstream implementations against each behavior above. Apply the series to a clean
copy and configure twice. Run the linked tests, including failure paths and callback ordering, and replay both
[reference captures](examples/README.md). Remove a patch only after its regression cases pass without it.
For patch 3, also verify the public payload contract or migrate its consumers. Update the pin, notices and
source links together.

## Validation on 2026-12-15

On macOS arm64, a clean application and a second CMake configuration produced identical sources.
All 159 files under `decoder/include` and `decoder/source` matched between the submodule, the static library
build and the separate upstream Release build. The patches changed 12 of those files.

OpenCSD's [packet test runner][runner] completed the standard, ETE and standalone suites.
All 12 standalone regression scripts passed, including `source_return_test.py` for compressed returns
followed by source addresses. The separate `context-ts-test` passed. The
[integration results](instruction-trace-design.md#62-production-qualification) cover both reference captures.

[pin]: https://github.com/Linaro/OpenCSD/tree/212cb7a24992c09c591425bfb78fb09de628ede4
[changes]: https://github.com/Linaro/OpenCSD/compare/v1.8.3...v1.9.0
[guard]: https://github.com/Linaro/OpenCSD/commit/8cdb592ea9b5aee50d9504ec69a35308b921e223
[runner]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/tests/run_pkt_decode_tests.py
[p1]: ../cmake/dependencies/OpenCSD.patch
[p2]: ../cmake/dependencies/OpenCSD-thumb-fetch.patch
[p3]: ../cmake/dependencies/OpenCSD-etmv3-state.patch
[p4]: ../cmake/dependencies/OpenCSD-error-propagation.patch
[p5]: ../cmake/dependencies/OpenCSD-etm-recovery.patch
[p6]: ../cmake/dependencies/OpenCSD-etm-packet-validation.patch
[p7]: ../cmake/dependencies/OpenCSD-instruction-range-limit.patch
[t1]: ../test/unit/src/decode/OpenCsdItmDecoderTests.cpp
[t2]: ../test/unit/src/decode/OpenCsdInstructionBoundaryTests.cpp
[t3]: ../test/unit/src/decode/OpenCsdEtmStateTests.cpp
[t4]: ../test/unit/src/decode/OpenCsdErrorPropagationTests.cpp
[t5]: ../test/unit/src/decode/OpenCsdEtmRecoveryTests.cpp
[t7]: ../test/unit/src/decode/OpenCsdRangeLimitTests.cpp
