# ctrace Architecture

This document describes the internal structure of `ctrace`, the runtime data flow, and the intended extension points.
For command-line usage and build instructions, see the [project README](../README.md). The [verified
constraints](constraints.md) record preserved contracts; the compact [TODO list](todo.md) tracks remaining work.
The [multi-source design record](multi-source-design.md) explains the migration from single-source SWO to routed
CoreSight input and the decisions behind the current structure.

![ctrace architecture](architecture.svg)

## Scope

`ctrace` combines a trace-run configuration with raw CoreSight trace data and converts supported trace channels into
backend-independent semantic events. Output backends consume these events to create CSV or CTF artifacts.

The current profile supports unformatted ITM byte streams from SWO or explicitly declared TB input, and
memory-aligned formatted CoreSight input carrying ITM/DWT and instruction trace from Cortex-M4 ETMv3.5 or
Cortex-M7 ETMv4.0 sources. Each configured ITM route supports the public
event selections `itm`, `dwt`, `event`, `pmu`, `exception`, `pcsample`, `global_ts`, `overflow`, and `error`.
Backend-specific representations are documented in the [CTF profile](ctf-format.md), not in the decoder contract.
PC sampling accepts a four-byte PC or the one-byte status markers `0x00` (`CPU Sleeping`) and Armv8-M `0xff`
(`Trace prohibited`). Status markers preserve route, timestamp, and sample quality without a PC address.
ETM adds `etmv3`, `etmv4` and `trigger` selectors and contributes to `global_ts`, `overflow` and `error`.
The [instruction-trace specification](instruction-trace-design.md) records its configuration, execution classification,
completion contract and qualification status. ETM CTF, PTM and ETE are outside the supported ctrace profile.

Every selected SWO, TB, and named-TB raw input is processed independently and sequentially for each selected trace-run
configuration. Formatted input distributes bytes to explicitly configured ITM or ETM routes by Trace Bus ID;
unformatted input uses one synthetic route. Other protocols require explicit decoder integration,
not guesses based on observed IDs.
Deferred inputs and decoders are tracked in the [TODO list](todo.md).

The architecture separates protocol decoding, semantic interpretation, and output generation. This keeps output
formats independent of OpenCSD and allows another raw trace channel to reuse the event model and output backends.

## How it works at a glance

`ctrace` processes one solution set at a time and runs a separate file job for each selected raw input in that set.
The [README](../README.md#trace-directory) describes how configuration, raw inputs, and generated outputs are grouped
by solution-set and channel names. The following path runs once per input, with fresh decoder and output state.

The existing ITM/DWT path is:

```text
command line + trace-run YAML + selected SWO/TB raw file
                    |
                    v
        TraceDirectoryJob / FileDecodeJob
       input descriptor, routes, output plan
                    |
                    v
           64 KiB non-owning byte views
                    |
                    v
          OpenCSD DecodeTree session
       SINGLE or FRAME_FORMATTED root
          route-bound ITM decoders
                    |
                    v
       routed OpenCsdTraceElement values
                    |
                    v
 CortexMStreamDecoder / CortexMPostDecoder
     timestamps, DWT pairing, quality
                    |
                    v
             TraceEvent values
                    |
                    v
              DecodeConsumers
        /               |               \
 diagnostics        CSV backend       CTF backend
```

The `TraceEvent` boundary is the central design point. Before it, code handles byte offsets, OpenCSD packets, decoder
recovery, and Cortex-M state. After it, code sees backend-independent events in semantic callback order,
without depending on OpenCSD types.

ETM shares the formatted DecodeTree and output boundary. Its parallel path is `EtmTraceDecoder` → owned records
from `EtmRecordMapper` → confirmed per-source `EtmRecordStore` spools → `EtmInstructionDecoder` → `TraceEvent`.
Packet mode replays the packet records directly. This path retains data until confirmation and output assembly;
it does not pass ETM elements through the ITM/DWT post-decoder shown above.

Formatter-skipped payload and initial ITM synchronization skips follow a separate `TraceByteSkip` path from the
OpenCSD adapter through `DecodePipeline` directly to `TraceEventSink::appendByteSkip` and `DecodeConsumers`. These
input annotations bypass route-local Cortex-M interpretation: they carry an observed ID, if known, but no decoded
event or timestamp. Consumers retain CSV `info` rows and report CLI Info; CTF does not encode these annotations.

The similarly named decode types are consecutive pipeline stages, not interchangeable implementations of one decoder
contract. `OpenCsdItmDecoder` decodes transport bytes, `CortexMStreamDecoder` routes normalized elements, and each
`CortexMPostDecoder` reconstructs semantic events with help from `DwtPacketDecoder`. Common interfaces exist only at
actual substitution boundaries such as `OpenCsdItmSessionInterface`, `OpenCsdTraceElementSink`, and `TraceEventSink`;
there is deliberately no common base class for all decode stages.

## Input and compatibility contract

Input selection and route binding belong to `tracerun` and complete before each input's decoder and output backends
are constructed. Target-level XML preparation precedes these per-input jobs.
With `--channel`, `TraceDirectoryJob` skips sets without matching inputs before YAML parsing and output preparation.
The provisional, ctrace-private `trace-format` declaration describes effective capture bytes rather than target
capability or file identity. Discovery selects matching SWO, TB, and named-TB inputs independently of whether
the format is declared. Each input is preflighted and normalized separately. An explicit format applies to every input;
otherwise SWO defaults to `unformatted` and TB or named-TB to `formatted`. The format is resolved before
`CtraceRunMeta` normalizes that input's routes, so the decoder and route model use the same effective format. This
channel-based heuristic does not inspect capture bytes. Framing remains an internal decoder contract.

The [input constraints](constraints.md#input-format-framing-and-discovery) define the accepted declarations, defaults,
file candidates, and framing limits. The [routing invariants](constraints.md#routing-invariants) define reference
binding, valid IDs, and the synthetic unformatted route; backends preserve its legacy output representation.

## Processing state and ownership

One `DecodePipeline` is created for each raw file. It owns the OpenCSD adapter and Cortex-M stream decoder, so
protocol, formatter, timestamp, and DWT state survive arbitrary file-read boundaries. `RawFileReader` owns a single
64 KiB buffer; each `RawByteView` borrows that buffer only for the synchronous `DecodePipeline::push` call. Calling
`DecodePipeline::finish` flushes both the OpenCSD and Cortex-M layers before the pipeline is destroyed.
`FileDecodeJob` selects the ETM decoder per route before loading images. Only PC reconstruction loads
a processor-local image. Event-only sources and timestamp-only or trigger-only selections use packet processing.
Excluded ETM IDs are disabled in the deformatter. Unknown IDs and framing errors remain visible.
Validation without output checks all configured sources. After normal completion or an abort, `EtmTraceDecoder`
replays confirmed records before consumer completion and the global abort marker.

Both input formats use the same `OpenCSD DecodeTree` ownership boundary. `SINGLE` connects one synthetic, no-ATB-ID
route to one ITM decoder. `FRAME_FORMATTED` owns the frame deformatter and the ITM or ETM decoder selected by each
configured source. Ctrace creates and feeds one tree at a time because OpenCSD's alternate logger and live-tree
registry use process-global state; the session restores the previously installed logger when it is destroyed. Each
file job finishes and releases its decoder before the next input starts. Route IDs and clocks remain local to that
input, so files can reuse Trace Bus IDs without sharing decoder state or output streams.

Ownership is deliberately split by responsibility while preserving one enclosing lifetime: `OpenCsdTreeSession`
owns the tree and configured decoder components. For formatted input, `OpenCsdFormattedItmSession` additionally owns
the ITM route adapters, packet/frame monitors, and captured callback errors installed in that tree.
`EtmTraceDecoder` owns the ETM monitors, per-source reconstruction state and record stores; it and its image providers
outlive the tree and all installed callbacks. For SINGLE input,
the decoder implementation owns the packet collector and error controller that `OpenCsdItmSession` connects
directly. Members are ordered so the tree is destroyed first, before any callback target or diagnostic state it can
reference. This keeps format-specific feed and recovery policy out of the low-level tree wrapper without weakening
callback lifetime safety.

`CortexMStreamDecoder` maintains an independent post-decoder for each normalized route. All post-decoders emit into
the same `TraceEventSink` while keeping route-specific timestamp and DWT state apart. Events buffered for timestamp
resolution are emitted independently per route. The sink observes semantic emission order, not a global raw-input or
chronological order across routes.

There is no application-wide event queue. `DecodeConsumers` forwards each emitted event synchronously to the output
lifecycle and issue reporter. ETM's retained records belong to individual source stores, with bounded memory and
temporary-file spill, rather than a shared timeline across sources.

### Instruction reconstruction

`CodeImageProvider` in `src/image` imports checked ELF32/AXF executable sections or Intel HEX ranges into owned,
immutable bytes at execution addresses. Each provider belongs to one `pname`; a shared OpenCSD memory callback
selects it by the requesting Trace ID. The callback returns the actual contiguous byte count and leaves holes
unmapped. OpenCSD's memory cache is disabled because its full-block requirement suppresses short reads at image
boundaries. The owned provider already supplies memory-backed reads. No ELFIO dependency or image padding is used.

`EtmRecordMapper` copies raw packet and generic element fields into backend-independent `EtmTraceEvent` values,
including packet bytes, validity and normalized Cortex-M exceptions. No display-string parsing or retained OpenCSD
pointers cross this boundary. Per-operation stores stage callbacks until `EtmTraceDecoder::completeOperation`
has inspected packet and decoder failures. Only accepted callbacks enter the permanent stores; packet status and
confirmed generic prefixes are merged in source order even when a later callback fails.

Instruction output uses confirmed generic ranges. The dependency patches preserve ETMv3 cancellation lookahead
and expose pending state at EOT; a normal end never promotes unresolved ranges or exception returns. Fatal-input
completion replays the confirmed stores without asking OpenCSD to synthesize an EOT. Raw packet stores retain
complete packets independently of reconstruction confirmation.

During replay, `EtmInstructionDecoder` validates a whole range against its image before emitting any PC from it,
then classifies execution using Thumb/IT state and protocol evidence. Ranges of up to 16 instructions reuse
validated opcodes. Longer ranges reread the immutable image incrementally. The packet monitor supplies
selectors, trigger requests and complete global timestamps. The generic decoder provides confirmed instruction
ranges and local cycle deltas. Each timestamp and event is emitted once across the two callback paths.
Replay groups generic rows and fallback packets by their source-local decoder origin, avoiding duplicated
packet rows when several ranges share one packet. The default 256 KiB limit applies to each record store;
spooling and streaming expansion keep memory bounded independently of capture length. Deterministic replay
preserves each source's order without claiming chronological correlation between independent sources.
Replay and cleanup preserve the first failure while still processing other sources and closing both stores.
Secondary close failures produce source-attributed Errors; a failing diagnostic writer does not replace the
primary exception or stop cleanup of remaining sources.

## Recovery after damaged trace

For formatted input, the frame monitor counts skipped payload without a known source ID and payload assigned to
NULL, reserved, or unconfigured IDs. Bounded accounting produces input annotations with the reason, observed ID
when known, byte count, and first formatter output group's raw offset. Counts are deformatted payload bytes,
excluding formatter control bytes; the offset is not the position of each discarded byte. The unassigned prefix
is reported after an assigned group appears or at end of input; skipped-ID totals are reported at end of input.
These Info records do not make the input fatal. No capture bytes are removed or rewritten by ctrace.

An already identified formatted route can also discard initial ITM bytes while seeking its first hardware sync.
The packet collector counts the deformatted bytes reported as `NOTSYNC`, rather than subtracting raw offsets across
interleaved formatter groups. If the route later reaches a committed real sync, it emits one `MissingSync` byte-skip
Info immediately before that sync, not a semantic warning or a manufactured sync. An existing route error/recovery
interval suppresses duplicate initial-loss accounting. The input annotation retains the observed ID and bypasses
output filters. This path covers initial formatted synchronization, not general SWO or malformed-packet recovery.

Recoverable ITM packet errors establish a discontinuity on the affected route at the reported raw-file offset.
Callbacks before that offset are retained. Route-aware transaction buffering discards callbacks from the failing
route at or after it while retaining callbacks from other routes in their original order. Error callbacks only
capture a stable batch; rollback and reset decisions happen after the synchronous OpenCSD operation returns.

For a known ITM route, `ctrace` resets only that route's packet-processor/full-decoder chain. The formatted
deformatter, its current source ID, partially delivered frame, and every other route remain intact. A bounded root
flush drains already unpacked frame segments before the next aligned input block. The raw cursor advances only by the
byte count returned by the DecodeTree, so consumed bytes are never fed twice. OpenCSD resumes the affected route only
after finding a real ITM hardware-sync sequence; `ctrace` never inserts a synthetic sync sequence.

Bytes lost before resynchronization form one explicit route-bound `data-loss` interval. At its boundary, that route's
Cortex-M post-decoder flushes pending events, resets incomplete DWT correlation, and marks timestamps unreliable until
the stream supplies enough timing information again. A route that does not resynchronize closes its interval as
unresolved at end of input. The issue remains part of the ordered `TraceEvent` stream, so diagnostics and enabled
output backends observe the same recovery boundary.

Initial ITM synchronization is tracked independently per formatted route. At end of input, a configured route that
received payload but has no committed real hardware sync emits a route-bound `OpenCsdMissingSync` Error. A sync from
a rolled-back transaction does not satisfy this check. The error retains healthy route output and completed
diagnostic artifacts but makes the invocation fail. Routes with no received payload are not diagnosed as missing sync.

An error without a usable route, a deformatter error, failure to reset the route, repeated lack of decoder progress,
or an unsuccessful bounded wait/flush operation aborts the current raw-file job. The fatal-input output policy
retains committed CSV rows with a global abort record, but removes the incomplete CTF bundle. Only completed bundles
contribute to target-level XML.

ETM source-local recovery reuses the formatted pump's consumed-byte accounting, targeted reset and bounded flush.
The session delegates error qualification to `EtmTraceDecoder`, which considers the supported profile, configuration,
packet status and EOT phase. It retains other sources and the affected source's confirmed prefix, then resets that
source's parser/full decoder and classifier state. ETM owns its synchronization and recovery interval; the ITM
collector must not wait for an ITM sync on an ETM route. A recovery boundary enters replay as `NO_SYNC`, so Thumb/IT
state cannot cross the loss. Reconstruction resumes only after complete source synchronization: usable I-Sync for M4,
or TRACE_INFO plus usable address/context for M7, following A-Sync. The original Error impact remains even after
resumption. The precise supported error families are listed in the
[instruction-trace recovery contract](instruction-trace-design.md#source-local-recovery).

Native warnings for operational ETM failures also have failing impact; an unqualified warning or hard fatal response
cannot be hidden by a recoverable error from the same operation. A confirmed incomplete EOT packet produces a local
terminal Error: discard that source's EOT generics, retain its confirmed prefix and status, and finish healthy ETM/ITM
sources without a global abort marker. There is no reset at EOF. The adapter qualifies only its exact synthetic
diagnostic and matching source/index; WAIT, unknown/configuration/API errors or hard fatal responses still abort.
An unsuccessful reset also aborts the input. Image gaps retain the separate nonfatal packet-fallback behavior and
can resume reconstruction when code and decoder state are available. ETM tracks initial usable synchronization
separately from alignment and from later loss. A valid terminal DISCARD is a nonfailing discontinuity;
known pending ETMv3 state is reported through `eo_trace` plus nonfailing CLI Info. Neither is diagnosed as failure
to reach initial synchronization.

## OpenCSD diagnostic callbacks

The callbacks remain complementary; no single callback reports every damaged-input condition.

| Input | Use in ctrace |
| --- | --- |
| `LogError` | Native code, severity, message, optional index and source ID. |
| `RawPacketDataMon` | Hardware SYNC, overflow, NOTSYNC, malformed packets, and incomplete EOT packets. |
| `TraceElemIn` | ITM/DWT semantics and ETM instruction ranges, context, exceptions and terminal state. |
| `TraceRawFrameIn` | Route attribution and accounting for unassigned, NULL, reserved, or unconfigured source IDs. |
| Root response and consumed count | Continue/wait/fatal handling, progress validation, and warning fallback. |

Recovery is decided after the root operation returns. Packet previews copy at most 16 bytes. A warning response
without a warning/error callback emits one non-discontinuous warning; generic no-sync/EOT elements do not duplicate
the packet-monitor diagnostics.

OpenCSD logs an ITM packet error before invoking the raw-packet monitor. Ctrace
therefore joins their observations after the operation using the normalized route
and exact OpenCSD packet index. The copied context survives transaction rollback
until that operation's logger diagnostics have been emitted; a new operation
clears it. No pointer into the producer's buffer is retained. Typed message data and packet
context survive until output formatting. Verbose CLI preserves native detail and the bounded
packet preview; normal CLI and CSV use the same compact category, cause and meaningful counts from the shared
[message catalog](message-system-design.md).

Packet context renders stable `packet`, `packet_size`, `packet_bytes`, and `packet_bytes_truncated` fields. The preview
contains at most 16 hexadecimal bytes with truncation marked outside the brackets. Unavailable bytes remain explicit.
The input-scoped sink identifies their domain with `packet_bytes_kind=file` for unformatted input or `deformatted`
for formatted ITM payload. Formatted preview bytes need not be contiguous in the original raw file.

The current ITM decoder and formatter do not emit `LogMessage` diagnostics or
warning-only root responses themselves. The latter are handled defensively.
`LogMessage` is not promoted into protocol errors: it has no packet index or
source-ID contract and cannot justify resetting a decoder. The ITM and ETM adapters each accept only
the generic families defined by their supported profile. Existing SYNC, overflow,
NOTSYNC, and EOT reporting is not duplicated by extra callback hooks.

Formatted recovery diagnostics distinguish later synchronization from no SYNC before EOT. Compact text reports
the number of raw bytes affected; verbose text also reports OpenCSD's next hardware-SYNC index or unresolved span.
Their raw interval is a
source-position span, including formatter control and interleaved streams, not an
exact count of discarded protocol bytes. A formatted packet index can identify a
deformatter output group rather than the exact physical position of its first
byte. Packet rollback remains separate from the fatal-input output policy described above.

## Suggested code-reading path

1. Start at [`CtraceMain.cpp`](../src/CtraceMain.cpp) for command-line handling and top-level error policy.
2. Follow [`TraceDirectoryJob.cpp`](../src/control/TraceDirectoryJob.cpp) and
   [`TraceRunDiscovery.cpp`](../src/tracerun/TraceRunDiscovery.cpp) for target/channel selection and input preflight.
3. Read [`FileDecodeJob.cpp`](../src/control/FileDecodeJob.cpp) for output preflight, chunked input, pipeline
   construction, and finalization.
4. Continue through [`DecodePipeline.cpp`](../src/decode/DecodePipeline.cpp),
   [`OpenCsdItmDecoder.cpp`](../src/decode/OpenCsdItmDecoder.cpp),
   [`OpenCsdTreeSession.cpp`](../src/decode/OpenCsdTreeSession.cpp), and
   [`CortexMStreamDecoder.cpp`](../src/decode/CortexMStreamDecoder.cpp) for the tree, protocol, and semantic decode
   representations.
5. For ETM, follow [`EtmTraceDecoder.cpp`](../src/decode/EtmTraceDecoder.cpp),
   [`EtmRecordMapper.cpp`](../src/decode/EtmRecordMapper.cpp),
   [`EtmInstructionDecoder.cpp`](../src/decode/EtmInstructionDecoder.cpp) and
   [`CodeImageProvider.cpp`](../src/image/CodeImageProvider.cpp) for confirmation, owned records and code reconstruction.
6. Use [`TraceEvent.h`](../src/model/TraceEvent.h) as the semantic contract between decoding and all consumers.
7. Finish with [`DecodeConsumers.cpp`](../src/control/DecodeConsumers.cpp) and
   [`TraceOutputLifecycle.cpp`](../src/output/TraceOutputLifecycle.cpp), then inspect either the CSV or CTF backend.

This path follows one trace file through the system without requiring the build-target graph or every backend detail
up front.

## Module boundaries

### Entry point and orchestration

| Module | Responsibility |
| --- | --- |
| `src/CtraceMain.h` | Platform-independent entry point used by the executable trampoline |
| `src/cli` | Command-line parsing, value normalization, and validation |
| `src/control` | Solution-set orchestration, raw-file access, output setup, and per-file decode jobs |
| `src/diagnostics` | Structured diagnostics, severity tracking, and decoder issue reporting |

`control` is the composition layer. The raw-file reader is a private implementation detail of `FileDecodeJob`, not a
separate module or public abstraction. Control may depend on the other application modules, while lower-level modules
must not depend on control jobs or command-line details.

### Trace-run metadata

| Module | Responsibility |
| --- | --- |
| `src/tracerun` | File discovery, YAML parsing, schema subset validation, and normalized metadata |

The YAML reader's validation, provisional input-format, and metadata rules are recorded in the
[constraints](constraints.md).

`CtraceRunMeta` is the boundary between the YAML representation and runtime processing. `TraceRunInputDescriptor`
combines it with the selected open raw file and effective format. Decode and
output modules consume these normalized values instead of navigating YAML nodes or repeating discovery decisions.

### Decode and event model

| Module | Responsibility |
| --- | --- |
| `src/decode` | Raw-byte decoder interface, OpenCSD integration, packet recovery, timestamps, and Cortex-M semantics |
| `src/image` | ELF and Intel HEX import with immutable code regions per processor |
| `src/model` | Backend-independent event types, quality information, and event selection |

OpenCSD is isolated behind adapter classes in `src/decode`. OpenCSD-specific elements do not escape into the output
modules. The post-decoder and ETM mapper produce `TraceEvent` variants such as software trace, DWT data, exceptions,
timestamps, overflow, trace issues and owned ETM records. `TraceSelection` owns the stable public type names and
maps semantic events onto that release-facing set.

Each event retains a normalized route identity and can retain its raw index, architectural Trace Bus ID, timestamp,
and quality state. The private route ID distinguishes even routes without an ATB ID; it is never exposed as a public
stream number. This allows diagnostics and backends to make independent decisions without reconstructing decoder
state.

`TraceByteSkip` is deliberately separate from `TraceEvent`: it carries a formatter-group offset, skipped payload-byte
count, reason, and optional observed ID. An observed ID may be NULL or reserved; it must not be turned into a decoded
route or assigned an invented clock for output convenience.

### Output

| Module | Responsibility |
| --- | --- |
| `src/output` | Backend requirements, output planning, and lifecycle management |
| `src/output/csv` | Stable CSV schema, row mapping, filtering, and file output |
| `src/output/ctf` | CTF metadata and stream encoding plus Trace Compass analysis XML |

Output requirements are evaluated per backend and selected route. For example, missing CTF-specific metadata on an
active route may disable CTF while an independent CSV output remains valid; metadata on a route excluded by the
stream filter is not required. `--all` therefore does not make the backends share failure state unnecessarily.
Selected ETM routes disable CTF with an unsupported-profile error. When type or stream selection excludes ETM,
the output plan passes those exact route identities to the CTF backend so their records and route-local diagnostics
can be skipped without creating unsupported streams. Unknown routes and mismatched identities still fail validation.

Each input writes separate `<set>.<channel>.csv` and `<set>.<channel>.ctf` artifacts. One optional
`<set>.traceanalysis.xml` describes the target's eligible completed bundles. CTF always uses the channel-qualified
path, including single-input runs; existing `<set>.ctf` bundles and old per-channel XML files are not migrated or
removed. The [CTF profile](ctf-format.md#files-and-common-structure)
records this intentional difference from the published bundle path.
All input types and both ETM modes use the same [ten-column CSV](instruction-trace-design.md#csv-format).
The decoder maps protocol packets and splits numbered events in PC mode. The CSV backend keeps packet bytes
and decoder metadata internal. ETM notes report diagnostics and identify the source of streamless trigger requests.

CSV writes one combined file per input in sink callback order. `CtfBundleOutput` owns a bundle-local metadata model and
lazily creates a stream writer for each formatted route that emits selected events. Representation changes stay in
the backends: for example, CSV retains a DWT/PMU counter mask in one row while CTF expands it into individual records.

CTF finalization retains only emitted streams and exposes the completed metadata. `TraceDirectoryJob` gives these
results to a target-scoped `TraceCompassXmlOutput`; it does not discover contributions by scanning existing CTF files.
The collector prepares the target XML before the input jobs and writes it after all inputs have been attempted.
Only observed graphical topics in freshly completed bundles contribute views. Without graphical topics, it leaves no
XML; point events remain in the CTF event table.

Each contributing bundle must retain exactly one clock domain. Multi-clock bundles remain valid CTF but are excluded
with a warning because the supported reader cannot safely order their independent streams. Separate single-clock
bundles can contribute to one XML without clock correlation or timestamp rebasing. Every clock, including legacy
`swo_clock`, has a UUID; the XML scopes state by the reader's `hostId` (that UUID), public `cmsis_trace_bus_id`, and
topic. Channel/processor labels are display-only, and the private CTF `ctrace_route` context is no longer needed by
the XML. A deterministic namespace derived from the contributing clock identities prevents analysis/view collisions
between target XML files. The legacy binary event layout is unchanged.

The [CTF profile](ctf-format.md) defines event schemas, metadata, clock mappings, legacy layouts, and
[XML projection](ctf-format.md#generated-trace-compass-analysis). Cross-backend compatibility and failure rules belong
to the [output constraints](constraints.md#observable-behavior-and-output-safety).

Outputs use an explicit `start`, `writeEvent` / `writeByteSkip`, `stop`, and `abort` lifecycle. `TraceOutput`
owns the active state and common write-failure cleanup; concrete backends implement the protected lifecycle hooks.
The byte-skip hook defaults to no output, as required by CTF; CSV implements it independently of event filters.
A successful backend can finish even if another backend fails. When `FileDecodeJob` catches `OpenCsdFatalError`, it
passes a `TraceDecodeAbort` to output finalization. The default backend policy removes incomplete artifacts, as
required for CTF. CSV instead appends a global abort record and closes the already committed rows. Failed
CSV writes or finalization still remove the unreliable file; failures before output startup do not create one.
Target XML has an independent lifecycle: a failed input cannot remove another input's completed bundle or views,
and an XML preparation/write failure leaves completed CTF and CSV outputs intact. Preparing target XML never migrates
or removes historical per-channel XML files.

## Diagnostics and failure semantics

Diagnostics carry a severity, compact message, normal context, optional detailed message, detailed context, typed
raw-location data, visibility, and impact. Severity describes the issue, while impact
determines whether the current job must fail. This distinction allows a trace-run generation error to remain visible
without necessarily preventing the decoding of otherwise valid trace input.

`MessageCatalog.inc` owns ctrace's diagnostic templates and generates the central `MessageId` enum. Each entry keeps
its detailed and compact text together. `Messages` substitutes positional arguments; typed `TraceMessages` and
`DiagnosticMessages` adapters select IDs and arguments. Trace records remain structured until output; CLI-only
messages can be formatted at their existing call sites. See the [message-system design](message-system-design.md).

`StderrDiagnosticSink` selects normal text or detailed text/context for `--verbose` / `-v`. Normal trace messages match
CSV notes; raw offsets/ranges, cycle intervals, native codes and packet previews remain verbose details. Selected
configuration, metadata, prescalers and run statistics use `Visibility::Verbose`; byte-skip Info, warnings and errors
remain normally visible. Operational file/field/cause details remain actionable without verbosity. The option does
not affect decoding, file outputs, event filtering or failure counts; `DiagnosticSink::report` counts impact before
the sink makes its presentation choice. There is no global mode or text-based context filter.

Typed raw locations preserve zero-based original-file byte offsets, optional exclusive interval ends, and observed
synchronization positions. The input-scoped sink uses file size and effective format to render `raw_offset`,
`position_kind`, and a bounded `read_offset`/`read_length` window. Exact unformatted positions, formatted
source-position hints, and decoder progress are distinguished as `exact`, `formatter_hint`, and `input_progress`.
Inspection windows are at most 128 bytes, include nearby context, and are clipped to EOF; formatted starts are
16-byte frame aligned. The window supports targeted hex inspection without promising independently decodable trace.
Missing `previous_sync_offset` and `next_sync_offset` values remain `unknown`. Verbose context values are quoted and
escaped when needed, keeping paths and control characters unambiguous. Default context rendering stays unchanged.

One verbose `RawInputInspection` Info per input reports its absolute path, size, effective format/framing,
configuration, ctrace version, and the byte-based zero-origin offset convention. The absolute path retains symbolic
links and `..` without lexical rewriting. Size comes from the retained input handle during preflight, so replacing
the path does not substitute an unrelated file's size. Context enrichment computes read
windows from known positions; it does not rescan or copy the capture. CSV and CTF receive no inspection fields.

Decoder issue packets remain part of the event stream. `DecodeConsumers` reports every issue to stderr independently
of output filters and forwards all events to the backends. The backends apply stream and type selection internally;
selected issues become CSV error rows or CTF trace-status events. Repeated issues are not silently collapsed.
Ordinary route-bound CSV warnings and errors both use the `error` selector: an explicit type filter must include
`error`, and the route must pass the stream filter. The published CSV schema has neither a `warning` type nor a
severity column; diagnostic severity remains available in CLI output.

A fatal decode abort adds an input-wide CSV `type=error` record regardless of type or stream selection. Only `type`
and `note` are populated. The note starts with `Decode aborted; trace incomplete` and appends a compact
structured cause when available; normal CLI shares this text, while verbose CLI adds the processed-byte count and
detailed reason. The empty cycle and stream fields avoid
inventing a timestamp or assigning the input-wide termination to one route. This is
a ctrace output contract beyond the published specification, which does not define partial-file retention or
global abort records. It does not turn ordinary route-bound diagnostics into unfiltered CSV rows.

Byte-skip annotations are non-failing Info, not synchronization events. CSV uses `type=info`, `N bytes skipped: reason`,
the observed formatter ID in `stream` when known, and empty `cycles`, `index`, `value`, `pc`, and `address` fields.
The first formatter output group's raw offset is included only in the verbose CLI message.
These rows bypass both type and stream filters; `info` is not a new selectable event type. CTF ignores them instead
of creating routes or clocks, and CLI Info remains visible in CTF-only mode. The existing once-per-ID unsupported
source warning remains separate from byte accounting. A route-bound missing-sync Error follows ordinary output
selection but always contributes to command failure; its text does not repeat the byte count already reported as Info.

Overflow CLI warnings stay aggregated per internal route. Normal wording is `Trace overflow; timestamp discontinuity`, with
`N more occurred` when needed; verbose output also identifies the first known timestamp, first and last raw positions,
up to three position samples and the number omitted. The bounded sample list prevents aggregation from growing with
the capture size. CSV retains one compact overflow note per selected event. Overflow warnings alone are non-failing.

An invocation-wide diagnostic sink aggregates failures while remaining inputs in the same set and other solution
sets continue, then determines the final process status. Errors are rendered as `error` even when their impact causes
a non-zero exit status. Unhandled internal ctrace failures also terminate the command after an error diagnostic.
An input-scoped forwarding sink adds `inputChannel` and `input` context to every file-job diagnostic while preserving
its severity, failure impact, visibility and optional detailed fields, including typed raw locations. Producer reference
annotations are reported once per configuration, before file jobs, and their foreign text remains intact in both CLI modes.

## External dependencies

`cxxopts` provides command-line parsing, `yaml-cpp` is confined to the trace-run reader, OpenCSD is isolated behind
the decode adapters, and GoogleTest is used only by test targets. Babeltrace and Trace Compass are acceptance
consumers, not linked runtime dependencies. Exact revisions, licenses, and build configuration for the packaged
dependencies are documented in the [third-party notices](THIRD_PARTY_NOTICES.md).

OpenCSD 1.9.0 installs the ITM configuration and packet types in `opencsd/itm/trc_pkt_types_itm.h`.
The ITM adapter still uses `common/` and `interfaces/` headers to collect every structured error from each
data-path operation. The public C API exposes only the last structured error through `ocsd_get_last_err()`.

The [OpenCSD patch specification](opencsd-patches.md) defines the local decoder changes.
The [issue notes](opencsd-issues.md) document reproductions and remaining interface limitations.
Dependency tests of shared PTM/ETE paths do not extend ctrace's supported profile.

## Extension points

### Add a raw trace channel

Implement a decoder that produces `TraceEvent` values, add it below `src/decode`, and select it in the control layer
for the corresponding channel. A new protocol carried by formatted CoreSight input additionally needs an explicit
protocol route from configuration; an observed unknown formatter ID is deliberately not enough to choose a decoder.
Reuse the input descriptor, diagnostics, event selection, and output backends rather than creating a second raw-input
architecture.

### Add an event type

Extend the model and its stable type names first. Then update the relevant decoder, selection behavior, and every
backend that can represent the event. Tests should cover semantic mapping separately from backend serialization.

### Add an output backend

Derive from `TraceOutput`, implement its backend hooks, define backend-specific preflight requirements, and add it to
the output plan and lifecycle. The concrete destructor must call `abortNoexcept()` while its backend members are still
alive. Do not introduce backend-specific state into the decode pipeline or event model.

## Test architecture

Unit tests under `test/unit/src` mirror the production modules. Shared file, event, and diagnostic helpers live under
`test/unit/support`. One CTest entry runs the complete GoogleTest executable and writes its XML report.

Executable-level coverage and fixture ownership are documented next to the
[integration tests](../test/integration/README.md) and [test data](../test/data/README.md).

## Build and CI structure

The source tree has eight static library targets: `ctrace-model`, `ctrace-image`, `ctrace-cli`, `ctrace-trace-run`,
`ctrace-diagnostics`, `ctrace-decode`, `ctrace-output`, and `ctrace-control`. Their `ctrace::` aliases expose the
shorter module names inside CMake. The common `ctracelib` OBJECT target contains `CtraceMain`; the executable adds only the
platform trampoline and manifest where required. Dependencies form a directed, cycle-free graph with `control` as
the composition root.

The tool-specific GitHub workflow is triggered for matching pull requests and pushes to `main` and reacts to
published releases. Only its release job is selected by a `tools/ctrace/<version>` release tag. The build matrix
covers Windows AMD64 and Arm64, Linux AMD64 and Arm64, and macOS Arm64 binaries. Unit and
integration tests run on Windows AMD64, Linux AMD64, and macOS Arm64; Windows Arm64 and Linux Arm64 remain
compile-only. Native Linux additionally runs the exact Babeltrace 2.0.5 consumer gate on AMD64. CI enforces 100%
source-line coverage for `tools/ctrace/src`; branch coverage is retained for review but is not the merge gate. The
versioned manual Trace Compass Server/TSP acceptance record is documented beside the
[integration tests](../test/integration/README.md).
The release version compiled into the executable is derived from the same tag.
Local macOS Release and Linux aarch64 GCC 13.3.0 Debug validation now pass, including the Linux Babeltrace gate
and 100% source-line coverage (9,585/9,585), including source-local ETM recovery and EOF isolation.
Branch coverage remains separate.
The full platform CI matrix and release qualification remain open. Exact test counts and M4/M7 reference comparisons
are recorded in the
[instruction-trace qualification status](instruction-trace-design.md#62-production-qualification).

`scripts/package-release.sh` packages the five platform binaries, the devtools license, third-party notices, and
dependency licenses into `ctrace.zip`. Its `SHA256SUMS` file covers the packaged binaries and license/notice files;
it is not a checksum of the zip archive itself or a signing/notarization statement. Dependency licensing is documented
in the [third-party notices](THIRD_PARTY_NOTICES.md); unfinished release work remains in the
[TODO list](todo.md).

## Design history

The [initial ctrace import](https://github.com/Open-CMSIS-Pack/devtools/commit/772c7911e61b8066f09c5cfbfe03fe4fc0ee021e)
introduced the pre-TB architecture and constraints on 2026-07-30. The [multi-source design record](multi-source-design.md)
describes the subsequent migration to a shared DecodeTree, route-local recovery, and multi-stream output. It links
the original planning history and distinguishes later contract changes; the live architecture, constraints, and CTF
profile remain the current implementation references.
