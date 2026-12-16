# ETM instruction trace in ctrace

## 1. Status and scope

**The offline conversion contract is implemented for Cortex-M4 and Cortex-M7.** The two modes share one
CSV schema. The reference replays use prepared run files. End-to-end interoperability with generated
metadata remains an [integration dependency](#pyts-utility).

On 2026-12-16, all four runs passed with prepared metadata. Each capture was decoded twice, once for instructions
and once for protocol packets.

| Reference | Confirmed instruction positions | ETM packets and parser status | End of capture |
| --- | ---: | ---: | --- |
| Cortex-M4 / ETMv3.5 | 7,933 | 2,653 | Final range withheld. Cancellation unresolved. |
| Cortex-M7 / ETMv4.0 | 3,809 | 1,267 | Final discard retained as a discontinuity. |

These counts measure different outputs. Neither count is the total number of CSV rows.
See [replay results](#62-production-qualification) and [acceptance criteria](#63-interface-and-decoder-acceptance).

### Release scope

- Convert a saved trace buffer into one CSV per input. Choose individual instructions (default) or decoded
  protocol packets. ITM, DWT and ETM records share the same ten columns.
- Decode ITM alone from a mixed capture without loading firmware. Only PC reconstruction needs a matching
  image. If bytes are missing inside a loaded image, keep confirmed instructions and show packets for the gap.
- Report observed timing and ETM requests to stop capture. Instructions have no estimated cycle counts.
  A trigger request gives no confirmation that the sink stopped.

This release covers the two profiles above. CTF retains its existing ITM/DWT support.
Disassembly, ETM data trace, MTB, additional cores and sink-trigger detection are outside scope.

### Compatibility and dependencies

`--instructions pc|packets` replaces the previous ETM mode option. Both modes use the same CSV filename.
Consumers of ITM/DWT-only input also need the [ten-column header](#csv-format).
The [capture tools](#pyts-utility) own generation of the run files. The existing CTF profile is unchanged.

**Diagnostic filters.** Selecting [errors or overflows alone](#diagnostic-only-selection) preserves the
decoder mode. In the default mode, selected instruction-capable ETM sources still require firmware images.

| Reader | Start here |
| --- | --- |
| Tool users | [Current commands](examples/README.md#replay) and [CLI](#ctrace-utility) |
| CSV consumers | [Columns](#csv-format), [event types](#b1-trace-types) and [packet names](#b2-packet-inventory) |
| Implementers | [Implementation](#implementation-map), [decoder](#32-decoder-and-packet-monitoring), [tasks](todo.md) |
| Integration | [YAML](#file-structure-of-ctrace-runyml), [Toolbox](#toolbox-alignment), [patches](opencsd-patches.md) |

## 2. Conversion contract

This section defines the target behavior based on the experimental [CMSIS-Toolbox trace interface][toolbox-trace]
introduced in [PR #749][toolbox-pr]. The [capture reference](#appendix-c-capture-and-toolbox-reference)
documents upstream settings and local extensions.

### Directory and file structure

| Directory or file | Producer | Purpose |
| --- | --- | --- |
| `.cmsis/<solution-set>.ctrace.yml` | User / Trace Generation dialog | Capture settings per processor. |
| `.trace/<solution-set>.ctrace-run.yml` | pyTS | Generated capabilities, images and register setup. |
| `.trace/<solution-set>.<channel>.raw` | Capture backend | ETM input through formatted `TB` or `TB_<name>`. |
| `.trace/<solution-set>.<channel>.csv` | ctrace | One CSV per input, with the shared ten-column schema. |

- Keep the CSV filename independent of `--instructions`. Use separate working directories to retain both outputs.
- A formatted RAW may carry several sources. Bind each ATB `stream` to its protocol and processor, with separate state.
- [ETM trigger requests](#trigger-assignment) have an empty CSV `stream`. Their source ID appears in `note`.
- Select [`trace-buffer`][toolbox-buffer] under `debugger.trace[]` using `debug-topology.trace-sinks[].tracebuffer`
  from [`*.cbuild-run.yml`][toolbox-topology]. Match the name when several buffers are present.
  A named buffer produces `TB_<name>`. The [formatting rules][toolbox-format] always use the formatter for TB.
  Leave the local `trace-format` override unset. TB defaults to 16-byte memory-aligned frames.
  The local SWO default remains unformatted ITM.

### `ctrace` Utility

The [published CLI][toolbox-cli] uses `ctrace <trace-dir> [options]`. Process each selected solution set and
channel independently. With no output option, validate the RAW inputs without writing files.

| Option | Behavior |
| --- | --- |
| `--csv` | Write `<solution-set>.<channel>.csv` for each selected input. |
| `--ctf` | Request the [existing CTF output](#ctf-format). ETM and all triggers are outside its scope. |
| `-a`, `--all` | Request both CSV and CTF. |
| `-t`, `--target <solution-set>` | Select one solution set. The default includes all sets in the directory. |
| `-c`, `--channel <channel>` | Select a channel. Repeat for several channels. The default includes all channels. |
| `--type <sel> [...]` | Filter output by type. Repeatable, default all types. |
| `--stream <sel> [...]` | Select stream IDs. Repeatable. Any explicit selection excludes streamless triggers. |
| `--instructions <mode>` | Select `pc` (default) or `packets` for ETM CSV. Explicit use requires `--csv` or `--all`. |
| `-v`, `--verbose` | Print detailed diagnostics on stderr. The default is compact. |
| `-V`, `--version` | Print the version. |

`--target` and `--channel` choose inputs. A record must match every active filter. Multiple values of one
filter are alternatives. Omitting a filter imposes no restriction on that field. See the [type list](#b1-trace-types)
and the two exceptions for skipped bytes and the [abort marker](#diagnostics-and-completion).
Formatted streams use [ATB IDs 1–111](../src/model/TraceStreamId.h). The CLI reserves `--stream 0` for unformatted
input. It never selects a streamless trigger.
Selecting `etmv3` or `etmv4` retains that protocol's rows for the chosen mode. Apply filters independently to
[global timestamps](#global-timestamps), [triggers](#triggers-and-output-filters) and their original protocol rows.

#### Command examples

Use separate directories to keep both CSV outputs.
See [the replay guide](examples/README.md#replay) for commands supported by this branch.

```bash
ctrace .trace --csv
ctrace .trace --csv --type itm
ctrace .trace --csv --channel TB --instructions pc
ctrace .trace --csv --channel TB --instructions packets
ctrace .trace --csv --channel TB --type=trigger
ctrace .trace --csv --channel TB --type global_ts
```

#### Mixed inputs and ETM decoder selection

**ITM-only conversion must work without an ETM code image.** For a formatted RAW input containing both ITM
and ETM, `ctrace .trace --csv --type itm` must decode the ITM events even if the ETM payload is malformed.
Determine [image requirements](#instruction-output-and-code-images) separately for each input and stream.

1. Validate the run metadata for each input chosen by `--target` and `--channel`. Resolve all configured
   streams, protocols and processor bindings. Keep this catalogue independent of decoder activation.
2. For conversion, apply `--stream` and `--type` before opening images or creating decoders. Select an ETM
   source only if its stream matches and it can produce a requested record. For [shared types](#diagnostic-only-selection),
   retain all contributing decoders. Preserve the ITM context needed to decode DWT events and timestamps.
3. Use one packet decoder without an image for each selected [event-only source](#event-only-etm-sources)
   and for any ETM source needed only for `global_ts`, `trigger` or both, even with `--instructions pc`.
   For `global_ts`, retain matching ITM and ETM sources that can supply timestamps.
   A [trigger request](#trigger-assignment) requires a `tracehalt` selector and no explicit `--stream`.
   If the source also needs PC reconstruction, use its full decoder for all requested records.
4. Load code images only for sources selected for PC reconstruction. Skip both instruction and packet decoding
   for excluded ETM streams. Missing or unreadable images and invalid payloads on those streams must not
   generate diagnostics or affect the exit status.
5. Read the full RAW input and preserve formatter state across frames. Apply the event filters to the decoded
   records. Keep shared framing errors, genuinely unknown IDs and diagnostics from active decoders visible.

With no output switches, validate all configured sources in each selected input, regardless of `--type`
and `--stream`. Apply default `pc` image checks to instruction-capable sources.
Validate event-only sources with the packet decoder. Create no output files.

The table assumes a formatted trace buffer with ITM on stream 1 and ETMv3 on stream 34.

| CSV selection | ETMv3 decoder | ETM code image |
| --- | --- | --- |
| `--type itm` or `--stream 1` | Inactive | Never opened |
| `--type itm --stream 34` | Inactive, no matching events | Never opened |
| `--type global_ts` | Packet decoder for ETM timestamps, alongside ITM timestamp decoding | Never opened |
| `--type global_ts --stream 1` | Inactive, ITM timestamps only | Never opened |
| `--type global_ts --stream 34` | Packet decoder for stream 34 only | Never opened |
| `--type trigger` | Packet decoder if stream 34 has an active ETM `tracehalt` reference | Never opened |
| `--type trigger --stream 34` | Inactive, trigger rows have no stream | Never opened |
| `--type error` or `--type overflow` | Keep the selected mode | Required only for PC reconstruction |
| No filters, `--type itm etmv3` or `--stream 34` | Active | Required only for PC reconstruction |
| `--type etmv3` with event-only stream 34 | Packet decoder in both modes | Never opened |
| `--type etmv3 --instructions packets` | Packet decoder | Never opened |

##### Diagnostic-only selection

For `--type error`, `--type overflow` or both, retain every contributing decoder that matches `--stream`.
Apply the type filter to CSV rows and preserve the requested decoder mode for each selected ETM source.

- In `pc` mode (default), use the full decoder for instruction-capable sources. Require a code image so
  reconstruction errors remain detectable. A missing or invalid image fails the input before CSV creation.
- In `packets` mode, report packet errors and overflows without opening images or reconstructing instructions.
- [Event-only sources](#event-only-etm-sources) use the packet processor without an image in both modes.

With `--type overflow`, a reconstruction error still produces a CLI diagnostic and a nonzero exit status.
The filter suppresses its ordinary CSV error row. The [input-wide abort marker](#diagnostics-and-completion)
retains its existing exemption.

#### Event-only ETM sources

Classify each processor and ETM stream from its active `ctrace-refs` and effective configuration in
`*.ctrace-run.yml` before opening images. Use the event-only path only when the configuration unambiguously
excludes instruction trace, as in the [trace-halt example](#trace-halt-programming-example). An active
`instructions`, `instructions:start#n` or `instructions:stop#n` reference precludes this classification,
even if no start condition fired. Never infer event-only capture from a missing image or the absence of PCs in RAW.
If the configuration is inconclusive, keep the normal image requirements for the selected mode.

- Use the OpenCSD packet processor in both modes. Never open an image for this source or report an image gap.
  Retain the usual stream, capability and register checks.
- Accept a valid `A_SYNC` (ETMv3) or `I_ASYNC` (ETMv4) from OpenCSD as packet synchronization, initially and
  after a source reset. No instruction address, context or full-decoder callback is required. [O12], [O28]
- Emit complete, confirmed events using the requested [CSV mapping](#packet-and-event-mapping) and filters.
  For example, `I_EVENT` with mask `0x05` produces events 0 and 2 in `pc` and one packet in `packets`.
  Apply [trigger assignment](#trigger-assignment) once. Leave `pc` and `opcode` empty.
- At EOF, an empty source or a synchronized stream ending on a packet boundary needs no further event or
  instruction. Nonempty input that never synchronized, malformed packets and incomplete final packets remain
  [errors](#diagnostics-and-completion). Preserve earlier confirmed events and the normal recovery rules.

#### Instruction output and code images

Accept only the two modes below. Reject any other value with a CLI error. ITM and DWT decoding remain unchanged.

| CLI | ETM output | Images |
| --- | --- | --- |
| `--instructions pc` (default) | Instructions, events and packets at image gaps. | Only for PC reconstruction. |
| `--instructions packets` | Decoded ETM protocol packets, parser status and diagnostics. | No image files opened. |

Check images only for [selected instruction sources](#mixed-inputs-and-etm-decoder-selection) in `pc` mode.
Emit one row with PC, opcode and execution state per confirmed instruction, including repeated visits to the same PC.

| Condition | Required behavior |
| --- | --- |
| No `ctrace-images` entry for PC reconstruction | Error and nonzero exit. Never switch to packet output. |
| Required image cannot be read or imported | Error and nonzero exit. Reject invalid or conflicting bytes. |
| Loaded images lack bytes for an instruction | Warn and emit decoded ETM packets in place of missing instructions. |

In `pc` mode, the [packet fallback](#confirmed-results-and-image-gaps) applies only to the affected source
and only for the duration of the gap. Keep confirmed instructions, events and parser status in the same CSV.
Resume instruction output automatically as soon as the code bytes and decoder state allow reconstruction.
A confirmed instruction with an unknown predicate still gets an instruction row with `value=0xFF`.

In `packets` mode, decode the protocol fields directly from the trace without reconstructing instructions.
The decoder still requires the protocol, stream, capabilities and effective register setup.

#### Triggers and output filters

The [toolbox specification][toolbox-sink-id] defines a streamless `trigger` at the trace sink.
As a **local extension**, this release emits `type=trigger` only for a decoded ETM packet that matches an
active `tracehalt` reference in `*.ctrace-run.yml`. The row reports the ETM request. Whether or when the
sink responded remains unknown.

ctrace performs no sink-trigger detection. Never infer a sink response from
an ETM packet, the configured trigger path or the end of the RAW input. Future sink support requires a
separate specification for explicit sink evidence and its position in the capture.

| Record | Meaning |
| --- | --- |
| `etmv3` or `etmv4` | The original ETM output for the [selected mode](#packet-and-event-mapping). |
| `trigger` | A short note identifies the ETM protocol and stream requesting a halt. |

Apply the usual filters to each row. `--type trigger` and `--type=trigger` select only trigger rows across the
full input. There is no time window around a trigger. `--type etmv4` selects the original ETMv4 rows only.
With no type filter or with both types selected, keep the ETM rows and one request per match.

Leave `stream`, `packet` and `index` empty on every `trigger` row. An explicit [stream filter][toolbox-filters]
excludes all trigger rows, even when the originating ETM stream is listed in `note`.
For example, `--type trigger --stream 18` selects no events. With `--type trigger etmv4 --stream 18`,
only ETMv4 events on stream 18 match.

If no event matches, the CSV contains only the header unless the usual [skipped-byte annotations](#b1-trace-types)
or [abort marker](#diagnostics-and-completion) apply. CLI diagnostics and exit status follow the normal rules.

##### Trigger assignment

1. Match the decoded OpenCSD packet against active ETM entries in `ctrace-refs` for the same input, processor,
   protocol and stream. A matching ETM `ref` of the form `[<pname>/]tracehalt#<n>` identifies the request.
   Link any corresponding `type: trigger` entry by processor and full `ref`. It has no stream selector of its own.
2. For ETMv3 match `TRIGGER` without an index. For ETMv4 match `I_EVENT` with `index: 0` when bit 0 of the
   event mask is set. Both `0x01` and `0x05` match once. Mask `0x04` contributes no trigger. Other event bits
   retain their normal [ETM mapping](#packet-and-event-mapping).
3. Keep the ETM rows for the selected mode. Emit one additional trigger request per matching packet before filtering.
   Count packet and generic callbacks for the same event only once. Write the source in `note`, for example
   `ETMv4 stream 1`. Append the reference in parentheses for a unique match. If several conditions share the
   selector, retain all candidates for [loopback](#loopback-requests) and omit the reference from the note.
4. Without a matching ETM reference, keep only the normal protocol output. Configuration alone, a DWT match,
   `instructions.stop` and the end of the capture cannot establish a trigger request.

In the [trace-halt example](#trace-halt-programming-example), byte `0x75` on stream 1 carries event mask
`0x05`. Bit 0 matches even though the [packet row](#packet-and-event-mapping) has an empty `index`. [O28]
The example uses `--instructions packets --type etmv4 trigger`. With `--type trigger` only the second row remains.

```csv
cycles,stream,type,packet,index,value,pc,address,opcode,note
,1,etmv4,I_EVENT,,0x05,,,,
,,trigger,,,,,,,ETMv4 stream 1 (tracehalt#0)
```

### CSV format

Write one file named `<solution-set>.<channel>.csv` in the trace directory. Every mode, mixed input and
ITM/DWT-only input uses the same header, even when a filter removes all ETM rows.

```csv
cycles,stream,type,packet,index,value,pc,address,opcode,note
```

Column names and positions follow the [published format][toolbox-csv].
See the [type inventory](#b1-trace-types) for the supported selectors.

| Column | Meaning |
| --- | --- |
| `cycles` | CPU cycles when known. For [`global_ts`](#global-timestamps) only, ticks of the global timestamp clock. |
| `stream` | ATB ID. Empty for unformatted input and all `trigger` rows. |
| `type` | Lowercase output type, including `etmv3`, `etmv4` and `trigger`. |
| `packet` | ETM protocol packet or decoder event name. Empty for [instructions](#instruction-records). |
| `index` | Meaning selected by `type` and `packet`, including I-Sync reason and ETMv4 event number. |
| `value` | Hexadecimal payload, event mask, cycle delta, exception transition or execution code. |
| `pc` | Instruction PC or the program counter reported by DWT or PC sampling. |
| `address` | DWT data address. Leave empty for individual instruction records. |
| `opcode` | Code-image instruction encoding for individual instruction records. |
| `note` | [Compact diagnostics and essential status](#csv-record-details). Empty for ordinary ETM records. |

Write `value`, `pc`, `address` and `opcode` in hexadecimal with a `0x` prefix. Preserve the width of
fixed-size payloads. Use four digits for Thumb-16 opcodes and eight for Thumb-32, including leading zeros.
Put the first halfword first. For example, bytes `2d e9 f0 41` give `opcode=0xe92d41f0`. Leave unavailable
or inapplicable fields empty.

#### Instruction records

In `pc` mode, emit one row per confirmed instruction position. Keep the source `type` (`etmv3` or `etmv4`)
and ATB `stream`. Put the instruction address in `pc` and its encoding in `opcode`. Leave `cycles`, `packet`,
`index`, `address` and `note` empty, including on the last instruction of a range.
CSV readers can identify instruction rows by their populated `pc` and `opcode`.

Examples of an ETMv3 instruction and a taken ETMv4 branch follow.

```csv
cycles,stream,type,packet,index,value,pc,address,opcode,note
,34,etmv3,,,0x01,0x08100000,,0xbf00,
,18,etmv4,,,0x03,0x08001238,,0xe002,
```

Encode condition and branch outcomes in `value` as defined for [instruction records][toolbox-instructions].

| `value` | Meaning |
| --- | --- |
| `0x00` | Instruction condition failed. |
| `0x01` | Executed non-branch, or executed branch not taken. |
| `0x02` | Reserved; never emit as a known execution state. |
| `0x03` | Executed branch taken. |
| `0xFF` | Execution state unknown. |

Check unknown/reserved values before interpreting bits. Bit zero then means executed and bit one means taken.
Execution here means that the condition passed or the instruction was unconditional; it does not prove completion.
CBZ/CBNZ can execute without taking a branch. See [execution classification](#4-instruction-execution-classification).

#### Packet and event mapping

Retain the source stream and leave `opcode` empty for every packet. In `packets` mode, emit the observed
protocol packets and parser status in source order. A complete terminal packet remains valid even when
instruction reconstruction needs lookahead.

The [packet tables][toolbox-packets] name five selectors directly. Each ETM packet row carries one packet name,
even when YAML lists alternatives. Other names follow OpenCSD `packetTypeName` as listed in
[Appendix B](#b2-packet-inventory).

| CSV `type` | CSV `packet` | CSV `index` |
| --- | --- | --- |
| `etmv3` | `I_SYNC` | 0 periodic, 1 started, 2 overflow, 3 debug exit. |
| `etmv3` | `I_SYNC_CYCLE` | Same I-Sync reasons. |
| `etmv3` | `TRIGGER` | Empty. Keep the ETM stream. |
| `etmv4` | `I_TRACE_ON` | Empty. No condition identifier. |
| `etmv4` | `I_EVENT` | Event number for one event. Otherwise empty. |

See [trigger assignment](#trigger-assignment) for the additional streamless row on a `tracehalt` match.
A stop reference carries neither `packet` nor `index` on its ETM entry.

| Record | Required mapping |
| --- | --- |
| ITM and DWT | Leave `packet` and `opcode` empty. Preserve channel/comparator `index` and payload widths. |
| Existing `exception` type | Architectural exception in `index`; `value=0x1/0x2/0x3` for enter/exit/return. |
| ETM exception/context/address metadata | Keep decoder fields internal. Preserve protocol-specific selectors. |
| Timing | Only [`global_ts`](#global-timestamps) uses global ticks in `cycles`. Leave unavailable values empty. |
| PC sampling | Keep `pc` empty for sleep and prohibited markers. Preserve their explanations in `note`. |

The [packet table][toolbox-packets] defines `index` as an event number. The following local rules cover
single and multiple events in one `I_EVENT` packet. Keep `type=etmv4`, `packet=I_EVENT` and the source stream.

- In `pc` mode, including event-only capture, write one event row per set bit in ascending order.
  Use the bit position (0–3) as `index` and leave `value` empty. Omit the aggregate packet row.
- In `packets` mode, write one row per decoded packet in source order. Store the complete
  mask as a two-digit hexadecimal byte in `value`. Set `index` to the bit position if exactly one bit is set.
  Otherwise leave `index` empty.
- During [image-gap recovery](#confirmed-results-and-image-gaps), a packet emitted in place of missing
  instructions uses the `packets` mapping once. Do not also emit split event rows for that packet.

| Mask | Mode | ETM rows | `index` in output order | `value` |
| --- | --- | --- | --- | --- |
| `0x04` | `pc` | 1 | `2` | Empty |
| `0x04` | `packets` | 1 | `2` | `0x04` |
| `0x05` | `pc` | 2 | `0`, `2` | Empty on both rows |
| `0x05` | `packets` | 1 | Empty | `0x05` |

Process each packet once even when OpenCSD also reports a generic event. In both modes,
[trigger assignment](#trigger-assignment) checks the decoded mask before CSV formatting and filtering.

`event` and `pmu` remain the existing profiling and counter types. `overflow` and `error` have no capture-setting
reference.

#### Generic ETM records

In `pc` mode, keep the source `type` (`etmv3` or `etmv4`) and ATB `stream` for the following decoder events.
Use the [OpenCSD element name][O17] without `OCSD_GEN_TRC_ELEM_` in the CSV `packet` column.

| Event | CSV `packet` |
| --- | --- |
| Trace start or restart | `TRACE_ON` |
| Processor context and exceptions | `PE_CONTEXT`, `EXCEPTION`, `EXCEPTION_RET` |
| Synchronization and end of trace | `SYNC_MARKER`, `NO_SYNC`, `EO_TRACE` |
| Inaccessible code, unknown address or unknown element | `ADDR_NACC`, `ADDR_UNKNOWN`, `UNKNOWN` |

When a [protocol selector](#packet-and-event-mapping) and a generic element describe the same notification,
emit the selector once. For example, keep `I_TRACE_ON` without an extra `TRACE_ON` row.
Use normalized exception metadata internally. Never overwrite I-Sync reasons or event indices.
In `packets` mode, leave out generic reconstruction events. Keep the defined timestamp and trigger rows.

#### Global timestamps

Emit one `type=global_ts` row for each complete global timestamp. Keep the ATB ID in `stream` or leave it
empty for unformatted ITM. On this row, `cycles` holds the unsigned decimal value in
**global timestamp ticks**. Leave `packet`, `index`, `value`, `pc`, `address` and `opcode` empty. Apply no
ITM prescaler or CPU clock conversion to this value.

- **ITM** keeps its existing output. Write one `global_ts` row per reconstructed timestamp. GTS1 and GTS2
  fragments do not produce separate rows.
- **ETM** keeps the protocol row in both `pc` and `packets` mode. Use `etmv3` with `TIMESTAMP` or `etmv4`
  with `I_TIMESTAMP`. Store the complete timestamp in hexadecimal in `value` and leave `cycles` empty.
  Immediately follow it with one `global_ts` row for the same stream, including during image-gap recovery.

For example, ITM stream 1 and ETMv4 stream 18 each report 4096 global ticks. Each occurrence retains its
source identity even when the timestamps have the same value.

```csv
cycles,stream,type,packet,index,value,pc,address,opcode,note
4096,1,global_ts,,,,,,,
,18,etmv4,I_TIMESTAMP,,0x1000,,,,
4096,18,global_ts,,,,,,,
```

Reconstruct each timestamp within its source. A partial update can yield a complete value when the prior
state supplies all remaining bits. After a loss of synchronization, discard stale state. If a complete value
cannot be established, keep the ETM packet with `value` and `note` empty. Retain partial bits internally
and omit the `global_ts` row until a complete value is available.

Count packet and generic callbacks for the same occurrence once. A decoder-generated copy or a marker alone
adds no timestamp. Preserve repeated equal values from distinct occurrences. If a timestamp also carries a
valid CPU-cycle delta, emit the [cycle count](#etm-cycle-counts) after the timestamp pair in `pc` mode.
In `packets` mode, keep the embedded delta internal.

Apply filters to each row separately. In the example, `--type global_ts` selects the first and third rows,
`--type global_ts --stream 18` selects only the third, and `--type etmv4` selects only the second.
Omitting `--type` or selecting `--type etmv4 global_ts` includes all three. The timestamp gives a position
in the source stream. It assigns no time to an individual instruction and imposes no cross-stream ordering.

#### ETM cycle counts

In `pc` mode, leave `cycles` empty on **every reconstructed instruction**, including the last instruction
of a block and blocks containing just one instruction. Keep the execution code in `value`. Never distribute
elapsed cycles over instructions or infer timing from an opcode or its size.

In `pc` mode emit one `packet=CYCLE_COUNT` row per valid CPU-cycle delta in decoder order.
Keep the source `stream` and `type` (`etmv3` or `etmv4`). Leave `index`, `pc`, `address` and `opcode` empty.

- `value` holds the elapsed CPU cycles in hexadecimal.
- `cycles` holds the cumulative CPU-cycle count in decimal when the source has a known starting count and
  an uninterrupted sequence of valid deltas. Neither supported profile supplies a starting CPU-cycle count.
  Track each source independently. If the starting count is unknown
  or continuity is lost, leave `cycles` empty until a reliable count is available. Retain valid deltas.

Handle both OpenCSD `OCSD_GEN_TRC_ELEM_CYCLE_COUNT` and a valid `has_cc` on another element. For an attached
count, place the count row immediately after the associated output. Count each delta once across callbacks.
A global timestamp and its accompanying CPU-cycle delta belong to separate clock domains. Without valid
cycle information, emit no count row. An ETMv3 `P_HDR` field alone cannot establish a cycle count.

For example, a delta of 12 on stream 1 advances a known count of 100 to 112. The second example shows the
same delta on an independent stream with an unknown starting count.

```csv
cycles,stream,type,packet,index,value,pc,address,opcode,note
112,1,etmv4,CYCLE_COUNT,,0x0C,,,,
,2,etmv4,CYCLE_COUNT,,0x0C,,,,
```

In `packets` mode, retain the original protocol names, including ETMv4 `I_CCNT_F1`, `I_CCNT_F2`, `I_CCNT_F3`
and ETMv3 `CYCLE_COUNT` where supported. Keep embedded counts internal. Do not add a decoded
count row or introduce a new ETMv4 wire packet selector in `ctrace-refs`.

#### CSV record details

Leave `note` empty on ordinary ETM rows in both modes, including parser status already identified by `packet`.
Keep packet bytes, lengths, decoder flags, context, addresses and exception details internal. This also applies
with `--verbose`. Preserve the other CSV columns and per-source order. Merge order does not establish timing.

- Keep compact error, warning, overflow, recovery, skipped-byte and abort messages. Preserve PC sampling status.
- Mark only the first fallback packet of each image gap with `Instruction image gap (packet fallback)`.
  Apply the usual output filters. The CLI warns once per source per input regardless of CSV filters.
- On `NO_SYNC`, report a discard, overflow, decoder reset, bad packet or code image mismatch in plain text.
  Leave the initial synchronization note empty.
- On `EO_TRACE`, write `Incomplete reconstruction at end of trace` only for confirmed unresolved state.
  Keep pending counts internal. Normal completion needs no note.
- A streamless [trigger request](#trigger-assignment) retains its source and any unique reference.

These independent examples show an ITM byte, the three start selectors and two inline halt indications.
Each halt indication matches a unique `tracehalt#0` reference in its capture. The `I_EVENT` row uses `pc` mode.

```csv
cycles,stream,type,packet,index,value,pc,address,opcode,note
2518192,,itm,,0,0x53,,,,
,1,etmv3,I_SYNC,1,,,,,
,1,etmv3,I_SYNC_CYCLE,1,,,,,
,2,etmv4,I_TRACE_ON,,,,,,
,1,etmv3,TRIGGER,,,,,,
,,trigger,,,,,,,ETMv3 stream 1 (tracehalt#0)
,2,etmv4,I_EVENT,0,,,,,
,,trigger,,,,,,,ETMv4 stream 2 (tracehalt#0)
```

#### Loopback requests

A request uses `type` and optionally `packet`, `stream` and `index` from the row. The optional `solution-set`
comes from the filename `<solution-set>.<channel>.csv`.
Match `packet` against a scalar or any member of a reference's packet list, with all other supplied selectors still
applying. Several references may match; opening the settings must not imply that an indistinguishable start condition
has been identified. Trigger rows have no stream selector. The origin details in `note` do not change the
published lookup parameters. Error/overflow records do not resolve to a setting.

For `I_EVENT`, pass the event number when present, including `0`. If `index` is empty, omit that selector
from the request and return all references matching the remaining selectors. Never pass the mask as an index.

For [ETM timing packets](#timing-references), pass `type`, `stream` and `packet` from the selected row.
For `global_ts`, pass the source stream when available and omit `packet` and `index`.

##### Timing references

Resolve timing information within the selected input, processor and source stream. The stream identifies
the ITM or ETM decoder that emitted the timestamp. Adding a [`global_ts` CSV row](#global-timestamps) creates
no new trace source. Preserve the existing ITM `timesync` binding and its unformatted input behavior.

For ETM timing packets, use the existing [Toolbox loopback fields][toolbox-loopback].
Within the selected solution set, match the CSV `type`, `stream` and `packet` against `ctrace-refs`.
The packet name must match the scalar or one member of the list. These packets need no `index`.

| CSV `type` | CSV `packet` | `ref` | Capture setting |
| --- | --- | --- | --- |
| `etmv3` | `TIMESTAMP` | `timesync` | `timesync.ETM` |
| `etmv3` | `CYCLE_COUNT` where supported | `timestamps` | `timestamps` |
| `etmv4` | `I_TIMESTAMP` | `timesync` | `timesync.ETM` |
| `etmv4` | `I_CCNT_F1`, `I_CCNT_F2`, `I_CCNT_F3` | `timestamps` | `timestamps` |

For example, these single-processor references distinguish both settings on stream 18. Register writes are omitted.

```yaml
ctrace-refs:
  - {ref: timestamps, type: etmv4, stream: 18, packet: [I_CCNT_F1, I_CCNT_F2, I_CCNT_F3]}
  - {ref: timesync, type: etmv4, stream: 18, packet: I_TIMESTAMP}
```

Selecting `I_TIMESTAMP` opens `timesync.ETM` even when the packet carries a CPU-cycle delta.
Decoding requires no extra references for derived `global_ts` or ETMv4 [`CYCLE_COUNT`](#etm-cycle-counts) rows.
Navigation from those rows is a separate [F6 proposal](cmsis-toolbox-etm-loopback.md).
See the [ETMv3](examples/etm-timing-demo/ETMv3.TB.csv) and [ETMv4](examples/etm-timing-demo/ETMv4.TB.csv)
CSV examples for the corresponding output.

### Diagnostics and completion

For [PC reconstruction](#instruction-output-and-code-images), distinguish a missing image from a gap in
a loaded image. Packet fallback, completion, filtering and partial-output rules are local ctrace requirements.
Errors from active ETM decoders cause a nonzero exit even when output filters hide their rows.
Warnings and Info alone do not fail the invocation.
Existing ITM/DWT and producer diagnostics retain their established impact. [C17]

| Condition | Diagnostic | Required effect |
| --- | --- | --- |
| Missing or invalid image required for PC reconstruction | Error | Reject reconstruction for the input. |
| Gap in valid images | Warning once per source per input | Emit decoded ETM packets until reconstruction resumes. |
| Initial unsynchronized prefix followed by usable sync | Info | Preserve skipped-byte status; no failure. |
| Configured source without payload bytes | None for this condition | No missing-sync error. |
| Normal EOT without evidence of a defect | None for this condition | Export confirmed results; no extra failure. |
| Known unresolved tail at normal EOT | Info | Retain confirmed prefix and unresolved state; no failure. |
| Valid terminal DISCARD after usable sync | Info | Retain prefix and discontinuity; no failure. |
| Payload received, but no usable synchronization by EOT | Error | Nonzero exit; retain other confirmed results. |
| Qualified source-local error | Error | Nonzero exit. Retain prefixes and other sources. Await decoder sync. |
| Recovery without sync by EOT | Error | Retain confirmed results and unresolved recovery; earlier failure remains. |
| Isolated confirmed incomplete ETM packet at EOT | Error | End that source; healthy sources finish; nonzero exit. |
| Unsupported configuration or non-isolatable EOT error | Error | Abort the input; retain safe results. |
| OpenCSD range inconsistent with the image bytes | Error | Suppress all PCs derived from the invalid range. |
| Fatal input or decoder error | Error | Nonzero exit; safe CSV prefix and global abort marker. |
| Spool I/O error | Error | Nonzero exit; retain only reliably replayable confirmed prefixes. |
| CSV write or close error | Error | Nonzero exit; remove the unreliable CSV. |

- Assess synchronization per source. [Event-only sources](#event-only-etm-sources) need only packet synchronization.
  Missing firmware for PC reconstruction is an image error.
  Do not require a generic `TRACE_ON` element: the M7 reference reconstructs instructions without one.
  Remember whether usable synchronization was reached, even after a terminal DISCARD.
  Normal end of trace (EOT) alone cannot establish that reconstruction is complete.
- A valid terminal DISCARD and its `NO_SYNC(discard)` describe one protocol discontinuity. Retain observed status and
  confirmed results; do not issue a global abort marker or demand subsequent synchronization.
  Unresolved reconstruction alone is likewise nonfailing; neither condition clears an earlier failing diagnostic.
  Actual malformed/incomplete packets and overflow retain their own diagnosed cause and impact.
- For terminal DISCARD or a known unresolved tail, report one nonfailing CLI Info per affected source at normal verbosity
  with input/source attribution independently of output filters. In `pc` mode, report the discontinuity
  or unresolved end state on the corresponding status record. Packet mode retains the observed DISCARD packet
  without inferring reconstruction state.
  Do not add `type=info` CSV rows for these conditions. See [trace types](#b1-trace-types) for skipped-byte annotations.
- Parser-status rows retain the source `type` and `stream`. Use the
  [OpenCSD status name](#b3-parser-status-and-generic-records) in `packet`. CSV diagnostics keep the existing
  `error` and `overflow` categories. Do not add a `warning` type or severity column.
- On a fatal input abort, preserve confirmed results from all sources, including buffered results, when reliably
  available and subject to normal output selection. Append one input-wide `type=error` row whose `note` starts with
  `Decode aborted; trace incomplete`.
  Leave all other fields empty. This marker bypasses type/stream filters, following the existing output policy. [C17]
- A failed spool may prevent retrieval of buffered results. Retain only a reliably replayable prefix per source;
  do not silently append later records across an unreadable segment. Publish a safely finalized partial CSV with the
  abort marker; if writing or closing that CSV fails, remove it. Never publish an apparently complete truncated output.
  Failures before CSV startup create no CSV. See [recovery](#source-local-recovery) and [abort](#eot-abort-and-buffering).
- Incomplete CTF artifacts are removed and excluded from target XML. Continue other inputs after an input-local failure
  when the remaining input/output infrastructure is usable. [C17]

### CTF format

This specification and its implementation introduce no CTF records, fields or metadata changes.
ETM instructions, packets, events, status, ETM-derived `global_ts` rows and all trigger rows are CSV-only.
A separate specification will define any future CTF support. The
[existing ITM/DWT profile](ctf-format.md#files-and-common-structure) remains unchanged.

Follow the [published CTF scope][toolbox-ctf]. Selecting ETM output makes CTF unavailable for that input,
even if the selected source sent no bytes. A mixed input filtered to ITM/DWT retains its existing CTF behavior.
With `--all`, retain valid CSV, report the unsupported CTF request, return nonzero and process other inputs.

## 3. Integration boundaries

The [reader][C13] and [route builder][C4] resolve the run metadata. The [selection model][C10] determines
which records reach the output. The decoder provides packet and instruction data to the [CSV mapper][C11].
The following rules apply to each input independently.

| Boundary | Responsibility |
| --- | --- |
| CLI / output planning | ETM selectors and mode, fixed CSV schema and name per input, existing CTF scope. |
| YAML / source routing | Neutral configuration fields and source/image binding; no OpenCSD types in YAML models. |
| `FileDecodeJob` / image readers | Owned code regions, Trace-ID-aware access, and distinct normal/abort completion. |
| `DecodePipeline` / ETM session | One tree per file, independent sources, transaction checks and abort policy. |
| ETM adapters / CSV | Bounded buffering, decoded packets or individual instructions and ordered events/status. |

### File structure of `*.ctrace-run.yml`

The generated file combines capture settings, processor/build information and symbol resolution. Processor capabilities
and effective register-write setup configure each trace decoder.
The reader consumes resolved metadata. It does not compile conditions from `ctrace-setup`.
Image requirements depend on [source selection](#mixed-inputs-and-etm-decoder-selection)
and the [decode mode](#instruction-output-and-code-images).

| Node below `ctrace-run` | Requirement | Role |
| --- | --- | --- |
| `generated-by` | Optional. | Producer/version identity. |
| `ctrace-setup` | Optional. | Copy of `ctrace.setup[]`, including settings without register writes. |
| `ctrace-disable` | Required, possibly empty. | Per-processor disable writes before active setup. |
| `ctrace-caps` | Required for ETM decoding, including `packets`. | Processor core and read-only capabilities. |
| `ctrace-images` | Required for each ETM source selected for PC reconstruction. | Code-image files. |
| `ctrace-refs` | Required. | References and active register writes. |

The producer must include `ctrace-disable` even when empty. Each group requires `regs[]`.
The reader enforces this for `etmv3`, `etmv4` and `trigger` references and accepts older ITM files without the node.
A bare `ctrace-disable:` or an empty list supplies zero writes. All required RW bits must be known after applying the
disable and active writes. The reader also accepts a bare `ctrace-refs:` as an empty list per the [run schema][schema-run].
Formatted input still requires a route. The reader retains `generated-by` and each reference's `symbol-file` as metadata.

For `ctrace-disable`, `ctrace-caps`, `ctrace-images` and `ctrace-refs`, omit `pname` in single-processor systems and require
it for multi-processor systems. Resolve unnamed entries to the sole processor. Reject ambiguous or conflicting bindings.
Each processor uses its own images and capabilities. A processor may own independent ITM and ETM streams.

| `ctrace-caps[]` field | Requirement | Meaning |
| --- | --- | --- |
| `pname` | Multi-processor only. | Processor instance identity. |
| `core` | Required. | Copy of `system-resources.processors[].core` in `*.cbuild-run.yml`, e.g. `CM4`, `CM7`. |
| `regs[]` | Required. | Read-only identification/capability entries with `name` and unsigned 32-bit `value`. |

Examples of capability names are `ETMv3_ETMIDR`, `ETMv3_ETMCCER`, `ETMv4_TRCIDR0` through `ETMv4_TRCIDR2`, and
`ETMv4_TRCIDR8` through `ETMv4_TRCIDR13`. Derive architecture/profile from `core` and protocol from the reference type.
See [source configuration](#31-source-configuration) for the required registers for each profile.

| `ctrace-images[]` field | Requirement | Meaning |
| --- | --- | --- |
| `file` | Required. | One image path, relative to `*.ctrace-run.yml`. |
| `type` | Required. | `elf` for ELF/AXF, or `hex` for Intel HEX. |
| `pname` | Multi-processor only. | Processor whose execution-address space receives the image. |

The inventory is a flat file list. The [pyTS contract][toolbox-pyts] derives it from `*.cbuild-run.yml`
`output[]` entries. The build must supply HEX addresses at execution time. For multiple files on one processor,
ctrace merges ELF and HEX into a single address map, accepts identical overlaps and rejects conflicting bytes.
This merge policy is local to ctrace.

| `ctrace-refs[]` field | ETM/trigger contract |
| --- | --- |
| `ref` | Required reference to the capture setting, e.g. `instructions`, `instructions:start#0`, `CM4/tracehalt#0`. |
| `type` | Required. ETM uses `etmv3` or `etmv4`, the sink uses `trigger` and comparator conditions use `dwt`. |
| `packet` | ETM packet name or list. Required for start and halt, forbidden for stop. |
| `pname` | Omitted for single-processor; explicit for multi-processor. |
| `stream` | Required ATB ID (1–111) for ETM. Omit it on `trigger`. |
| `index` | Scalar or list according to the [selector rules](#capture-settings-in-ctraceyml). |
| `regs[]` | Optional writes with required `name` and `value` and optional `mask`. |
| `info`, `warning`, `error` | Optional producer messages, each a string or list of strings. |
| `label`, `address`, `size` | Optional display label, resolved location and byte count. |
| `symbol-file` | Optional symbol provenance relative to the run file, independent of `ctrace-images`. |
| `data-type` | Optional display hint. Defaults to `unsigned`, also accepts `signed` or `float`. |

Keep each reference for loopback. One condition can produce DWT, ETM and sink references.
Combine compatible ETM references for one stream into one decoder. Reject a shared ID across incompatible protocols
or processors. A sink `trigger` reference has no `packet`, `stream` or `index` and creates no source route.

The [selector validator](../src/tracerun/TraceRunConfig.cpp) checks wire packet names against the protocol and
validates [start, stop and halt selectors](#capture-settings-in-ctraceyml). ETMv3 start accepts either order.
Outside these conditions, indexed ETM selectors identify I-Sync reasons or ETMv4 event numbers in the range 0–3.
DWT references use comparator numbers and ITM references use channel numbers. A `packet` list matches any listed
packet, while the other loopback selectors still apply. An instruction-start packet cannot identify a particular
matching DWT condition.

#### Register accesses

Register names carry their component prefix: `ITM_`, `DWT_`, `PMU_`, `ETMv3_`, `ETMv4_`. Both ETM components use the
architectural base `0xE0041000`; existing ITM, DWT and PMU bases remain unchanged.

- `ctrace-caps.regs` contains read-only `name`/`value` metadata supplied by pyTS; these are not hardware writes.
- `ctrace-disable.regs` and `ctrace-refs.regs` contain hardware writes. An omitted mask means `0xFFFFFFFF`.
- ctrace derives required RW decoder values from that setup, including instruction and trace-halt references.
  Include ETM writes on `type: trigger` entries. See [write order](#reconstructing-effective-rw-decoder-configuration).
- The specification assigns capability values to pyTS. It defines no hardware readback field or handoff from pyOCD.
  The decoder requires values consistent with the actual capture, regardless of how the producer obtained them.
- Architectural power, programming-mode and polling sequences belong to pyOCD. They are not serialized as register
  access sequences in this YAML. pyOCD preserves active DWT watchpoints when applying disable writes.

#### M7 decoder input example

Single-processor M7 excerpt for the archived reference capture; both `pname` and processor prefixes are omitted.
The captured `TRCCONFIGR = 0x00000001` has return-stack compression disabled. Preserve that historical value when
replaying its RAW. The published baseline for new captures enables bit 12.
This excerpt illustrates decoder inputs, not a complete board-specific capture/power sequence.

```yaml
ctrace-run:
  ctrace-disable:
  ctrace-caps:
    - core: CM7
      regs:
        - {name: ETMv4_TRCIDR0, value: 0x080006e1}
        - {name: ETMv4_TRCIDR1, value: 0x4100f401}
        - {name: ETMv4_TRCIDR2, value: 0x00000004}
        - {name: ETMv4_TRCIDR8, value: 0x00000001}
        - {name: ETMv4_TRCIDR9, value: 0x00000000}
        - {name: ETMv4_TRCIDR10, value: 0x00000000}
        - {name: ETMv4_TRCIDR11, value: 0x00000000}
        - {name: ETMv4_TRCIDR12, value: 0x00000001}
        - {name: ETMv4_TRCIDR13, value: 0x00000000}
  ctrace-images:
    - file: InstructionTrace.axf
      type: elf
  ctrace-refs:
    - ref: instructions
      type: etmv4
      stream: 0x12
      regs:
        - {name: ETMv4_TRCCONFIGR, value: 0x00000001}
        - {name: ETMv4_TRCTRACEIDR, value: 0x00000012}
```

The [M7 replay metadata](examples/STM32H7B3I-DK-ETMv4/capture.ctrace-run.yml) adds the continuous
`ctrace-setup` entry and further archived read-only values. Both versions use the TB format default.

### 3.1 Source configuration

Resolve one route per compatible `(processor, protocol, stream)` from all contributing ETM references, including
trace-halt-only sources. Preserve each original reference for loopback. Several start/stop/halt references may
share one route. Sink-wide `type: trigger` references contribute ETM writes to the appropriate processor's
effective configuration. Reject ambiguous component/source binding. Create one decoder per selected ETM route.

| Source metadata | OpenCSD input |
| --- | --- |
| `ctrace-caps.core: CM4`, reference `type: etmv3` | ETMv3 decoder, `ARCH_V7`, `profile_CortexM`. |
| `ctrace-caps.core: CM7`, reference `type: etmv4` | ETMv4I decoder, `ARCH_V7`, `profile_CortexM`. |
| ETM reference `stream` | `reg_trc_id` / `reg_traceidr`; reconcile with programmed Trace-ID bits. |
| `ETMv3_ETMIDR`, `ETMv3_ETMCCER` in caps | `reg_idr`, `reg_ccer`. |
| Effective `ETMv3_ETMCR` writes | `reg_ctrl`. |
| `ETMv4_TRCIDR0`–`2`, `ETMv4_TRCIDR8`–`13` in caps | Required OpenCSD ID-register values. |
| Effective `ETMv4_TRCCONFIGR` writes | `reg_configr`. |

M4 requires both `ETMv3_ETMIDR` and `ETMv3_ETMCCER`. M7 requires every listed IDR0–2 and IDR8–13 value; missing RO
metadata is an error. The effective M4 `ETMCR` or M7 `TRCCONFIGR` must have all 32 bits known after applying writes.
`stream` supplies the decoder Trace ID. If setup writes `ETMTRACEIDR` or `TRCTRACEIDR`, its low seven bits must be known
and equal to that stream ID. Additional captured RO values may be retained without inventing defaults for required ones.

In the 2026-12-16 M7 replay check, the reader rejected an ETM reference without `stream`. With `stream: 0x12`,
applying only the `ETMv4_TRCTRACEIDR` disable value of zero caused a Trace ID conflict. An active write of `0x12`
restored byte-identical packet CSV output. The same binding is required for trace-halt-only ETM streams.

Derive architecture/profile from the build-run core identifier and verify protocol compatibility. Do not accept an
unsupported core by treating its name as an arbitrary alias for M4 or M7. Broader producer capabilities require separate
decoder qualification. Bind `stream -> contributing references -> processor -> code regions`; preserve DWT symbol-file
provenance separately. [C4], [C13]

#### Reconstructing effective RW decoder configuration

The metadata implementation consumes writes in this order. Producers must serialize the same effective configuration
used by the capture backend; matching the YAML parser alone does not establish capture-time interoperability.

1. Retain RO capabilities separately. A `ctrace-caps.regs` value cannot substitute for an active RW configuration value.
2. Apply `ctrace-disable` entries and each entry's writes in file order, then active `ctrace-refs` entries and their
   writes in file order. Include component-prefixed ETM writes from instruction, start/stop, timing and trigger refs.
3. Apply a full write as replacement. Apply a masked write as
   `next = (previous & ~mask) | (value & mask)` with default mask `0xFFFFFFFF`; track which bits are actually known.
4. Require all decoder-relevant bits to be known and consistent. Missing baseline bits are configuration errors,
   not zero. ETMv4 programmable fields can be UNKNOWN after reset, so an absent write is not a documented reset value.
5. Reconcile stream IDs and processor identity across references. Keep unsupported settings distinguishable from
   corrupted packet data; never repair metadata by guessing values to fit a trace.

Later writes replace the selected bits of earlier writes. A present but empty `ctrace-disable` supplies no writes.
Omission is an error for ETM and trigger references. The legacy reader exception applies to non-ETM inputs only.
The effective configuration must match the capture, including any implicit backend changes.
The M7 replay metadata preserves the recorded `TRCIDR12=1`. [O10], [O25]

#### Code-image provider

- Merge selected regions per `pname`; different processors may map different bytes at the same address.
- Static instruction bytes at execution addresses, including RAM code; no relocation, gap padding or dynamic overlays.
- `.bin` is historical reference data, not an input format. pyTS owns inventory generation from build outputs;
  build tooling must supply HEX with execution-address mappings.

| Reader | Import contract |
| --- | --- |
| Intel HEX | Validate record syntax/counts/checksums, EOF and bounds; `00`, `01`, `02`, `04` address/data records. |
| HEX start records | Validate `03`/`05`; do not use them as image bases or trace starting PCs. |
| ELF/AXF | ELF32, little-endian `EM_ARM`, static `ET_EXEC`, usable section headers. |
| ELF code | `SHT_PROGBITS`, `SHF_ALLOC`, `SHF_EXECINSTR`; nonempty bytes at `sh_addr`, any section name. |

[`CodeImageProvider`](../src/image/CodeImageProvider.cpp) imports both formats into immutable regions.
Check bounds, address overflow, available bytes and overlaps. Reject unsupported compression, relocation
and sectionless ELF. Leave BSS and holes unmapped. [E2], [E4], [H1], [H2]
For scatter-loaded RAM code use `sh_addr` as the execution address. [E1], [E6]

Keep the OpenCSD memory cache disabled to preserve short reads at a region boundary. The local Thumb-fetch
patch accepts a complete 16-bit instruction there and rejects an incomplete 32-bit instruction.
See the [image-provider tests](../test/unit/src/image/CodeImageProviderTests.cpp).

For [both captures](#expected-results-for-the-two-raw-files), compare AXF bytes with the archived BIN mapping
at every reconstructed address, including failed and unknown predicates. Exclude BIN padding and preserve holes.
This check covers the supplied image layouts only.

### 3.2 Decoder and packet monitoring

- Use `OCSD_TRC_SRC_FRAME_FORMATTED` / `OCSD_DFRMTR_FRAME_MEM_ALIGN` for TB input. [O2]
- Use `OCSD_CREATE_FLG_PACKET_PROC` plus `IPktRawDataMon` for `packets`, [event-only sources](#event-only-etm-sources)
  and sources used solely for [trigger assignment](#trigger-assignment) or [global timestamps](#global-timestamps).
  Use the raw monitor for packet bytes and size. The C API equivalents are
  `OCSD_C_API_CB_PKT_MON` and `OCSD_C_API_CB_PKT_SINK`. [O30]
- For PC reconstruction use `OCSD_CREATE_FLG_FULL_DECODER`, a memory accessor before data,
  `DecodeTree::setGenTraceElemOutI` and the raw monitor. Copy callback-owned fields/bytes immediately. [O26]
- `DecodeTree::addCallbackIDMemAcc` supplies processor-local mappings; return actual available bytes.
  Its C API equivalent is `ocsd_dt_add_callback_trcid_mem_acc`.
  A missing accessor is fatal; an unmapped read returns short/zero and may emit `ADDR_NACC`. [O26], [O27]
- Provider/storage outlive the tree. The memory callback selects the provider by Trace ID; OpenCSD's image cache is
  disabled to preserve short reads at boundaries.
  [O19], [O23], [O24], [O25]
- Route identity includes source/ATB ID; `pname` alone is not a route key. [C16]

`FileDecodeJob` must apply [source selection](#mixed-inputs-and-etm-decoder-selection) before `prepareEtmSources()`.
If no ETM source is selected, skip image loading and `EtmTraceDecoder` construction entirely.
`OpenCsdFormattedItmSession` installs the active decoders in one `OpenCsdTreeSession`. Disable only the
excluded ETM IDs in the OpenCSD deformatter with `OutputFilterIDs(ids, false)`. Never attach an ITM decoder to
these IDs or flag their bytes as unknown or skipped. The existing OpenCSD API requires no additional patch.

For active ETM sources, `EtmRecordMapper` copies typed callback payloads. `EtmRecordStore` bounds retained
records and spills to temporary files. After each decoder operation, `EtmTraceDecoder` checks diagnostics before
retaining reconstruction output. Final replay merges records per source and origin. `EtmInstructionDecoder`
validates complete ranges and emits PCs without accumulating every instruction. Deterministic replay order
across sources does not imply synchronized clocks or global execution order.

#### Confirmed results and image gaps

- Retain packets and generic elements per source, with packet order, protocol position and local element order.
  Association is many-to-many; decoder positions are not physical RAW offsets.
- Treat callback output as provisional until the synchronous decoder operation returns and its diagnostics have been
  classified. Accept only valid records outside any discarded transaction suffix; callback arrival alone is insufficient.
  Retain observed parser-status bytes and diagnostics even when reconstruction output from that transaction is discarded.
- A confirmed instruction range is complete, no longer speculative or cancelable under the qualified decoder contract,
  and validated against the image bytes. Let the decoder resolve commit, cancel, mispredict
  and discard before PC export. Confirmation concerns reconstruction, not architectural retirement or completion.
- Preserve generic-element order and confirmed output. Packet monitoring captures additional details such as ETMv3
  cancellation. Use generic elements for instruction and context classification.
- In `pc` mode, expand each confirmed OpenCSD range into one row per instruction position. Keep the range
  boundaries and count internal. Withhold speculative, canceled and unresolved positions.
- Retain `I_SYNC`, `I_SYNC_CYCLE`, `I_TRACE_ON`, `TRIGGER` and `I_EVENT` selectors needed for loopback.
  When both packet and generic callbacks describe one notification, preserve the selector without counting the
  event twice. Apply [trigger assignment](#trigger-assignment) once per matching indication in either mode,
  including image gaps. Apply the [mode rules](#packet-and-event-mapping) to each event mask once.
- In `pc` mode, start a gap for the affected source when OpenCSD reports `ADDR_NACC` for unmapped code or
  range expansion encounters missing instruction bytes. Absence of generic output alone cannot establish a gap.
- Starting with the packet that exposed the gap, emit decoded ETM packets in trace order using the
  [packet mapping](#packet-and-event-mapping). If that packet also yielded confirmed instructions, emit those
  instructions first, then the decoded packet once. Mark the [start of the gap](#csv-record-details) in `note`.
  Keep independent events and parser status.
- Resume instruction rows at the first address with sufficient code bytes and valid decoder state. Never infer
  PCs or opcodes across a gap. Leave other sources unchanged. Synchronization loss follows the recovery rules below.
- A range inconsistent with available image bytes is an Error. A failing memory-access API follows the abort
  policy below.

#### Buffered instruction expansion

> **Why ctrace reads the image again.** The OpenCSD 1.9.0 full decoder reads individual opcodes to follow
> control flow. Its standard ETM output groups one or more instructions into an `INSTR_RANGE` with start and
> end addresses, an instruction count and details of the last instruction. Even a single-instruction range
> omits the opcode. To write one CSV row per instruction, ctrace reads the same in-memory image to recover
> the opcodes and locate each PC using the 16-bit or 32-bit Thumb instruction widths. [O17], [O31], [O25]

In `pc` mode, [`EtmInstructionDecoder::expand`](../src/decode/EtmInstructionDecoder.cpp) reuses opcodes
read during validation for short ranges. OpenCSD continues to reconstruct control flow and resolve cancellation.
Its memory callback, decoder interfaces and patches remain unchanged. The `packets` path bypasses expansion.

Use one fixed buffer of 16 `Instruction` entries local to `expand()`. Each entry holds a complete opcode
and its byte width. Derive PCs from `st_addr` and the widths. Keep the buffer out of the record store and
discard it on return. Its capacity never limits the length of a valid range.

1. Validate the range metadata and walk the image using the existing
   [instruction checks](#4-instruction-execution-classification).
   For `num_instr_range` from 1 through 16, retain each complete instruction in order. Check the actual
   count against the declared count and capacity before each store. For longer ranges, skip buffering.
2. Finish validation of the entire range before classifying or emitting any instruction. Check the exclusive
   end address, instruction count and final width. A contradiction already proven by the available bytes
   remains an Error even if later bytes are missing. Otherwise, missing code invalidates the source's predicate
   state and triggers [packet fallback](#confirmed-results-and-image-gaps). Neither case emits PCs from this range.
3. On success, use the same classification and output loop for both paths. Take instructions from the buffer
   for short ranges. For longer ranges, reread the image incrementally. Advance the PC by each width
   and use the endpoint flags only to classify the last instruction. Classify each position once in source order.

The [reference captures](#expected-results-for-the-two-raw-files) motivate the capacity. These are measured
calls to `CodeImageProvider::read` by ctrace during successful expansion, excluding OpenCSD memory requests.

| Capture | Longest confirmed range | Instruction positions | Two-pass reads | Buffered reads |
| --- | ---: | ---: | ---: | ---: |
| M4 / ETMv3.5 | 1 | 7,933 | 15,866 | 7,933 |
| M7 / ETMv4.0 | 15 | 3,809 | 7,618 | 3,809 |

#### Source-local recovery

Recovery is limited to the supported Cortex-M4/M7 profiles and a known source with a usable decoder position.
Classify the native code, source configuration, observed packet status and operation phase together, after the active
decoder operation returns. Native severity or continuation alone does not establish safe reconstruction.

| Native error | Source-local recovery qualification |
| --- | --- |
| `BAD_PACKET_SEQ` | Supported packet/synchronization loss; the missing-Q-address path is excluded. |
| `INVALID_PCKT_HDR` | Invalid/reserved packet header under the validated source configuration. |
| `BAD_DECODE_PKT` | Matching malformed-packet status; decoder UNSET/EXTENSION invariants are excluded. |
| `COMMIT_PKT_OVERRUN` | Cortex-M7 with image-backed decoding; abandon speculative state before resynchronizing. |
| `RET_STACK_OVERFLOW` | M7 with image-backed decoding and captured return-stack tracing enabled. |
| `I_RANGE_LIMIT_OVERRUN` | Patched M7 with image-backed decoding and Q disabled; discard the unfinished range. |

- Discard only the affected source's invalid transaction suffix. Reset its packet processor and, where present,
  its full decoder and dependent state, including speculative and return-stack state. Preserve confirmed results, formatter
  state and unaffected sources. Advance the RAW cursor by the returned consumed count, then drain buffered formatter
  segments; never re-feed consumed input bytes or reset the entire tree for a source-local error.
- ETM owns its recovery interval and records a `NO_SYNC` boundary. M4 reconstruction resumes only after A-Sync and a
  usable I-Sync with a complete address; M7 requires A-Sync, TRACE_INFO, usable address and context. A-Sync or TRACE_INFO
  alone is insufficient. Reset classifier state at the boundary before processing resumed instructions.
  Report whether the source resumed or remained unresolved at EOT; do not infer exact lost instruction counts.
  [Event-only sources](#event-only-etm-sources) resume at packet synchronization without waiting for PC reconstruction.
- Native warnings that represent these operational failures retain Error impact. Successful resynchronization never
  clears that impact, including when type/stream filters hide associated CSV rows. ITM recovery intervals and state
  remain with the existing ITM collector; ETM recovery does not depend on an ITM hardware-sync callback.
- An observed malformed-packet status without a matching native diagnostic still receives a structured source Error.
  A confirmed incomplete packet at EOF ends only that source. Preserve its earlier confirmed records
  and status bytes, discard its EOT generic callbacks, and finalize healthy ETM/ITM sources normally. The Error still
  makes the CLI fail; this isolated case produces no global abort marker and performs no reset or retry at EOF.
  Unknown errors, unsupported configuration/features/ISA, image inconsistency, allocation, memory-access API,
  interface and formatter failures also abort. The [image gap](#confirmed-results-and-image-gaps) policy
  applies only to unmapped code.
  Before retaining ETM callbacks, qualify non-ETM errors against the session's configured ITM routes too;
  a missing or unknown source cannot commit the current transaction merely because its code is usually recoverable.
- Only `FATAL_INVALID_DATA` explained entirely by qualified source failures may enter recovery. Other fatal responses,
  an unqualified error in the same operation, reset failure or exhausted bounded progress/flush retries abort the input.
  EOF isolation additionally requires the adapter's exact incomplete-packet diagnostic, source and position. WAIT plus
  an incomplete EOF packet is input-fatal. A fatal response without a diagnostic is not an implicit packet error.

The [OpenCSD patch specification](opencsd-patches.md#required-decoder-behavior) defines the error propagation,
packet checks, source positions and range limit required here. Configure all ETM packet processors with
`OCSD_OPFLG_PKTPROC_ERR_BAD_PKTS` and `OCSD_OPFLG_PKTPROC_NOFWD_BAD_PKTS`. Image-backed full decoders also
need `OCSD_OPFLG_PKTDEC_HALT_BAD_PKTS` and `OCSD_OPFLG_PKTDEC_ERROR_BAD_PKTS`. Preserve WAIT and fatal responses.
Only the supported M7 profile with Q disabled qualifies for recovery after a range-limit error.

#### EOT, abort and buffering

- On normal input exhaustion, process decoder EOT, classify its output and diagnostics, then finalize the merge.
  EOT must not artificially confirm outstanding speculative or still-cancelable elements. Export only confirmed results
  and observed status. Previously confirmed records that were merely buffered remain exportable; callback timing alone
  does not establish confirmation, so do not reject all EOT callbacks indiscriminately.
- ETMv3 requires cancellation lookahead. At normal EOT, withhold any reconstruction elements still pending that decision,
  including instruction ranges and exception-return markers. Annotate the end-of-trace record as specified in the
  CSV contract. Pending results do not establish cancellation, predicate failure, a gap or an incomplete packet.
  Read [the pending counts](opencsd-patches.md#public-end-of-trace-extension) from the generic `EO_TRACE` payload.
  Check `struct_size` and copy the reason and counts during the callback. The decoder owns the payload. [O31]
- The M4 reference therefore requires 7,933 confirmed instruction positions and one unresolved terminal range.
  Only the last occurrence at `0x08100e34` is withheld; earlier occurrences of that address remain eligible.
  Use the [confirmed sequence](#expected-results-for-the-two-raw-files) when comparing with historical exports.
- Distinguish normal EOT from an incomplete packet at EOT. Retain available bytes internally and export the
  parser status without trusting stale payload fields. The local state patch corrects the ETMv3 defect.
  Isolate this source's terminal failure as specified above. Mixed unknown/global errors still abort the input and
  discard all provisional EOT output; isolated terminal corruption must never mask a wider failure.
- Report unresolved state only when supported by observed packets or qualified decoder output; do not invent missing
  PCs, counts or resolution reasons. Pinned ETMv4 can discard uncommitted P0 elements at EOT without reporting their
  count or identity. Its generic `EO_TRACE` therefore does not certify complete reconstruction. [O25], [O17]
- Keep an abort-completion path independent of decoder EOT. After a fatal error, stop feeding the decoder and finalize
  already confirmed records under normal output selection before the global abort marker. Do not call EOT, reset or commit
  on the failed decoder to recover buffered output. Discard provisional results rather than turn them into PC rows.
- Bound memory independently of input length. Spill retained records to an owned temporary spool when its explicit
  memory limit is reached, and stream expansion/output without accumulating every PC in memory.
- Spool creation, write, flush, read and close failures are Errors. Replay only the reliable confirmed prefix per source;
  do not skip unreadable segments or promise recovery of an inaccessible spool. Apply the CSV failure policy above.
  Close and remove temporary spools after normal completion or abort; report cleanup failures.
  Preserve the primary failure while continuing cleanup and replay of other sources. Secondary close failures carry
  their source identity; a diagnostic-writer failure must not replace the primary cause or interrupt remaining cleanup.

### 3.3 Cortex-M exception normalization

Normalize exception metadata to architectural vector numbers. Only `type=exception` uses the vector number
in `index`. For ETM, reserve `index` for I-Sync reasons and event numbers. Keep normalized vector numbers
and raw exception kinds internal as defined for [generic ETM records](#generic-etm-records).
Reset is vector 1. An exception-return or tail-chain marker alone cannot identify the destination exception.
Read the structured raw fields that OpenCSD passes to `exception_number`. [O25], [O31]

| Protocol | Raw code | Architectural number |
| --- | --- | --- |
| ETMv3 | `0x01..0x07` | `raw + 16` (IRQ1..7). |
| ETMv3 | `0x08` | 16 (IRQ0). |
| ETMv3 | `0x09`, `0x0a`, `0x0d` | 6 (UsageFault), 2 (NMI), 4 (MemManage). |
| ETMv3 | `0x0b`, `0x0c`, `0x0e`, `0x0f` | Unchanged. |
| ETMv3 | `0x11`, `0x13`, `0x15` | 1 (reset), 3 (HardFault), 5 (BusFault). |
| ETMv3 | `0x18..0x1ff` | Unchanged (IRQ8..495). |
| ETMv4 M | `0x01..0x06`, `0x0b`, `0x0c`, `0x0e`, `0x0f` | Unchanged. |
| ETMv4 M | `0x10..0x17` | Unchanged (IRQ0..7). |
| ETMv4 M | `0x208..0x3ef` | `raw - 0x1f0` (IRQ8..495). |
| ETMv4 M | `0x18`, `0x19`, `0x1a` | Empty: debug halt, lazy FP push, lockup. |

ETMv3 code zero means no exception. Other reserved/implementation-defined codes remain unnormalized;
SecureFault is outside M4/M7. Preserve raw code and event kind internally. Sources: IHI0014Q Table 7-11, pp. 319–320;
IHI0064H.a Table 6-13, pp. 268–269; DDI0403E.e pp. 517, 525. [A11], [A10], [A12]

## 4. Instruction execution classification

- Verify range instruction count, exclusive end and final size against code bytes. M4/M7 use mixed-width Thumb;
  neither PC bit zero nor range byte length establishes instruction count.
- If a complete range contradicts the image, report an Error. Withhold its PCs, retain earlier confirmed
  instructions and apply the [abort rules](#eot-abort-and-buffering). Unmapped code follows the image-gap policy.
- In `pc` mode encode condition and branch outcomes in `value` using `0x00`, `0x01`, `0x03` or `0xFF`.
  Put the instruction encoding in `opcode`. Report cancellation or interruption separately where observed.
- Track IT state: ordinary taken branches leave an IT block; Armv7-M exception entry starts with ITSTATE=0.
  Exception return restores unknown IT state until evidence establishes it. Repeated unchanged context preserves state.
  Debug halt, lazy FP push and lockup are not handler-entry indications and do not by themselves clear IT state.
- Omitted Context-ID/VMID fields retain knowledge, including unknown. Gaps/unexplained context changes invalidate IT state.
- ETMv3 E/N normally reports passed/failed predicates; apply instruction-specific exceptions such as CBZ/CBNZ first.
  Use resolved endpoints after cancellation. ETMv4 interpretation also depends on enabled features. [A11], [A10]
- Use OpenCSD range flags internally for validation and classification. They describe only the final instruction.
  An N atom can indicate an untaken branch. The execution flag alone cannot establish an IT predicate for a
  non-branch instruction. [O3], [A12]
- Use structured context and protocol fields directly. Never parse diagnostic or display strings.

Derive the taken-branch bit from the confirmed instruction and trace outcome. A taken branch uses `0x03`.
CBZ/CBNZ N outcomes use `0x01` because the comparison executes. A failed conditional-branch predicate,
including a failed branch predicate in a known IT block, uses `0x00`. The IT instruction establishes the
following block. Use `0xFF` when the profile, ISA, IT state or trace evidence cannot establish execution.
Do not infer missing predicate results from later register snapshots. Never emit reserved `0x02`.
The [reference results](#62-production-qualification) include independent checks of the taken-branch bit.

## 5. OpenCSD restrictions and qualification risks

These [issue reproductions](opencsd-issues.md) apply to the pinned decoder and its local patches.

| Area | Pinned-version result / consequence |
| --- | --- |
| Thumb instruction at image end | Four-byte fetch rejects complete Thumb-16; corrected by the local Thumb-fetch patch. |
| Memory-access cache | Can suppress valid short reads; disabled for the owned image provider. |
| ETMv3 cancellation | Local state patch corrects the packed-atom pending guard and cancellation queue state. |
| ETMv3 pending output at EOT | Local state patch withholds pending ranges/ERET and exposes structured EOT counts. |
| ETMv3 IRQ8 field | `cm_irq_n` is 24 instead of 8; normalize from the raw exception code. |
| ETMv3 truncated branch at EOT | State patch emits `ETM3_PKT_INCOMPLETE_EOT` with original bytes and no stale fields. |
| ETMv3 exception metadata | Generic `EXCEPTION` omits the raw Cancel bit; preserve it through packet monitoring. |
| ETMv4 unresolved EOT state | Uncommitted P0 may be discarded without a count/identity; EOT is not completeness proof. |
| ETMv4 reset address | Generic return-address flag does not establish architectural validity for reset. |
| ETMv4 conditional non-branch trace | Parser recognizes it; full decoder rejects configuration with `HW_CFG_UNSUPP`. |
| Armv8.1-M branch-forward | Not qualified here; fixtures do not establish complete support. |
| Cortex-M23 / ETMv3 | Decoder checks `ARCH_V7`, core map selects `ARCH_V8`; qualification required. |

The [patch specification](opencsd-patches.md#required-decoder-behavior) records the seven changes,
their regression tests and the pinned upstream revision. The hardware M4 trace contains no cancellation packet.
Use [synthetic continuations](#decoder-and-capture-regressions) to test both outcomes of its pending final range.
Additional cores, dynamic mappings, security states and protocol revisions require separate qualification.
Recognizing packets alone does not qualify instruction reconstruction. [O1], [O8], [O13], [O25], [O28]

## 6. Evidence and acceptance criteria

### Implementation map

| Component | Responsibility |
| --- | --- |
| [CLI](../src/cli/CliParser.cpp) | Validate the CSV mode and public filters. |
| [Run metadata](../src/tracerun/CtraceRunMeta.cpp) | Bind sources, classify event-only capture and resolve loopback selectors. |
| [File job](../src/control/FileDecodeJob.cpp) | Plan active decoders and load images before starting outputs. |
| [Formatted session](../src/decode/OpenCsdFormattedItmSession.cpp) | Keep one deformatter and disable excluded ETM IDs. |
| [Decoder](../src/decode/EtmTraceDecoder.cpp) | Merge confirmed elements and packets, including timing and trigger requests. |
| [CSV mapper][C11] | Format ten columns and limit ETM notes to diagnostics and trigger attribution. |

### 6.1 Reference evidence

Reference artifacts are maintained in the separate `TraceBufferExamples` workspace and are not included in this repository.
Locations below are relative to its `ReferenceTraces/` directory; original RAW, images and JSON metadata remain archived.

| Reference location | Evidence | Remaining limit |
| --- | --- | --- |
| `STM32H7B3I-DK-ETMv4/README.md` | M7, 4-KiB ETF, ATB `0x12`; matched PCs/DISCARD. | One static source. |
| `STM32H747I-DISCO-CM4-ETMv3/README.md` | M4, 4-KiB ETF, ATB `0x22`; matched PCs/EOT. | No hardware cancellation. |
| `OpenCSD-ETMv3-Cancellation/README.md` | Synthetic packed/split atom comparison. | Host reproduction. |
| `OpenCSD-ETMv3-PacketFields/README.md` | IRQ8 field and truncated-branch cases. | Host reproduction. |

- Hardware bundles contain matching RAW, images, decoder metadata and validation reports; both capture windows wrap.
- M7 PC evidence: `validation/pc-expansion/README.md`; hardware/project configuration: each board's `TRACE_SETUP.md`.
- Shared host helpers: `STM32H7B3I-DK/tools/`. They establish the historical comparison data.
- Patched host callbacks reproduced both sources at chunk sizes of 16 and 65,536 bytes with the M4 unresolved-tail
  correction applied. Product CLI runs additionally validate the AXF reader.

#### Prepared ctrace reference inputs

Preserve the original RAW, AXF/BIN, JSON metadata and archived exports in the external reference workspace.
Checked-in [replay metadata and copy instructions](examples/README.md) create isolated directories with
byte-identical RAW/AXF copies and the implemented metadata contract.

| Reference input | Target core / type | Stream | Target image entry |
| --- | --- | --- | --- |
| M7 | `core: CM7`, `type: etmv4` | `0x12` | `{file: InstructionTrace.axf, type: elf}` |
| M4 | `core: CM4`, `type: etmv3` | `0x22` | `{file: InstructionTrace.axf, type: elf, pname: CM4}` |

For M7, omit `pname` and use `ref: instructions`. For M4, use `ref: CM4/instructions` and include `pname: CM4`
in the setup, image, capabilities, references and any nonempty disable group. The M4 system has multiple processors
even though the capture contains only one stream.
Both examples use continuous `instructions:`, the TB format default and an empty `ctrace-disable`.
Full active writes establish the required RW decoder values. Populate
capabilities from archived identification values and prefixed RW `regs` from the actual capture setup.
The JSON metadata records the captured register values. Preserve M7 `TRCCONFIGR=1`;
enabling return-stack compression in metadata cannot retroactively change the captured protocol. Use only the matching
`InstructionTrace.axf`; M4 `Boot_CM7.axf` is bootstrap code for another processor.

The [replay guide](examples/README.md#replay) provides commands for both modes.
For target acceptance, run each mode on its own copy of the prepared directory. Discovery is nonrecursive. [C18]

| Invocation on a prepared directory | Expected result |
| --- | --- |
| `ctrace <dir> --csv --channel TB` | `capture.TB.csv` in `pc` mode. |
| `ctrace <dir> --csv --channel TB --instructions pc` | Identical to the default CSV. |
| `ctrace <dir> --csv --channel TB --instructions packets` | `capture.TB.csv` with packet and status rows. |

Fixture SHA-256 checks establish test provenance.
Also qualify multi-processor routing with explicit names and different code bytes mapped at the same address.

#### Expected results for the two RAW files

Both RAW files contain 4,096 bytes in memory-aligned frames with an initial unsynchronized prefix and later
usable synchronization. With the matching AXF, expect no image gaps, invalid or incomplete packets, or global abort.
Both references must exit zero in `pc` and `packets`. In `pc` mode, compare the confirmed instruction positions
and status below. In `packets` mode, check the observed packet sequence and parser status independently.

| Reference | Required instruction result | Required completion |
| --- | --- | --- |
| M7 | 3,809 positions from 1,076 ranges; exact instruction sequence. | Terminal discontinuity, nonfailing Info. |
| M4 | 7,933 confirmed positions; exact instruction sequence. | One unresolved terminal range, nonfailing Info. |

- Verify the M7 PC, opcode, width and execution code sequence in `pc`. Its packet tail is DebugHalt, COMMIT, DISCARD.
  Instruction output retains the DebugHalt event, the discontinuity with its discard reason and the end-of-trace
  record. Expect one discontinuity CLI Info. The CSV uses `NO_SYNC` and `EO_TRACE`.
- M7 classification must retain the semantic groups: 3,531 executed, 145 condition-failed and 133 unknown positions.
  Verify 2,790 executed positions without a taken branch and 741 taken branches.
  The unknown reasons are one unavailable initial IT state and 132 untraced IT predicates. Check the absence of generic
  `TRACE_ON`: successful synchronization must not depend on that element being present.
- M4's historical export has 7,934 single-instruction ranges. Exclude only its final range occurrence
  `[0x08100e34, 0x08100e36)` at decoder position 4,071 (`sequence=8095` in `capture.decoded.csv`), not all matching PCs.
  Preserve earlier confirmed output from the same packet origin. The end-of-trace record in `pc` mode carries
  the note `Incomplete reconstruction at end of trace`. Internally, one range awaits cancellation lookahead.
  The final complete P-header `88` (EE) remains in packet output without pending-range annotations.
  Neither the packet nor the unresolved reconstruction warrants an incomplete-packet status.
- Independent M4 comparison reconstructs expected opcodes from the archived BIN and range boundaries. It confirms
  7,418 executed and 515 condition-failed positions. All 499 CBZ/CBNZ comparisons execute; the 238 N outcomes require
  `0x01`, not `0x00`. The remaining 261 comparisons take their branch.
- Verify the name, stream and order of all 2,653 M4 and 1,267 M7 ETM packet and parser-status rows.
  These totals include 27 M4 and 262 M7 initial unsynchronized records.
  Check the [packet inventory](#b2-packet-inventory) and empty packet notes. Count physical packets separately
  from CSV rows, especially when an event packet carries multiple event bits. Validate raw bytes, sizes and
  exception normalization at the decoder boundary.
- Confirm [AXF/BIN parity](#code-image-provider). M7's existing LLVM validation checks BIN bytes and
  instruction boundaries within decoder-provided ranges; it does not validate AXF import or independently prove
  trace control flow/predication. Neither reference qualifies general ELF/HEX layouts or multiple sources by itself.
- Product `CodeImageProvider` import was compared against every corresponding archived BIN byte in its executable
  regions, not just visited PCs: M4 11,324 bytes and M7 45,772 bytes, one merged region each, with no differences.
  Output and reference SHA-256 values were retained with the local comparison report; original bundles were unchanged.

### 6.2 Production qualification

**Replayed on 2026-12-16.** Both macOS arm64 Debug and Release passed all seven ctrace test groups.
Each build passed 794 unit tests and 63 integration tests. Six platform-specific unit tests were skipped.
The [replay check](examples/README.md#validation) verified both modes and default PC output on isolated
copies of the [prepared inputs](#prepared-ctrace-reference-inputs) for each build.
Each CSV contains two formatter annotations with `type=info`. The following counts exclude the header.

| Source | PC mode rows | Of which instructions | Packet mode rows | Of which ETM packets and status |
| --- | ---: | ---: | ---: | ---: |
| M4 | 8,128 | 7,933 | 2,655 | 2,653 |
| M7 | 4,225 | 3,809 | 1,269 | 1,267 |

The M4 PC output includes three I-Sync selectors. Comparison against archived ranges, M7 instruction
records and BIN bytes verified every PC, opcode and execution code, including at range boundaries. The packet
comparison matched name, stream and order for every packet and parser status. The only ETM notes in these
captures mark incomplete M4 reconstruction and the M7 discard in `pc` mode.

| Source | Failed `0x00` | Executed `0x01` | Taken `0x03` | Unknown `0xFF` |
| --- | ---: | ---: | ---: | ---: |
| M4 | 515 | 5,896 | 1,522 | 0 |
| M7 | 145 | 2,790 | 741 | 133 |

Buffered and forced two-pass expansion produced identical CSV, diagnostics and exit status. Seven alternating
macOS arm64 Debug replays per variant gave median times of 300.0 vs 286.2 ms for M4 and 103.0 vs 101.2 ms
for M7 (buffered vs two-pass). The [image read counts](#buffered-instruction-expansion) halved on both
captures. These timings do not establish a general speedup.

Synthetic tests cover the following metadata behavior.

| Area | Verified behavior |
| --- | --- |
| YAML shapes | Capabilities, register values/masks, flat images, producer identity and symbol-file provenance. |
| Selectors | Protocol packet names, scalar/list forms and condition-specific packet/index combinations. |
| Decoder configuration | Required RO values, core/protocol checks, ordered masked writes and Trace-ID conflicts. |
| Processor binding | Unnamed single processor, explicit multi-processor names, image isolation and route collisions. |
| Setup identities | Retain active processor identities even when their setup fields are otherwise unconsumed. |
| Reference aggregation | One decoder for compatible refs, DWT conditions with and without a match stream. |
| Trace halt metadata | Configure an ETM source without instruction setup; include trigger-reference writes. |
| Images | Relative paths, mixed ELF/HEX imports, matching overlaps and conflicting bytes. |

A mixed-input CLI regression retains ITM events around an incomplete ETM packet with no image.
Selecting the ETM stream in packet mode detects the incomplete packet. The tests also cover event-only
synchronization, source-local timing, ambiguous halt references and streamless trigger filtering.

### 6.3 Interface and decoder acceptance

Check the target interface separately from preservation of decoder behavior. Use both profiles, vary input
chunk boundaries, and compare records, source order, diagnostics and exit status. Confirm that filters preserve
the required decoder context and that validation without output switches creates no files.

| Interface scenario | Required evidence |
| --- | --- |
| Default and explicit `pc` | Identical CSV. Reject explicit `--instructions` without `--csv` or `--all`. |
| Mode validation | Accept only `pc` and `packets`. Reject `--instructions ranges` and other invalid values. |
| Missing image for PC reconstruction | Error in `pc` mode. No automatic packet output. |
| Invalid image for PC reconstruction | Error in `pc` mode. `packets` never opens it. |
| CSV name and schema | No mode suffix. Exact ten-column header for ETM, ITM/DWT and mixed inputs. |
| Filters | Check repeated types, streams and channels, plus the selected solution set. |
| ITM-only conversion of mixed RAW | No ETM decoder or image access. Preserve ITM events around bad ETM data. |
| Missing code image and incomplete ETM packet | ITM-only output exits 0. Selecting ETM detects each fault separately. |
| Excluded ETM stream | No warning or skip row for its ID. Still report a genuinely unknown ID. |
| [Diagnostic filters](#diagnostic-only-selection) | Test `error`, `overflow` and both together with stream selection. |
| Missing image with diagnostic filters | Fail PC reconstruction. Skip images for `packets` and event-only sources. |
| Reconstruction error with `--type overflow` | In `pc`, keep CLI error and nonzero exit. Hide the source error row. |
| Global timestamps only | Mixed ITM/ETM without images. Test unfiltered streams and each stream separately. |
| ITM timestamp | Preserve existing output, including an empty stream on unformatted input. |
| ETM timestamp | Both modes keep the packet and add one `global_ts` with matching stream and decimal global ticks. |
| Partial update | Test known and missing upper bits, recovery after loss of sync and image gaps. |
| Duplicate callbacks | Count one timestamp per occurrence. Preserve equal values on the same or different streams. |
| Timestamp with local cycles | Separate `CYCLE_COUNT` in `pc`. Keep the embedded delta internal in `packets`. |
| No matching source | Keep the CSV header and ordinary annotations. No ETM image access. |
| Validation without output | Check every configured source of the selected input, even with `--type itm`. |
| Instructions | Only `type`, `stream`, `value`, `pc` and `opcode` are populated. Check all ten columns. |
| Execution encoding | Verify `opcode` width and halfword order, `0x00/01/03/FF` and absence of reserved `0x02`. |
| Mixed Thumb widths | Check individual PCs and opcodes after expansion. No additional row for the OpenCSD range. |
| Instruction timing | Empty `cycles` on all instructions, including block ends and single-instruction blocks. |
| Local cycles | One `CYCLE_COUNT` per delta in `pc`, including attached counts. Keep wire names in `packets`. |
| Cycle continuity | Check independent sources, unknown start and loss of continuity. Keep valid deltas. |
| Packet decoding | Verify packet names, selectors, values, status and empty routine notes without an image. |
| Protocol selectors | Check published packet names, I-Sync reasons and event numbers. |
| Parser status | In both modes, compare `packet` with OpenCSD `packetTypeName` for the source protocol and status. |
| Generic ETM events | Check source type, stream and [packet names](#generic-etm-records) in `pc` only. |
| Trace restart | A matching `I_TRACE_ON` and `TRACE_ON` produce one `I_TRACE_ON` row. |
| ETMv4 `I_EVENT` mask `0x04` | One row with index 2 in each mode. Empty value in `pc`, `0x04` in `packets`. |
| ETMv4 `I_EVENT` mask `0x05` | `pc` uses indices 0 then 2. `packets` gives one row with empty index and value `0x05`. |
| `I_EVENT` during image-gap fallback | Keep one packet with its mask and at most one matching trigger request. |
| `I_EVENT` loopback | Pass index 0 for event 0. Omit the selector for a packet with multiple events. |
| Timing packet loopback | Distinguish `timestamps` and `timesync` on one stream. Check scalar and list selectors. |
| Start/stop/halt loopback | Match all applicable references. Avoid duplicate records in both modes. |
| Event-only source, image absent or unreadable | No image access in `pc`, `packets` or validation without output. |
| Event-only ETMv3 | `A_SYNC`, `TRIGGER`, EOF without an address. Keep the event and exit 0. |
| Event-only ETMv4 | `I_ASYNC`, `I_TRACE_INFO`, `I_EVENT`, EOF without address or context. Check both modes. Exit 0. |
| Event-only EOF | Empty source succeeds. Missing sync with payload or a truncated packet fails. Keep valid events. |
| Mixed ETM sources | Only the instruction source needs an image in `pc`, even if its start condition never fires. |
| ETM trigger request | Keep ETMv3 `TRIGGER` or ETMv4 event 0. Add one trigger with origin for a `tracehalt` match. |
| Ambiguous condition | Two matching refs yield one request with no unique `ref`. Preserve both candidates. |
| No matching ETM selector | No request for another stream, processor, event bit or a configuration without data. |
| Sink configuration or RAW end | No trigger row from either. A matching ETM packet adds only its request row. |
| `--type=trigger` | Same as `--type trigger`. Decode matching packets without images. Emit only trigger rows. |
| Trigger fields | Keep stream, packet and index empty. Exclude all trigger rows with any `--stream`, including `0`. |
| Type combinations | Include triggers by default and when selected. Test repeated, combined and unrelated types. |
| Overlapping callbacks | One request for event 0 in mask `0x05` across packet and generic callbacks. |
| CTF scope | No ETM or trigger records. With selected ETM and `--all`, keep valid CSV and return a failing status. |

#### Decoder and capture regressions

| Scenario | Required evidence |
| --- | --- |
| `ctrace-caps` and core/protocol binding | Correct RO/RW mapping; reject unknown or incompatible combinations. |
| RW baseline and masked writes | Same effective setup as capture; unknown required bits remain errors. |
| Single-/multi-processor metadata | Omitted versus explicit names; unambiguous capability/image/reference binding. |
| Flat image inventory | Per-file type/path, mixed-format merging and conflicting-byte rejection. |
| Several refs per ETM stream | One decoder, all start/stop/halt/timing writes, independent loopback identities. |
| Capture base/timing presets | Return-stack on for new ETMv4 captures; conditional trace off; distinct clock domains. |
| Prepared M4/M7 AXF inputs | Section 6.1 semantic sequences, completion and AXF/BIN parity. |
| [Buffered expansion](#buffered-instruction-expansion) | Test 1, 15, 16, 17 and larger counts with Thumb-16/32. |
| Late gap or invalid final width | No PCs from the affected range on either path. Preserve earlier confirmed output. |
| Consecutive short and long ranges | Preserve IT state. No stale opcodes across ranges or sources. |
| ETMv3 tail and resolving/canceling continuations | Only confirmed results; faithful packets. |
| Terminal M7 DISCARD | Prefix retained, nonfailing Info; no missing-sync error or abort. |
| Valid prefix, image gap, then reconstruction | One warning, decoded packets for the gap, then instruction rows. |
| One packet covers confirmed instructions and a gap | Confirmed PCs first, then the packet with a gap warning. |
| Two gaps within one input and stream | One CLI warning and one short CSV note at the start of each gap. |
| Image gap on one of two ETM streams | Only the affected stream switches to decoded packets during the gap. |
| Packed/split atoms, cancellation and a later abort | Packing-invariant confirmed PCs; no canceled or speculative PC. |
| Normal EOT, including a parsed but unresolved trace | Confirmed results only; no invented resolution/counts. |
| Truncated packet and malformed formatter tail | Bytes/status retained; no stale fields; Error and safe output. |
| Fatal failure after a confirmed prefix | Buffered prefix retained without decoder EOT; exactly one global abort row. |
| Two sources in one formatted RAW, local failure/recovery | Other source unchanged; source state and images isolated. |
| Initial unsynchronized bytes, never-synchronized source, empty source | Distinct Info/Error/no-error outcomes. |
| Synchronization loss followed by recovery | Earlier failing impact retained; confirmed prefix preserved. |
| Each recovery error family | Real packet, commit, return-stack and range-limit failures; full sync before new PCs. |
| Isolated incomplete ETM packet at EOF | Healthy ETM/ITM completion retained; CLI failure without a global abort row. |
| Recoverable plus fatal/unsupported/non-isolatable EOT errors | Fatal cause wins; recovery never hides failure. |
| Recovery during DATA and root FLUSH | Consumed bytes never repeated; other-source suffix retained; bounded progress. |
| Input larger than the buffer limit | Bounded peak memory; spooled and in-memory output byte-identical. |
| Injected spool and CSV I/O failures | Error exit; trustworthy partial CSV or removal; temporary resources cleaned up. |

Compare buffered expansion with the existing two-pass implementation using the same CSV schema and inputs.
Require byte-identical CSV, diagnostics and exit status. Count image reads separately from elapsed time.
For a valid range of N instructions, expect N reads up to 16 and 2N above 16. Measure end-to-end replay time
on both captures in the same build configuration. Fewer image reads alone do not establish a speedup.

Exercise spool creation, partial writes, flush, read, close and corrupt record lengths. Check CSV write, abort-marker
and close failures. An unreadable middle segment must terminate the reliable prefix for that source. Keep the primary
failure and source identity if cleanup or diagnostic output also fails. Repeat fatal aborts with type and stream filters.
Only the single input-wide abort marker bypasses event filtering among error rows.

Exercise pending ETMv3 ranges and exception returns alongside confirmed output buffered until EOT. Use separate
synthetic continuations of the M4 terminal EE packet. A noncanceling continuation confirms the tail and a canceling
exception removes it. Compare packed and split atoms across chunk sizes. Keep the archived capture unchanged.

## Appendix A. Trace representations

| Representation | Meaning |
| --- | --- |
| Architectural elements | ETMv4 P0: atoms, exceptions, Q, M-profile returns; other elements: state/resolution. |
| Protocol packets | Encodings of elements, potentially several per packet; Appendix B. |
| OpenCSD generic elements | Internal instruction ranges and [decoder events](#generic-etm-records). |
| [Instruction rows](#instruction-records) | One row per confirmed position in a validated range, with `packet` empty. |

See IHI0064H.a Figure 2-3, p. 34 for ETMv4 element groups. [A10]
Packet, range and instruction counts can all differ. A packet name alone cannot establish execution.

## Appendix B. CSV types and packet names

### B.1 Trace types

| Family or output | Target CSV `type` | Scope |
| --- | --- | --- |
| ITM / DWT | `itm`, `dwt` | Existing software/data trace. |
| Profiling and PMU | `event`, `pmu` | Existing categories; do not reuse for ETM event packets. |
| Exceptions / samples | `exception`, `pcsample` | Existing category meanings. |
| Global timestamp | `global_ts` | [ITM and ETM](#global-timestamps), preserving the originating stream. |
| Errors | `overflow`, `error` | Existing categories. |
| ETMv3 / ETMv4 | `etmv3`, `etmv4` | Lowercase protocol types in both YAML and CSV. |
| Trigger | `trigger` | Matched ETM request only. Empty stream column and short source attribution in `note`. |

The local skipped-byte annotation `info` is outside the published type list and cannot be selected via `--type`.
It bypasses type and stream filters for every selection.
The YAML diagnostic field `info` does not select a CSV type.
The published selectors exclude PTM, ETE and STM. Minor ETM revisions belong in capabilities and share a type.
DWT records still travel through an ITM decoder. Recognizing a packet in the parser does not establish
full-decoder support for another core, revision or feature. [O1], [O6], [toolbox-etm]

### B.2 Packet inventory

The [five explicit selectors](#packet-and-event-mapping) are a subset of the protocol inventory.
For all other wire packets, the specification refers to OpenCSD `packetTypeName`. The following tables use
the pinned version. Map enums directly and preserve the `I_` prefix on ETMv4 instruction-stream packets.
`EtmRecordMapper` mirrors these names because OpenCSD keeps the naming methods private. [O32], [O33]

| Role | ETMv3 | ETMv4 |
| --- | --- | --- |
| Alignment synchronization | `A_SYNC` | `I_ASYNC` |
| Timestamp | `TIMESTAMP` | `I_TIMESTAMP` |
| Cycle count | `CYCLE_COUNT` where supported | `I_CCNT_F1`, `I_CCNT_F2`, `I_CCNT_F3` |
| Padding | `IGNORE` | `I_IGNORE` (ETMv4.3+). |
| Context | `I_SYNC`, `CONTEXT_ID`, `VMID` | `I_CTXT` and address-with-context packets. |
| Atoms | `P_HDR` | `I_ATOM_F1`–`I_ATOM_F6`. |
| Trace restart | `I_SYNC`, `I_SYNC_CYCLE` reason field. | `I_TRACE_ON`. |
| Inline trigger indication | `TRIGGER` | `I_EVENT`, event zero for trace halt. |

Shared roles do not imply shared encodings or capabilities. In particular ETMv3 has no standalone trace-on/overflow
packet; those are I-Sync reasons. Trace halt's inline ETM packet is separate from the streamless `trigger` output type.

#### ETMv3 instruction-trace packet classes

| Packet name | Meaning |
| --- | --- |
| `BRANCH_ADDRESS` | Branch address and any transmitted exception metadata. |
| `I_SYNC`, `I_SYNC_CYCLE` | Synchronization, with reason in CSV `index`; latter includes cycle count. |
| `P_HDR` | Atoms. The decoder retains the P-header format internally. |
| `CYCLE_COUNT` | Cycle-count packet where supported/configured. |
| `TRIGGER` | Inline trigger; its stream identifies the source. |
| `CONTEXT_ID`, `VMID` | Context updates; VMID depends on ETMv3.5 support. |
| `EXCEPTION_EXIT` | Exception-return indication. |

The reader also recognizes `STORE_FAIL`, `OOO_DATA`, `OOO_ADDR_PLC`, `NORM_DATA`, `DATA_SUPPRESSED`,
`VAL_NOT_TRACED` and the `EXCEPTION_ENTRY` data marker. Recognizing their names does not qualify ETM data
trace for M4. Preserve raw exception codes and cancellation fields internally. [O12], [O14]

#### ETMv4 instruction-stream packet classes

| Packet name(s) | Meaning / restriction |
| --- | --- |
| `I_TRACE_INFO`, `I_TRACE_ON` | Stream state / trace restart. |
| `I_DISCARD`, `I_OVERFLOW` | Speculative-state discard / overflow. |
| `I_EXCEPT`, `I_EXCEPT_RTN` | Exception / exception-return information. |
| `I_CCNT_F1`, `I_CCNT_F2`, `I_CCNT_F3` | Cycle-count formats. |
| `I_COMMIT`, `I_MISPREDICT` | Speculation resolution. |
| `I_CANCEL_F1`, `I_CANCEL_F1_MISPRED`, `I_CANCEL_F2`, `I_CANCEL_F3` | Cancellation formats. |
| `I_COND_I_F1`–`I_COND_I_F3`, `I_COND_RES_F1`–`I_COND_RES_F4`, `I_COND_FLUSH` | Not full-decoder-qualified here. |
| `I_EVENT` | See [event mapping](#packet-and-event-mapping) for each mode and packet fallback. |
| `I_CTXT` | Processor context and valid Context-ID/VMID fields. |
| `I_ADDR_CTXT_L_32IS0`, `I_ADDR_CTXT_L_32IS1` | 32-bit long address with context. |
| `I_ADDR_CTXT_L_64IS0`, `I_ADDR_CTXT_L_64IS1` | 64-bit long address with context. |
| `I_ADDR_MATCH` | Address selected from retained state. |
| `I_ADDR_S_IS0`, `I_ADDR_S_IS1` | Short address. |
| `I_ADDR_L_32IS0`, `I_ADDR_L_32IS1`, `I_ADDR_L_64IS0`, `I_ADDR_L_64IS1` | Long address variants. |
| `I_Q` | Q packet; additional decoding qualification required. |
| `I_ATOM_F1`–`I_ATOM_F6` | Atom packet formats. |
| `I_TS_MARKER` | ETMv4.6+ timestamp marker where implemented. |
| `I_FUNC_RET` | Additional core/revision qualification required. |
| `I_NUM_DS_MKR`, `I_UNNUM_DS_MKR` | Data-synchronization markers; outside the initial instruction-only profile. |

`IS0`/`IS1` meanings depend on processor state. Architecture-level branch-future/resynchronization features are not
qualified by this inventory; the pinned packet processor does not implement those ETMv4.5 packet classes. ETE-only
source-address, transaction, instrumentation and PE-reset entries remain outside scope. [O1], [O10], [O28], [A10]

### B.3 Parser status and generic records

The local [`CYCLE_COUNT` record](#etm-cycle-counts) represents decoded CPU-cycle deltas in `pc` mode for
both protocols. Its name also occurs in the ETMv3 packet inventory.

Apply the [packet naming rule][toolbox-packets] to parser status in both `pc` and `packets` modes.
Write the exact OpenCSD `packetTypeName` for the source protocol and status enum to CSV `packet`.
Preserve spelling, prefixes and punctuation, including the trailing period in ETMv3 `INCOMPLETE_EOT.`
in OpenCSD 1.9.0. Retain source bytes internally and avoid copying stale payload fields.

| Status | ETMv3 CSV `packet` | ETMv4 CSV `packet` |
| --- | --- | --- |
| `notsync` | `NOTSYNC` | `I_NOT_SYNC` |
| `incomplete_eot` | `INCOMPLETE_EOT.` | `I_INCOMPLETE_EOT` |
| `bad_sequence` | `BAD_SEQUENCE` | `I_BAD_SEQUENCE` |
| `bad_tracemode` | `BAD_TRACEMODE` | `I_BAD_TRACEMODE` |
| `reserved` | `I_RESERVED` (fallback) | `I_RESERVED` |
| `reserved_cfg` | Unavailable. | `I_RESERVED_CFG` |

Keep `NOTSYNC` and `I_NOT_SYNC` distinct from the [generic decoder event](#generic-etm-records) `NO_SYNC`.
`NOERROR` and `I_NO_ERR_TYPE` are sentinels.
`BRANCH_OR_BYPASS_EOT` and `I_EXTENSION` are internal dispatch states. [O32], [O33]

See [diagnostics and completion](#diagnostics-and-completion) for severity and
[end-of-trace handling](#eot-abort-and-buffering) for confirmation and terminal state.

## Appendix C. Capture and Toolbox reference

These settings explain how the run metadata describes a capture. ctrace consumes that metadata offline.
Trace configuration, hardware access and generation of the run file belong to the capture tools.

### Toolbox alignment

The [reviewed Toolbox revision][toolbox-etm] defines the shared fields and selectors. The following distinctions
matter when comparing the local contract with the published text.

| Topic | Local decision |
| --- | --- |
| [Output modes][toolbox-modes] | Accept only `pc` and `packets`. OpenCSD ranges stay internal. |
| [Image requirements][toolbox-images] | Check only selected PC reconstruction. Show packets during image gaps. |
| [Trigger origin][toolbox-sink-id] | Export matched ETM requests only. Sink observations need a separate specification. |
| [CSV][toolbox-csv] | Leave `packet` empty for instructions. Keep global ticks separate from CPU-cycle deltas. |
| [Loopback][toolbox-loopback] | Use wire selectors. [F6](cmsis-toolbox-etm-loopback.md) proposes derived selectors. |

Image-gap fallback needs Toolbox documentation. F6 concerns navigation from the CSV to capture settings.
Decoding and exporting the records do not depend on adoption of that proposal.

#### Open YAML bindings and inconsistent examples

- **F5 · Published examples.** The [references section][toolbox-refs] uses `instruction:start#0`.
  The [start/stop example][toolbox-start] uses
  `instructions:start#0` and `instructions:stop#0`. Use the plural `instructions` setup key.
  In an M4 reader check without the required packet and index, only the plural form triggered start validation.
  The singular form passed as a generic reference and cannot reliably identify the start condition.
- The [capture example][toolbox-setup] uses `created-by` where its field table specifies `generated-by`.
- The [generic example][toolbox-examples] shows `ctrace-setup` as a mapping and omits `pname` on some multi-core
  references. The reader rejected both this example and an otherwise valid M7 replay with the same mapping.
  Follow the [run-file tables][toolbox-run] and copy the setup list with explicit processor names on multi-core targets.
- The [decoder configuration](#31-source-configuration) requires specific ID registers. The published
  `ctrace-caps.regs` list gives examples. Use the local register requirements for each supported profile.
- **F2 · Trace ID.** The [run-file table][toolbox-run] lists `stream` as optional across reference types.
  Locally, every active ETM reference requires `stream`, including trace halt. After clearing the Trace ID,
  the producer must restore the [matching ID](#31-source-configuration) in the active setup.

### `pyTS` Utility

The [producer][toolbox-pyts] supplies disable writes, capabilities, image paths, active references and
[diagnostics][toolbox-questions]. ctrace consumes the resolved metadata. The following checks explain
why the offline tests use prepared run files.

| Check | Result at the reviewed revision |
| --- | --- |
| [pyTS 1.1.0][pyts-generator], 2026-12-14 | M4 and M7 instruction, start/stop and trace-halt runs returned exit 2. |
| Standalone `timesync.ETM: "on"` | Exit 0. The setting was copied, but no ETM writes were emitted. |
| [pyTS encoder table][pyts-main], 2026-12-16 | Instruction trace and trace-halt generation were absent. |
| [Input schema][schema-input] | Allows instruction, start, stop and halt settings. Lacks `timesync.ETM`. |
| [Run schema][schema-run] | Lacks `ctrace-caps`, `ctrace-images`, `packet` and types `etmv3`, `etmv4` and `trigger`. |

Track [instruction trace][pyts-etm] and [trace halt][pyts-halt] separately. When generated inputs are available,
validate single- and multi-processor bindings, scalar and list selectors and the
[corrected examples](#open-yaml-bindings-and-inconsistent-examples) against the reader.

### Capture settings in `*.ctrace.yml`

The `ctrace` root requires `setup[]` and allows `generated-by`. Each setup applies to one processor.
Use `pname` for multi-processor targets. A `disable:` key skips that entry. It differs from `ctrace-disable`,
which programs a baseline before applying active references.

Under the [instruction settings][toolbox-capture], an empty `instructions:` requests continuous trace through a
trace buffer. Support depends on the processor and system. MTB and ETM data trace are outside the first ETM release.

The same [condition fields][toolbox-conditions] apply to `instructions.start[]`, `instructions.stop[]` and
`tracehalt[]`. Paths here use dots for nesting and `[]` for a YAML sequence.

| Field | Requirement and default |
| --- | --- |
| `location` | Required code symbol, data symbol or numeric address. |
| `access` | `X`, `R`, `W` or `RW`. Defaults to `X` for code symbols and `W` for data symbols or addresses. |
| `size` | Range in bytes. Defaults to the symbol size or 4 for a numeric address. |
| `match` | Optional value comparison for a data symbol or numeric address. |
| `match.value` | Required when `match` is present. |
| `match.size` | Comparison width of 1, 2 or 4 bytes, default 4. Independent of the range size. |

`instructions.start[]` and `instructions.stop[]` contain DWT-backed conditions. Conditions in either list are ORed.
With start conditions, instruction emission begins disabled; otherwise it begins enabled. Without stop conditions,
trace continues after starting. These controls stop or start emission without halting the processor or capture sink.
They use direct DWT-to-ETM inputs, not cross-triggers, and share comparator resources with data trace and trace halt.

Each condition produces DWT register reference(s) and an ETM reference for start/stop selection. On applicable Armv8-M
implementations, DWT match packets can identify the comparator. The ETM restart indication does not identify which
start condition matched; loopback may therefore return multiple references.

| Setting | ETM reference type | `packet` selector | `index` selector |
| --- | --- | --- | --- |
| ETMv3 instruction start | `etmv3` | `[I_SYNC, I_SYNC_CYCLE]` | `1` (tracing started). |
| ETMv4 instruction start | `etmv4` | `I_TRACE_ON` | Absent. |
| Instruction stop | Matching ETM protocol | Absent. | Absent. |
| ETMv3 trace halt | `etmv3` | `TRIGGER` | Absent. |
| ETMv4 trace halt | `etmv4` | `I_EVENT` | `0`. |

[`tracehalt[]`][toolbox-halt] is an optional capture feature. Its conditions stop the sink for all connected sources,
without stopping the CPU. It requires an ETM-to-sink trigger path and a sink that can stop on a trigger; SWO is excluded.
Per-processor conditions are ORed and use direct DWT-to-ETM connections. Each produces:

- DWT reference(s) to configure the condition and, where available, comparator-identifying match packets.
- An ETM reference to emit the inline `TRIGGER` or `I_EVENT` indication. Masked setup preserves instruction-emission bits.
- A `type: trigger` reference to configure the sink trigger path. This reference alone produces no CSV row.

Trace halt works without `instructions:`. The producer/backend must still enable and configure the ETM, preserving
instruction-emission controls through masked writes. An [event-only ETM source](#event-only-etm-sources)
uses a packet decoder without a code image. ETMv4 uses event zero for the ATB trigger.
ctrace uses [run-file references](#trigger-assignment) to identify the request in the decoded ETM stream.

The producer also describes processors outside the two supported decoder profiles.

| Processor group | DWT total | DWT data trace | Start/stop conditions | Trace-halt resources |
| --- | --- | --- | --- | --- |
| M0 | 2 | None. | None. | None. |
| M0+ | 2 | None. | Up to 2, MTB-dependent. | None. |
| M23 | 4 | None. | Up to 4. | Up to 2. |
| M3, M4 | 4 | Up to 4. | Up to 4. | Up to 2. |
| M7, M33 | 4 | Up to 4. | Up to 4. | Up to 4. |
| M52, M55, M85 | 8 | First 4 comparators. | Up to 8. | Up to 8. |

These are toolbox UI/resource limits, not additive allocations or guarantees for every implementation. Linked
conditions may consume several comparators. An ETMv4 selector can OR available PE inputs; events select a resource
selector or a Boolean-combined selector pair. The resolver should report unsupported combinations. The toolbox table
lists PMU support for M52/M55/M85 and the other ITM/DWT/timing facilities for M3 and newer groups shown there;
it does not qualify those processors for this ctrace ETM implementation. [toolbox-etm]

Capture settings and custom user programming of the same trace registers are not designed to coexist. Untracked writes
would invalidate decoder configuration reconstructed from the generated metadata.

### Timing and base ETM configuration

The published baseline for instruction capture enables periodic synchronization and traces Thread and Handler modes.
ETMv3 traces conditional non-branch instructions; ETMv4 conditional non-branch tracing remains disabled because the
pinned OpenCSD full decoder does not support it.

| Feature | ETMv3 baseline | ETMv4 baseline |
| --- | --- | --- |
| Conditional non-branch trace | Enabled. | `ETMv4_TRCCONFIGR[10:8] = 0`. |
| Branch broadcasting | `ETMv3_ETMCR[8] = 0`. | `ETMv4_TRCCONFIGR[3] = 0`. |
| Return-stack compression | Unavailable. | `ETMv4_TRCCONFIGR[12] = 1`. |
| Always trace reset / system errors | No corresponding controls. | `ETMv4_TRCVICTLR[10] = 1`, `[11] = 1`. |
| Thread / Handler mode trace | Enabled. | `ETMv4_TRCVICTLR[16] = 0`, `[19] = 0`. |

`timestamps:` enables synchronous local timestamps for ITM and ETM cycle counting where supported.
`timestamps.clock` gives the frequency in Hz. `timestamps.itm-prescaler` applies only to ITM (1, 4, 16 or 64, default 1).
ETMv4 uses `TRCCONFIGR[4]` and `TRCCCCTLR[11:0]`. The listed ETMv3 baseline has no cycle-count facility.
See [ETM cycle counts](#etm-cycle-counts) for the CSV mapping when the trace supplies local counts.

[Global timestamp settings][toolbox-timesync] use `timesync.ETM` (`off` by default, or `on`) independently of
`timesync.ITM` (`off`, `packet`, `128` or `8192`). ETMv3 uses `ETMCR[28]` where supported (M3 r2p1, M4, M23).
ETMv4 uses `TRCCONFIGR[11]`. A shared timestamp source and its configured distribution are prerequisites.
Configure that source through the trace communication settings in `*.csolution.yml` and optionally `*.dbgconf`.
The [global timestamp row](#global-timestamps) preserves the system timestamp in its own clock domain.
Never distribute this value over instruction PCs or use it as the starting count for local CPU cycles.

For the currently supported ETMs, synchronization is fixed at 1024 emitted ETM bytes by the read-only
`ETMv3_ETMSYNCFR` or `ETMv4_TRCSYNCPR`. The wider architecture's configurable periods do not imply configurability
on these cores. M7 instruction-and-data ETM is the documented programmable exception and remains outside this scope.
`synchronization.DWT` controls DWT only. Keep `synchronization.sync-on-run` (default `true`) in `ctrace-setup`
for pyOCD. This request applies to sources with synchronization enabled that do not already synchronize
automatically on each run or step. The specification defines no `synchronization.ETM` period setting.

### Disable register baselines and pyOCD sequencing

The [published register tables][toolbox-registers] define the target-side settings. ctrace consumes the metadata.
pyOCD owns register access, polling, power and timeout handling.
Unmasked entries below represent full writes.

| ETMv3 register | Offset | Disable value | Mask |
| --- | --- | --- | --- |
| `ETMv3_ETMCR` | `0x000` | `0x00000411` | Full. |
| `ETMv3_ETMTRIGGER` | `0x008` | `0x0000406F` | Full. |
| `ETMv3_ETMSR` | `0x010` | `0x00000000` | `0x0000000C`. |
| `ETMv3_ETMTEEVR` | `0x020` | `0x0000406F` | Full. |
| `ETMv3_ETMTECR1` | `0x024` | `0x00000000` | Full. |
| `ETMv3_ETMTESSEICR` | `0x1F0` | `0x00000000` | Full. |
| `ETMv3_ETMTSEVR` (M4/M23) | `0x1F8` | `0x0000406F` | Full. |

`ETMTRIGGER`, `ETMTEEVR` and `ETMTSEVR` use the always-false event in this disable configuration.
For configuration, clear `ETMCR[0]`, then set programming bit `ETMCR[10]` in a separate write and wait for `ETMSR[1]=1`.
Apply the setup, clear programming and wait for `ETMSR[1]=0`. For shutdown, enter programming and wait first; apply the
ETMCR disable state with power-down bit zero, write the other disable registers, then set `ETMCR[0]`.

| ETMv4 register | Offset | Disable value |
| --- | --- | --- |
| `ETMv4_TRCPRGCTLR` | `0x004` | `0x00000000` |
| `ETMv4_TRCCONFIGR` | `0x010` | `0x00000001` |
| `ETMv4_TRCEVENTCTL0R` | `0x020` | `0x00000000` |
| `ETMv4_TRCEVENTCTL1R` | `0x024` | `0x00000000` |
| `ETMv4_TRCSTALLCTLR` | `0x02C` | `0x00000000` |
| `ETMv4_TRCTSCTLR` | `0x030` | `0x00000000` |
| `ETMv4_TRCCCCTLR` | `0x038` | `0x00000004` |
| `ETMv4_TRCTRACEIDR` | `0x040` | `0x00000000` |
| `ETMv4_TRCVICTLR` | `0x080` | `0x00000000` |
| `ETMv4_TRCVIPCSSCTLR` | `0x08C` | `0x00000000` |
| `ETMv4_TRCRSCTLR2`, `ETMv4_TRCRSCTLR3` | `0x200 + n*0x004` | `0x00000000` |
| `ETMv4_TRCPDCR` | `0x310` | `0x00000000` |

For M7 this table covers the instruction-only implementation. Threshold four matches the documented
`TRCIDR3.CCITMIN` of M7/M33/M52/M55/M85. Configuration requests power with `TRCPDCR.PU` and waits for
`TRCPDSR.POWER=1`, clears `TRCPRGCTLR.EN` and waits for `TRCSTATR.IDLE=1`, writes the setup, then enables and waits for
`IDLE=0`. Shutdown disables and waits for idle, applies other disable writes, and releases `TRCPDCR.PU` last.

These baselines and the base configuration serve new captures. Do not change archived register metadata to the new
return-stack, timing or trigger presets when decoding existing RAW evidence. [toolbox-etm]

### Start/stop programming example

This M4/ETMv3 excerpt retains the active register settings from the toolbox example. It starts on comparator 0 and stops
on comparator 1, each matching a four-byte instruction-address range. These are illustrative addresses, not metadata for
the archived M4 RAW. Capabilities, image inventory, disable baseline and general ETM enable setup are omitted here.

```yaml
ctrace-refs:
  - ref: instructions:start#0
    type: dwt
    index: 0
    regs:
      - {name: DWT_COMP0, value: 0x00008000}
      - {name: DWT_MASK0, value: 0x00000002}
      - {name: DWT_FUNCTION0, value: 0x00000008}
  - ref: instructions:start#0
    type: etmv3
    packet: [I_SYNC, I_SYNC_CYCLE]
    stream: 1
    index: 1
    regs:
      - {name: ETMv3_ETMTEEVR, value: 0x0000006F}  # Always-true TraceEnable event
      - {name: ETMv3_ETMTECR1, value: 0x02000000}  # Enable start/stop control
      - {name: ETMv3_ETMSR, value: 0x00000000, mask: 0x00000004}  # Initially stopped
      - {name: ETMv3_ETMTESSEICR, value: 0x00000001, mask: 0x00000001}
  - ref: instructions:stop#0
    type: dwt
    index: 1
    regs:
      - {name: DWT_COMP1, value: 0x00008040}
      - {name: DWT_MASK1, value: 0x00000002}
      - {name: DWT_FUNCTION1, value: 0x00000008}
  - ref: instructions:stop#0
    type: etmv3
    stream: 1
    regs:
      - {name: ETMv3_ETMTESSEICR, value: 0x00020000, mask: 0x00020000}
```

The two ETM references configure one stream. Keep their loopback identities and combine the masked start/stop writes.
The stop reference omits `packet` and `index`. Both DWT references program comparators without a `stream`.
They require no ITM route and contribute no sources to an existing ITM route. [toolbox-etm]
The [synthetic start/stop fixture](../test/data/etm-conditions/StartStop.ctrace-run.yml) exercises this selector
combination with named processor metadata and test addresses.

### Trace-halt programming example

This Armv8-M/ETMv4 producer example retains the toolbox word-write condition at `0x24000030`. It demonstrates reference
binding and masked-write composition; it does not qualify an additional ctrace core profile. General ETM enable/power
setup remains required, including for event-only capture.

```yaml
ctrace-refs:
  - ref: tracehalt#0
    type: dwt
    stream: 2
    index: 2
    regs:
      - {name: DWT_COMP2, value: 0x24000030}
      - {name: DWT_FUNCTION2, value: 0x00000825}  # Match packet and CMPMATCH[2]
  - ref: tracehalt#0
    type: etmv4
    packet: I_EVENT
    stream: 1
    index: 0
    regs:
      - {name: ETMv4_TRCRSCTLR2, value: 0x00010004}  # DWT comparator input 2
      - {name: ETMv4_TRCEVENTCTL0R, value: 0x00000002, mask: 0x000000FF}
      - {name: ETMv4_TRCEVENTCTL1R, value: 0x00000001, mask: 0x00000001}  # INSTEN[0]
  - ref: tracehalt#0
    type: trigger
    regs:
      - {name: ETMv4_TRCRSCTLR2, value: 0x00010004}
      - {name: ETMv4_TRCEVENTCTL0R, value: 0x00000002, mask: 0x000000FF}
      - {name: ETMv4_TRCEVENTCTL1R, value: 0x00000800, mask: 0x00000800}  # ATB trigger
```

Resource selector 2 drives event zero. Both the inline-event and sink-trigger reference contribute ETM writes;
with the disable baseline, their `TRCEVENTCTL1R` writes combine to `0x00000801`. The three references identify the same
condition through different output types. Only the ETM and DWT records carry their respective stream IDs. [toolbox-etm]
The [synthetic trace-halt fixture](../test/data/etm-conditions/TraceHalt.ctrace-run.yml) combines this Armv8-M
example with CM7 metadata to test offline routing and masked writes. Stream 1 is event-only and needs no image
in either output mode. A decoded `I_EVENT` with bit 0 set identifies the request for `tracehalt#0`.
See the [CSV example](#trigger-assignment).

## Sources

- [CMSIS-Toolbox Trace][toolbox-trace] and the [reviewed snapshot][toolbox-etm] define the external interface.
- [OpenCSD 1.9.0][O1] is pinned at `212cb7a24992c09c591425bfb78fb09de628ede4`.
  The [patch specification](opencsd-patches.md) describes the local changes.
- [Replay inputs](examples/README.md), [decoder issue reproductions](opencsd-issues.md) and
  [timing loopback proposal](cmsis-toolbox-etm-loopback.md) provide supporting material.

[toolbox-pr]: https://github.com/Open-CMSIS-Pack/cmsis-toolbox/pull/749
[toolbox-etm]: https://github.com/Open-CMSIS-Pack/cmsis-toolbox/blob/15f55eef3c3ec55877f4ccc09e6bb0cc0db1bf71/docs/Experimental-Features.md#trace
[toolbox-trace]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#trace
[toolbox-buffer]: https://open-cmsis-pack.github.io/cmsis-toolbox/pyOCD-Debugger/#trace-buffer
[toolbox-topology]: https://open-cmsis-pack.github.io/cmsis-toolbox/YML-CBuild-Format/#debug-topology
[toolbox-format]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#trace-formatting
[toolbox-setup]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#file-structure-of-ctraceyml
[toolbox-capture]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#instructions
[toolbox-halt]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#tracehalt
[toolbox-conditions]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#conditions
[toolbox-timesync]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#timesync
[toolbox-run]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#file-structure-of-ctrace-runyml
[toolbox-refs]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#references
[toolbox-examples]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#examples
[toolbox-start]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#trace-start-stop-example
[toolbox-pyts]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#pyts-utility
[toolbox-cli]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#ctrace-utility
[toolbox-sink-id]: https://github.com/Open-CMSIS-Pack/cmsis-toolbox/blob/15f55eef3c3ec55877f4ccc09e6bb0cc0db1bf71/docs/Experimental-Features.md#L595-L601
[toolbox-filters]: https://github.com/Open-CMSIS-Pack/cmsis-toolbox/blob/15f55eef3c3ec55877f4ccc09e6bb0cc0db1bf71/docs/Experimental-Features.md#L1029-L1030
[toolbox-images]: https://github.com/Open-CMSIS-Pack/cmsis-toolbox/blob/15f55eef3c3ec55877f4ccc09e6bb0cc0db1bf71/docs/Experimental-Features.md#L1062-L1076
[toolbox-modes]: https://github.com/Open-CMSIS-Pack/cmsis-toolbox/blob/8a164252be773081cfc8fc027784cb702fc8b9cc/docs/Experimental-Features.md#L1020-L1033
[toolbox-ctf]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#ctf-format
[toolbox-csv]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#csv-format
[toolbox-instructions]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#instruction-records
[toolbox-packets]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#packet
[toolbox-loopback]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#loopback-requests
[toolbox-registers]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#trace-component-registers
[toolbox-questions]: https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#recommended-documentation-and-schema-changes
[pyts-generator]: https://github.com/Open-CMSIS-Pack/pyTS/blob/v1.1.0/src/pyts/coresight/generator.py#L1182-L1191
[pyts-main]: https://github.com/Open-CMSIS-Pack/pyTS/blob/e55b2a780b5bb8e05a65b870e53b57417711843a/src/pyts/coresight/generator.py#L1182-L1191
[pyts-etm]: https://github.com/Open-CMSIS-Pack/vscode-cmsis-debugger/issues/1384
[pyts-halt]: https://github.com/Open-CMSIS-Pack/vscode-cmsis-debugger/issues/1390
[schema-input]: https://github.com/Open-CMSIS-Pack/devtools/blob/56e3f01cd01b7972328441809a1038499ef9bf93/tools/ctrace/schemas/ctrace.schema.json
[schema-run]: https://github.com/Open-CMSIS-Pack/devtools/blob/56e3f01cd01b7972328441809a1038499ef9bf93/tools/ctrace/schemas/ctrace-run.schema.json

[O1]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/README.md
[O2]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/docs/prog_guide/prog_guide_main.md
[O3]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/docs/prog_guide/prog_guide_generic_pkts.md
[O6]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/source/ocsd_lib_dcd_register.cpp
[O8]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/include/opencsd/etmv3/trc_cmp_cfg_etmv3.h
[O10]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/include/opencsd/etmv4/trc_pkt_types_etmv4.h
[O12]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/source/etmv3/trc_pkt_proc_etmv3_impl.cpp
[O13]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/source/trc_core_arch_map.cpp
[O14]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/include/opencsd/etmv3/trc_pkt_types_etmv3.h
[O17]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/include/opencsd/trc_gen_elem_types.h
[O19]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/source/mem_acc/trc_mem_acc_mapper.cpp
[O23]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/include/mem_acc/trc_mem_acc_cache.h
[O24]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/source/mem_acc/trc_mem_acc_cache.cpp
[O25]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/source/etmv4/trc_pkt_decode_etmv4i.cpp
[O26]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/include/opencsd/c_api/opencsd_c_api.h
[O27]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/include/common/trc_pkt_decode_base.h
[O28]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/source/etmv4/trc_pkt_proc_etmv4i.cpp

[A10]: https://documentation-service.arm.com/static/60017fbb3f22832ff1d6872b
[A11]: https://documentation-service.arm.com/static/5f90158b4966cd7c95fd5b5e
[A12]: https://documentation-service.arm.com/static/606dc36485368c4c2b1bf62f

[E1]: https://gabi.xinuos.com/elf/07-pheader.html
[E2]: https://github.com/ARM-software/abi-aa/blob/main/aaelf32/aaelf32.rst
[E4]: https://gabi.xinuos.com/elf/03-sheader.html
[E6]: https://developer.arm.com/documentation/100070/0612

[H1]: https://www.keil.com/support/docs/1584/default.htm
[H2]: https://onlinedocs.microchip.com/oxy/GUID-C3F66E96-7CDD-47A0-9AB7-9068BADB46C0-en-US-4/GUID-DF9E479D-6BA8-49E3-A2A5-997BBA49D34D.html

[C4]: ../src/tracerun/CtraceRunMeta.cpp
[C10]: ../src/model/TraceSelection.h
[C11]: ../src/output/csv/CsvRowMapper.cpp
[C13]: ../src/tracerun/YmlTraceRunConfigReader.cpp
[C16]: ../src/tracerun/CtraceRunMeta.h
[C17]: constraints.md#observable-behavior-and-output-safety
[C18]: ../src/tracerun/TraceRunDiscovery.cpp

[O30]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/include/opencsd/c_api/ocsd_c_api_types.h
[O31]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/source/etmv3/trc_pkt_decode_etmv3.cpp

[O32]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/source/etmv3/trc_pkt_elem_etmv3.cpp
[O33]: https://github.com/Linaro/OpenCSD/blob/v1.9.0/decoder/source/etmv4/trc_pkt_elem_etmv4i.cpp
