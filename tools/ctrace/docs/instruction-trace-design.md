# Instruction Trace Design and Implementation

Updated: 2026-11-24. Branch: `feat/ctrace-instruction-trace`.
OpenCSD: **1.8.3**, commit `59f15320637ce6e510604e7bed550d7ad109d15d`.

## Experimental specification

The public target contract follows the supplied [CMSIS-Toolbox comparison][toolbox-compare], inspected at head
`f9c1790d4ef4279ebe23e2b34d4d3485791c43aa` against base `b69523ae98e7cfaa91748006cf71b8008ce303ec`.
The [pinned Experimental Features document][toolbox-etm] is the reference for its YAML, CLI, CSV and capture changes.
This is a proposal branch, not a claim that these changes are already on CMSIS-Toolbox `main`.

This document specifies the target contract and implementation status. YAML metadata support passed macOS arm64 Debug
tests on 2026-11-24 and both hardware reference replays on 2026-11-23. The CLI, CSV and missing-image changes below remain
planned work. Section 1 distinguishes the implemented features from that work and records the validation scope.
Decoder correctness, source isolation and confirmed-output requirements apply throughout.
Details not settled by the comparison are identified below instead of being presented as upstream decisions.

### Trace

#### Directory and File Structure

| Directory or file | Producer | Purpose |
| --- | --- | --- |
| `.cmsis/<solution-set>.ctrace.yml` | User / Trace Generation dialog | Capture settings per processor. |
| `.trace/<solution-set>.ctrace-run.yml` | pyTS | Generated capabilities, images and register setup. |
| `.trace/<solution-set>.<channel>.raw` | Capture backend | ETM input through formatted `TB` or `TB_<name>`. |
| `.trace/<solution-set>.<channel>.csv` | ctrace | One CSV per input, with the shared ten-column schema. |

- Keep the CSV filename independent of `--instructions`. Use separate working directories to retain several modes.
- A formatted RAW may carry several sources. Bind each ATB `stream` to its protocol and processor, with separate state.
- Sink-level trigger records have no individual stream; do not assign them an ETM source ID.
- The provisional `trace-format` override selects transport formatting. ETM inputs require formatted,
  16-byte memory-aligned frames in the current implementation scope.

#### Capture settings in `*.ctrace.yml`

`instructions:` enables instruction trace through a trace buffer. Hardware availability depends on the processor and
system implementation. MTB is outside the first ETM implementation, even where the toolbox capability table lists it.
ETM data trace is also outside this scope.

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
| Instruction stop | Matching ETM protocol | No stop packet selector prescribed. | Absent. |
| ETMv3 trace halt | `etmv3` | `TRIGGER` | Absent. |
| ETMv4 trace halt | `etmv4` | `I_EVENT` | `0`. |

`tracehalt[]` is an optional capture feature. Its conditions stop the connected trace sink for all sources using it,
without stopping the CPU. It requires an ETM-to-sink trigger path and a sink that can stop on a trigger; SWO is excluded.
Per-processor conditions are ORed and use direct DWT-to-ETM connections. Each produces:

- DWT reference(s) to configure the condition and, where available, comparator-identifying match packets.
- An ETM reference to emit the inline `TRIGGER` or `I_EVENT` indication. Masked setup preserves instruction-emission bits.
- A `type: trigger` reference to configure the sink trigger path. Its decoded trigger record has an empty `stream`.

Trace halt works without `instructions:`. The producer/backend must still enable and configure the ETM, preserving
instruction-emission controls through masked writes. Its ETM reference must create a decoder even when instruction
reconstruction is disabled. ETMv4 uses event zero for the ATB trigger. An inline ETM event and an observed sink trigger
are distinct records; do not fabricate the latter from the former.

The producer capability model is broader than the currently qualified M4/M7 decoder profiles:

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
selector or a Boolean-combined selector pair. pyTS/pyOCD reject unavailable combinations. The toolbox table additionally
lists PMU support for M52/M55/M85 and the other ITM/DWT/timing facilities for M3 and newer groups shown there;
it does not qualify those processors for this ctrace ETM implementation. [toolbox-etm]

Capture settings and custom user programming of the same trace registers are not designed to coexist. Untracked writes
would invalidate decoder configuration reconstructed from the generated metadata.

#### Timing and base ETM configuration

The proposed capture baseline enables periodic synchronization and instruction trace in Thread and Handler modes.
ETMv3 traces conditional non-branch instructions; ETMv4 conditional non-branch tracing remains disabled because the
pinned OpenCSD full decoder does not support it.

| Feature | ETMv3 baseline | ETMv4 baseline |
| --- | --- | --- |
| Conditional non-branch trace | Enabled. | `ETMv4_TRCCONFIGR[10:8] = 0`. |
| Branch broadcasting | `ETMv3_ETMCR[8] = 0`. | `ETMv4_TRCCONFIGR[3] = 0`. |
| Return-stack compression | Unavailable. | `ETMv4_TRCCONFIGR[12] = 1`. |
| Always trace reset / system errors | No corresponding controls. | `ETMv4_TRCVICTLR[10] = 1`, `[11] = 1`. |
| Thread / Handler mode trace | Enabled. | `ETMv4_TRCVICTLR[16] = 0`, `[19] = 0`. |

`timestamps:` enables local processor timing: synchronous local timestamps for ITM and ETM cycle counting where
supported. ETMv4 uses `TRCCONFIGR[4]` and `TRCCCCTLR[11:0]`; the listed ETMv3 baseline has no cycle-count facility.
These settings are configurable rather than fixed by the base preset.

`timesync:` controls a separate shared system timestamp domain. Existing `ITM: off|packet|128|8192` remains;
`ETM: off|on` is added, defaulting to `off`. ETMv3 uses `ETMCR[28]` where supported (M3 r2p1, M4, M23);
ETMv4 uses `TRCCONFIGR[11]`. A shared timestamp source and its configured distribution are prerequisites.
Configure that source through the trace communication settings in `*.csolution.yml` and optionally `*.dbgconf`.
Global timestamp values must not be relabelled as CPU cycles or spread across instruction PCs.

For the currently supported ETMs, synchronization is fixed at 1024 emitted ETM bytes by the read-only
`ETMv3_ETMSYNCFR` or `ETMv4_TRCSYNCPR`. The wider architecture's configurable periods do not imply configurability
on these cores. M7 instruction-and-data ETM is the documented programmable exception and remains outside this scope.
Keep `synchronization.sync-on-run` in `ctrace-setup`; pyOCD owns the applicable startup synchronization behavior.

#### File Structure of `*.ctrace-run.yml`

The generated file combines capture settings, processor/build information and symbol resolution. Processor capabilities
and effective register-write setup configure each trace decoder.
The metadata reader implements this structure. The image requirements for `pc`/`ranges` belong to the remaining
CLI/output migration; the current `instructions` mode still permits the documented no-image packet fallback.

| Node below `ctrace-run` | Requirement | Role |
| --- | --- | --- |
| `generated-by` | Optional. | Producer/version identity. |
| `ctrace-setup` | Optional. | Original setup, including settings not represented by register writes. |
| `ctrace-disable` | Required; may have no children. | Per-processor disable writes before active setup. |
| `ctrace-caps` | Optional generally; required for ETM decoding. | Processor core and read-only capabilities. |
| `ctrace-images` | Optional generally; required for selected ETM sources in `pc`/`ranges`. | Code-image files. |
| `ctrace-refs` | Required. | References and active register writes. |

The producer contract requires `ctrace-disable`. An absent, `null` or empty section supplies no disable writes.
ETM decoding requires all relevant RW bits to be determined by the available disable and active writes;
an omitted baseline supplies no implicit zero values.

For `ctrace-disable`, `ctrace-caps`, `ctrace-images` and `ctrace-refs`, omit `pname` in single-processor systems and require
it for multi-processor systems. Resolve unnamed entries to the sole processor. Reject ambiguous or conflicting bindings;
do not borrow another processor's image or capabilities. A processor may own independent ITM and ETM streams.

| `ctrace-caps[]` field | Requirement | Meaning |
| --- | --- | --- |
| `pname` | Multi-processor only. | Processor instance identity. |
| `core` | Required. | Copy of `system-resources.processors[].core` in `*.cbuild-run.yml`, e.g. `CM4`, `CM7`. |
| `regs[]` | Required. | Read-only identification/capability entries with `name` and unsigned 32-bit `value`. |

Examples of capability names are `ETMv3_ETMIDR`, `ETMv3_ETMCCER`, `ETMv4_TRCIDR0` through `ETMv4_TRCIDR2`, and
`ETMv4_TRCIDR8` through `ETMv4_TRCIDR13`. Derive architecture/profile from `core`; the reference type selects ETMv3 or
ETMv4. Additional core values need explicit qualification rather than accepting every OpenCSD-supported combination.

| `ctrace-images[]` field | Requirement | Meaning |
| --- | --- | --- |
| `file` | Required. | One image path, relative to `*.ctrace-run.yml`. |
| `type` | Required. | `elf` for ELF/AXF, or `hex` for Intel HEX. |
| `pname` | Multi-processor only. | Processor whose execution-address space receives the image. |

The inventory is a flat file list; multiple files can bind to the same processor. ELF and HEX files merge into one
checked address map; conflicting bytes are errors, while identical overlapping bytes are allowed. This resolves the
mixed-format choice left unspecified by the comparison.
HEX addresses must be execution addresses, not merely load addresses.
pyTS derives the inventory from `*.cbuild-run.yml` output entries. Creating HEX with the correct execution addresses
remains a build/producer responsibility, not a transformation performed by ctrace.

| `ctrace-refs[]` field | ETM/trigger contract |
| --- | --- |
| `ref` | Required reference to the capture setting, e.g. `instructions`, `instructions:start#0`, `CM4/tracehalt#0`. |
| `type` | `etmv3`, `etmv4` or sink-level `trigger`. |
| `packet` | Optional scalar or list of OpenCSD packet names for `etmv3`/`etmv4`; a loopback selector. |
| `pname` | Omitted for single-processor; explicit for multi-processor. |
| `stream` | ETM's ATB source ID; absent for sink-level triggers. |
| `index` | Scalar/list according to `type`, `packet` and setting; no general ETM prohibition. |
| `regs` | Register writes, with `name`, `value` and optional `mask`. |
| Other existing fields | Preserve producer messages, labels, symbols, data type, resolved address and size. |

Producer `info`, `warning` and `error` fields continue to accept one string or a list. `symbol-file` retains its symbol
provenance role; it does not replace the code-image inventory. Multiple references may configure one ETM stream;
combine compatible references into one decoder. Reuse of a stream for incompatible protocols/processors is an error.

The ETM start and halt selectors above define their `index` meanings. DWT references for data, start, stop and halt use
comparator numbers; ITM references use channel numbers. A `packet` list matches any listed packet, while the other
loopback selectors still apply. An instruction-start packet cannot identify a particular matching DWT condition.

##### Register Accesses

Register names carry their component prefix: `ITM_`, `DWT_`, `PMU_`, `ETMv3_`, `ETMv4_`. Both ETM components use the
architectural base `0xE0041000`; existing ITM, DWT and PMU bases remain unchanged.

- `ctrace-caps.regs` contains read-only `name`/`value` metadata supplied by pyTS; these are not hardware writes.
- `ctrace-disable.regs` and `ctrace-refs.regs` contain hardware writes. An omitted mask means `0xFFFFFFFF`.
- ctrace derives required RW decoder values from that setup, including instruction and trace-halt references.
  ETM-register writes in `type: trigger` references also contribute. Section 3.1 defines the reconstruction requirements.
- pyTS initially supplies capability values from the agreed architecture/implementation presets. No hardware readback
  is required. Optional later pyOCD readback must have a defined handoff into `ctrace-caps` and the effective register setup.
- Architectural power, programming-mode and polling sequences belong to pyOCD. They are not serialized as register
  access sequences in this YAML. pyOCD preserves active DWT watchpoints when applying disable writes.

##### Example

Single-processor M7 excerpt for the archived reference capture; both `pname` and processor prefixes are omitted.
The captured `TRCCONFIGR = 0x00000001` has return-stack compression disabled. Preserve that historical value when
replaying its RAW; a newly captured stream using the proposed base configuration instead enables bit 12.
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

This excerpt includes every required M7 decoder capability. The complete
[M7 replay metadata](examples/STM32H7B3I-DK-ETMv4/capture.ctrace-run.yml) also retains the other archived RO values and
the provisional format override. Required capability values must be supplied explicitly.

##### Start/stop programming example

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

The two ETM references configure one stream. Keep their loopback identities and combine the masked start/stop writes;
the stop reference does not manufacture a packet selector. [toolbox-etm]

##### Trace-halt programming example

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

#### Initial Implementation and Remaining Decisions

The required hardware-qualified decoder profiles remain M4/ETMv3.5 and M7/ETMv4.0. The new public interface exposes
`pc`, `ranges` and `packets`; the comparison explicitly leaves inclusion of `ranges` in the first release undecided.
Do not mark the existing implementation as supporting `ranges` until it is implemented and tested, or the shared
specification explicitly defers it.

Further unresolved interface details are the public names for instruction/generic/status records, ETM timestamp record
mapping, event packets carrying several event bits, and the `pc`/`ranges` image requirement for event-only trace-halt
streams. The latter must have a decoder even without instruction generation; `packets` is the defined image-free mode.
Qualify event-only synchronization and EOF separately from address/context gates used for instruction reconstruction.
Agree how start/halt packets and their generic equivalents are represented once in `pc`/`ranges` with usable loopback
selectors; the previous image-backed replay does not preserve every protocol packet.
Keep these decisions visible in migration acceptance rather than silently retaining incompatible old field meanings.

Disassembly and ETM CTF remain outside the initial scope. The expanded producer capability table does not add MTB,
ETM data trace or additional cores to the validated decoder scope.

### `pyTS` Utility

pyTS reads build-run processor/output information and the user capture settings, resolves symbols and emits:

- Disable groups covering all configurable trace features, independent of which features are currently enabled.
  Emit an empty `ctrace-disable` when no writes are needed; otherwise include one entry per register and eligible DWT
  comparator field. Target disable settings do not change merely because the selected features change.
- `ctrace-caps` when the consumer needs processor/identification information.
- `ctrace-images` from build outputs, with relative file paths and the appropriate single-/multi-processor binding.
- Active references for instruction generation, start/stop and trace halt, including DWT, ETM and trigger components.
- User-facing reference diagnostics for unsupported settings or unresolved symbols.

Keep RO presets, RW setup and the actual capture consistent. pyTS is planned as part of pyOCD; the producer and
CMSIS-Debugger integrations are separate work from this ctrace host decoder. Section 3.1 records the disable baselines
and pyOCD sequencing imported from the comparison.

### `ctrace` Utility

```txt
Usage:
  ctrace <trace-dir> [options]

Options:
      --csv                 Generate CSV files
      --ctf                 Generate supported CTF output
  -a, --all                 Generate CSV and CTF where supported
      --type sel [...]      Include etmv3, etmv4 and trigger among existing selectors
      --stream sel [...]    Filter source streams
      --instructions mode   ETM CSV mode: pc, ranges, packets (default: pc)
      --crc <value>         Optional image CRC32 check, retained as a local extension
  -c, --channel arg         Select RAW channel(s)
  -t, --target arg          Select solution set(s)
  -v, --verbose             Detailed CLI diagnostics
```

`--instructions` replaces `--etm-output`. It requires `--csv` or `--all`; it does not change ITM/DWT decoding.
Without output options, validation still runs and writes no output. Unknown or unavailable modes are errors.
The accepted type selectors include `itm`, `dwt`, `event`, `pmu`, `exception`, `pcsample`, `global_ts`, `overflow`,
`error`, `etmv3`, `etmv4` and `trigger`. Selecting an ETM type includes all packets of that protocol.

| Mode | Image requirement | Records |
| --- | --- | --- |
| `pc` (default) | Images for every selected ETM source. | Individual instruction PCs, events and status. |
| `ranges` | Images for every selected ETM source. | OpenCSD generic instruction ranges, events and status. |
| `packets` | None; do not open images. | Protocol packets, parser status and diagnostics. |

Missing listed images for a selected ETM source in `pc`/`ranges` are an Error, as are unreadable/invalid declared files.
A code address outside an otherwise available image causes a decode Warning; retain confirmed results and resume at the
next reconstructable instruction address. No-image packet fallback is removed from the target contract. For a gap,
packet provenance may still be retained under the local rules below; never fabricate PCs or suppress the warning.
Event filtering must not discard the context needed to decode selected sources. The comparison's "selected source"
wording does not settle whether `--type`/`--stream` also select decoders/images or only emitted rows. Agree that boundary
before changing preflight, CRC image selection or event-only source activation.

`--crc <value>` remains the agreed local extension, absent from the supplied toolbox comparison. It checks exactly one
selected image file and accepts eight hexadecimal digits with optional `0x`. It is incompatible with
`--instructions packets`. Without it, there is no CRC check or missing-checksum warning. It adds no YAML checksum field.
Section 2.1 retains the full checksum contract and distinguishes file integrity from target-memory identity.

```bash
ctrace .trace --csv
ctrace .trace --csv --channel TB --instructions packets
```

#### CSV Format

Use this common schema for every mode and for ITM/DWT-only inputs:

```csv
cycles,stream,type,packet,index,value,pc,address,opcode,note
```

There are no mode-specific `execution`, `instruction_count`, `packet_size` or `packet_bytes` columns. The last two remain
available as local provenance fields in `note`, when relevant. The previous eight-column ITM/DWT CSV also needs migration.

| Column | Target meaning |
| --- | --- |
| `cycles` | Attributable CPU-cycle timestamp, otherwise empty. |
| `stream` | ATB ID; empty for unformatted or sink-level records. |
| `type` | Lowercase output type, including `etmv3`, `etmv4` and `trigger`. |
| `packet` | One protocol packet name for ETM; public reconstructed-record names remain to be finalized. |
| `index` | Meaning selected by `type` and `packet`, including I-Sync reason and ETMv4 event number. |
| `value` | Hexadecimal payload, exception transition, instruction execution code or range instruction count. |
| `pc` | Instruction PC or range start; existing DWT/PC-sample meanings remain. |
| `address` | Data address for DWT or exclusive instruction-range end. |
| `opcode` | Code-image instruction encoding for individual instruction records. |
| `note` | Additional fields, diagnostics, unresolved state and trigger origin. |

`value`, `pc`, `address` and `opcode` use hexadecimal values with payload-width-preserving digits. `opcode` has four or
eight hex digits for Thumb-16 or Thumb-32, including leading zeros. Thumb-32 puts the first halfword first:
bytes `2d e9 f0 41` give `opcode=0xe92d41f0`. Unavailable/inapplicable fields stay empty.

In `pc` mode, `value` describes both condition outcome and branch outcome:

| `value` | Meaning |
| --- | --- |
| `0x00` | Instruction condition failed. |
| `0x01` | Executed non-branch, or executed branch not taken. |
| `0x02` | Reserved; never emit as a known execution state. |
| `0x03` | Executed branch taken. |
| `0xFF` | Execution state unknown. |

Check unknown/reserved values before interpreting bits. Bit zero then means executed and bit one means taken.
Execution here means that the condition passed or the instruction was unconditional; it does not prove completion.
CBZ/CBNZ can execute without taking a branch. Preserve classifier evidence in `note`; the old textual execution state
cannot distinguish `0x01` from `0x03` without branch-outcome evidence. See section 4.

In `ranges`, put the valid instruction count in `value`, range start in `pc`, and exclusive end in `address`;
leave `opcode` empty. In `packets`, emit observed packets/status without requiring instruction reconstruction or
inferring unresolved instruction state. Keep complete terminal packets valid even when reconstruction needs lookahead.

##### Packet and event mapping

The public protocol spelling follows OpenCSD `packetTypeName`, not the previous lowercase aliases. Examples include
`A_SYNC`, `I_SYNC`, `I_SYNC_CYCLE`, `TRIGGER`, `I_ASYNC`, `I_TRACE_ON`, `I_EVENT`, `I_CTXT`, `I_EXCEPT`, `I_EXCEPT_RTN`.
Implement a typed enum-to-name mapping; do not parse human-readable decoder output. Appendix B records the pinned names
and the remaining parser-status spelling questions.

| Record | Required mapping |
| --- | --- |
| ETMv3 `I_SYNC` / `I_SYNC_CYCLE` | `index`: 0 periodic, 1 started, 2 overflow, 3 debug exit. |
| ETMv3 `TRIGGER` | Its ETM `stream`; no event index. |
| ETMv4 `I_EVENT` | Its ETM `stream`; `index` is the event number, zero for trace halt. |
| ETMv4 `I_TRACE_ON` | Its ETM `stream`; no condition-identifying index. |
| Sink trigger | `type=trigger`, empty `stream`; retain known origin details in `note`. |
| Existing `exception` type | Architectural exception in `index`; `value=0x1/0x2/0x3` for enter/exit/return. |
| ETM exception/context/address metadata | Preserve structured details without overwriting protocol-specific selectors. |
| Timing | Use `cycles` only with a qualified CPU-cycle association; retain raw domain/validity in `note`. |

Do not encode an ETMv4 event bit mask as an event number. The row-expansion rule for packets with multiple event bits
must be settled before completing that mapper. `event` and `pmu` remain the existing profiling/counter categories;
an ETM `I_EVENT` is not a DWT profiling event. `overflow`/`error` have no capture-setting reference.

The comparison does not yet settle ETM timestamp/instruction-record names or all generic/status mappings. Internal
labels such as `INSTRUCTION`, `instr_range`, `no_sync` and `eo_trace` below describe retained records, not new protocol
packets or finalized public packet names. Preserve normalized exception numbers and raw exception kinds in notes until
that mapping is agreed; never overwrite I-Sync reasons or event indices with an architectural vector number.

Retain the following local detail contract without adding columns:

- Preserve per-source order; deterministic merge order is not synchronized execution time.
- Keep `note` fields as `key=value` separated by `;`, escaping backslash, semicolon and line endings before CSV quoting.
  Existing free diagnostic notes remain supported. Absent fields mean unavailable, not zero.
- Preserve `execution_basis`, valid generic final-instruction flags and ETMv3 `cancel_previous` where meaningful.
- At image gaps, keep the confirmed PC prefix and packet provenance once, in source order. Use `reason=image_gap`,
  `packet_size`, `packet_bytes` and `partial=1` if a packet also produced PCs. Do not reintroduce a no-image fallback.
- Preserve terminal `unresolved=1`, its reason and known pending counts on an end-of-trace status record. Leave
  instruction payload columns empty. Missing unresolved metadata is not proof of complete reconstruction.
- Preserve valid addresses, context, security, raw exception fields and timing domains in `note` when no public column
  mapping exists. Omit inactive union fields and internal bookkeeping; copy data while callback storage is valid.
- A global timestamp is not automatically a CPU-cycle timestamp. No per-PC timing or cross-core ordering is invented.

An existing ITM row under the shared schema becomes:

```csv
cycles,stream,type,packet,index,value,pc,address,opcode,note
2518192,,itm,,0,0x53,,,,
```

##### Loopback Requests

A request uses `type`, optional `packet`, `stream`, `index` and `solution-set` from the suffixless CSV filename.
Match `packet` against a scalar or any member of a reference's packet list, with all other supplied selectors still
applying. Several references may match; opening the settings must not imply that an indistinguishable start condition
has been identified. Sink triggers have no stream selector. Error/overflow records do not resolve to a setting.

#### Diagnostics and completion

Structured diagnostic impact determines invocation failure independently of output filtering. The Error conditions
in this ETM contract have failing impact; Warning and Info conditions do not fail the invocation by themselves.
Existing ITM/DWT and producer diagnostics retain their established impact. [C17]

| Condition | Diagnostic | Required effect |
| --- | --- | --- |
| Missing images for a selected ETM source in `pc`/`ranges` | Error | Reject reconstruction; no no-image fallback. |
| Unmapped code with a recoverable image gap | Warning | Preserve confirmed output; resume when reconstruction permits. |
| Initial unsynchronized prefix followed by usable sync | Info | Preserve skipped-byte status; no failure. |
| Configured source without payload bytes | None for this condition | No missing-sync error. |
| Normal EOT without evidence of a defect | None for this condition | Export confirmed results; no extra failure. |
| Known unresolved tail at normal EOT | Info | Retain confirmed prefix and unresolved state; no failure. |
| Valid terminal DISCARD after usable sync | Info | Retain prefix and discontinuity; no failure. |
| Payload received, but no usable synchronization by EOT | Error | Nonzero exit; retain other confirmed results. |
| Qualified source-local error | Error | Nonzero exit; retain prefixes and other sources; await full sync. |
| Recovery without sync by EOT | Error | Retain confirmed results and unresolved recovery; earlier failure remains. |
| Isolated confirmed incomplete ETM packet at EOT | Error | End that source; healthy sources finish; nonzero exit. |
| Unsupported configuration or non-isolatable EOT error | Error | Abort the input; retain safe results. |
| Range inconsistent with the image bytes | Error | Nonzero exit; no PCs from the invalid range. |
| Fatal input or decoder error | Error | Nonzero exit; safe CSV prefix and global abort marker. |
| Spool I/O error | Error | Nonzero exit; retain only reliably replayable confirmed prefixes. |
| CSV write or close error | Error | Nonzero exit; remove the unreliable CSV. |

- Usable synchronization is assessed for the active decoder mode; an absent code image is not a synchronization error.
  Do not require a generic `TRACE_ON` element: the M7 reference reconstructs instructions without one.
  Remember whether usable synchronization was reached; a terminal DISCARD does not turn it into a never-synchronized source.
  Normal EOT does not prove that every observed trace element could be reconstructed; see section 3.2.
- A valid terminal DISCARD and its `NO_SYNC(discard)` describe one protocol discontinuity. Retain observed status and
  confirmed results; do not issue a global abort marker or demand subsequent synchronization.
  Unresolved reconstruction alone is likewise nonfailing; neither condition clears an earlier failing diagnostic.
  Actual malformed/incomplete packets and overflow retain their own diagnosed cause and impact.
- For each of these terminal conditions, report one nonfailing CLI Info per source/input, visible at normal verbosity
  with input/source attribution independently of output filters. In image-backed modes, the CSV carries the state in
  `no_sync` or `eo_trace`; packet mode retains the observed DISCARD packet without inferring reconstruction state.
  Do not add `type=info` CSV rows for these conditions; existing skipped-byte annotations and their filter rules remain.
- Parser-status rows retain their ETM type and the mappings in Appendix B.3. Associated warning/error CSV diagnostics
  retain the existing `error`/`overflow` categories; there is no new `warning` type or severity column.
- On a fatal input abort, preserve confirmed results from all sources, including buffered results, when reliably
  available and subject to normal output selection. Append one input-wide `type=error` row whose `note` starts with
  `Decode aborted; trace incomplete`.
  Leave all other fields empty. This marker bypasses type/stream filters, following the existing output policy. [C17]
- A failed spool may prevent retrieval of buffered results. Retain only a reliably replayable prefix per source;
  do not silently append later records across an unreadable segment. Publish a safely finalized partial CSV with the
  abort marker; if writing or closing that CSV fails, remove it. Never publish an apparently complete truncated output.
  Failures before CSV startup create no CSV. Source-local recovery and input abort are specified in section 3.2.
- Incomplete CTF artifacts are removed and excluded from target XML. Continue other inputs after an input-local failure
  when the remaining input/output infrastructure is usable. [C17]

#### CTF Format

- Evaluate CTF eligibility for configured sources after source/type selection.
  Selected ETM sources make that input's CTF unsupported, even if no ETM bytes were observed.
- With `--all`, report the CTF error and return nonzero; still generate CSV and process other inputs.
  Excluding ETM permits CTF only for the remaining supported output types. The new sink-level `trigger` CTF mapping
  is not specified; do not assume excluding ETM makes a selected trigger export supported.

[toolbox-compare]: https://github.com/Open-CMSIS-Pack/cmsis-toolbox/compare/main...jreineckearm:cmsis-toolbox:etm-trace
[toolbox-etm]: https://github.com/jreineckearm/cmsis-toolbox/blob/f9c1790d4ef4279ebe23e2b34d4d3485791c43aa/docs/Experimental-Features.md

## 1. Status and scope

The public contract above was aligned on 2026-11-17. YAML input and decoder configuration are implemented.
Native macOS arm64 Debug tests passed on 2026-11-24; both hardware reference replays passed on 2026-11-23.
CLI, CSV, missing-image behavior and trigger output remain separate work. This validation deliberately uses the
existing output contract and does not establish compatibility with the proposed CLI/CSV interface.

| Area | Current implementation | Required migration / qualification |
| --- | --- | --- |
| Decoder profiles | M4/ETMv3.5 and M7/ETMv4.0; both RAW captures qualified. | New cores need evidence. |
| Capabilities/config | Protocol types, caps and masked writes tested. | Producer interoperability. |
| Images | Flat inventory, processor binding and ELF/HEX merging tested. | Wider producer/image qualification. |
| Source routing | Shared ETM decoder and processor isolation tested. | Producer integration. |
| CLI | `--etm-output instructions\|packets`. | `--instructions pc\|ranges\|packets`; ranges release undecided. |
| Image requirement | Warning and packet fallback when no image. | Error in `pc`/`ranges` for selected ETM sources. |
| CSV | Mode suffix, mode-specific columns, uppercase ETM types. | Shared schema/name, `opcode`, execution codes. |
| Trigger/loopback | Selectors retained; trigger writes applied. | Loopback and streamless trigger output. |
| Decoder corrections | Seven local OpenCSD patches integrated. | Retain fixes and repeat migration regressions. |
| Completion/storage | Source recovery, terminal isolation, bounded spooling. | Preserve with new mappings. |
| Validation | YAML tests and M4/M7 replays pass on macOS Debug. | Output, Linux, CI and release gates remain. |

`--etm-output` is the implemented CLI; the proposed output changes remain separate work.
The common CSV change also affects pure ITM/DWT consumers, fixtures, scripts and loopback tools. [C10], [C11]

## 2. Code-image provider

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

Validate bounds, address overflow, available data and conflicting overlaps before copying into owned regions.
Reject unsupported compression, relocation and sectionless ELF; leave BSS and holes unmapped. [E2], [E4], [H1], [H2]
For scatter-loaded RAM code, `sh_addr` is the execution address; a segment load address is insufficient. [E1], [E6]
The local OpenCSD Thumb-fetch patch permits a complete 16-bit instruction at a region end without invented padding.
Image-provider regressions cover incomplete Thumb-32 instructions and adjacent regions; section 5.
For both hardware references, actual AXF import is checked against the archived BIN mapping at every reconstructed
instruction address, including `not_executed` and `unknown` positions. Compare existing bytes at execution addresses,
not entire files or BIN padding; preserve ELF holes. These checks do not establish target-flash identity or qualify
other ELF/HEX layouts. Reference-input preparation and the required output sequences are specified in section 6.

[`CodeImageProvider`](../src/image/CodeImageProvider.cpp) implements checked ELF32 and Intel HEX readers directly;
ELFIO is not a dependency. Both readers copy validated bytes into the same immutable provider before decoding.
The OpenCSD image cache is disabled: its page-read path can turn a valid short read into zero bytes at a region end.
Owned regions already provide memory-backed reads; disabling this cache preserves the actual available length and
lets the Thumb-fetch correction distinguish complete Thumb-16 from incomplete Thumb-32 instructions.

### 2.1 Image integrity

Image verification is opt-in through `--crc <value>`. The caller supplies the expected CRC32 when verification
is wanted. Without the option, ctrace accepts the supplied image bytes without a CRC check or matching-image guarantee.
No CRC or expected-length metadata is required in the image inventory.

- Use zlib-compatible CRC32 over the complete original file bytes, in binary mode, separately for each ELF/AXF or HEX.
  The check value for ASCII `123456789` is `0xcbf43926`. [I1]
- With `--crc`, compare the CRC32 against the supplied value before instruction reconstruction,
  using the same owned file bytes that are imported. A mismatch is an error.
- The value is exactly eight hexadecimal digits, optionally prefixed by `0x` or `0X`; hexadecimal case is immaterial.
- `--crc` requires exactly one selected trace-run configuration and exactly one image file selected for instruction
  decoding. Use `--target` to select one configuration when a directory contains several. Zero or multiple selected
  image files are errors; the value is not applied ambiguously to several files or processors.
  The prior implementation selects images before event type/stream filtering. The new specification's phrase
  "selected ETM source" needs a shared decoder-selection rule; qualify CRC image counting against that rule and
  keep the one-file limit. Do not silently make CRC depend only on whether any CSV rows survive filtering.
- `--crc` with `--instructions packets` is an error. Packet mode opens no images and calculates no image checksums.
- This identifies the exact file artifact: even metadata or HEX line-ending changes can cause a mismatch.
  It does not establish ELF/HEX code equivalence or verify the target's actual programmed memory.
- CRC32 is a non-cryptographic checksum for accidental-change detection; collisions remain possible. [I1]

## 3. Integration boundaries

### 3.1 Source configuration

Resolve one decoder per compatible `(processor, protocol, stream)` from all contributing ETM references, including
trace-halt-only sources. Preserve each original reference for loopback; do not reject a second start/stop/halt reference
merely because its stream already has a decoder. `type: trigger` is sink-wide, but its ETM register writes contribute to
the appropriate processor's effective configuration. Reject ambiguous component/source binding.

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

Later writes replace the selected bits of earlier writes. A null or omitted disable section contributes no writes.
Producer integration must preserve this ordering and account for implicit pyOCD power/programming/enable changes
where they affect decoder configuration. Capture-time readback remains an optional later extension.
The M7 replay metadata carries all archived values, including IDR12=1. [O10], [O25]

#### Disable register baselines and pyOCD sequencing

These target-side settings are imported from the supplied toolbox comparison. ctrace consumes the resulting metadata;
pyOCD owns register access, polling, power and timeout handling. They are not additional host-decoder board operations.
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

### 3.2 Decoder and packet monitoring

| Boundary | Responsibility |
| --- | --- |
| CLI / output planning | ETM selectors/mode, fixed schema/name per input; independent CSV/CTF eligibility. |
| YAML / source routing | Neutral configuration fields and source/image binding; no OpenCSD types in YAML models. |
| `FileDecodeJob` / image readers | Owned code regions, Trace-ID-aware access, and distinct normal/abort completion. |
| `DecodePipeline` / ETM session | One tree per file, independent sources, transaction checks and abort policy. |
| ETM adapters / CSV | Confirmed records, bounded buffering, range expansion and deterministic fallback merge. |

- Use `OCSD_TRC_SRC_FRAME_FORMATTED` / `OCSD_DFRMTR_FRAME_MEM_ALIGN` for TB input. [O2]
- `packets`: `OCSD_CREATE_FLG_PACKET_PROC` plus `IPktRawDataMon`. Event-only ETM sources also require a decoder;
  the image-free use of their parser must be reconciled with default-mode image requirements.
  The raw monitor provides packet bytes and length; a packet sink alone does not. The C API equivalents are
  `OCSD_C_API_CB_PKT_MON` and `OCSD_C_API_CB_PKT_SINK`. [O30]
- Image-backed `pc` / `ranges`: `OCSD_CREATE_FLG_FULL_DECODER`, memory accessor before data,
  `DecodeTree::setGenTraceElemOutI` and the raw monitor. Copy callback-owned fields/bytes immediately. [O26]
- `DecodeTree::addCallbackIDMemAcc` supplies processor-local mappings; return actual available bytes.
  Its C API equivalent is `ocsd_dt_add_callback_trcid_mem_acc`.
  A missing accessor is fatal; an unmapped read returns short/zero and may emit `ADDR_NACC`. [O26], [O27]
- Provider/storage outlive the tree. The memory callback selects the provider by Trace ID; OpenCSD's image cache is
  disabled to preserve short reads. Dynamic code/security mappings still need separate qualification.
  [O19], [O23], [O24], [O25]
- Route identity includes source/ATB ID; `pname` alone is not a route key. [C16]

`FileDecodeJob` prepares processor-owned images and an `EtmTraceDecoder` beside the existing ITM pipeline.
`OpenCsdFormattedItmSession` installs both protocols in one `OpenCsdTreeSession`. `EtmRecordMapper` copies typed callback
payloads; `EtmRecordStore` bounds retained records and spills to temporary files. After each decoder operation,
`EtmTraceDecoder` checks diagnostics before retaining reconstruction output. Final replay merges records per source
and origin; `EtmInstructionDecoder` validates complete ranges and emits PCs without accumulating every instruction.
Cross-source output order is deterministic replay order, not a claim of synchronized clocks or global execution order.

#### Confirmed results and mixed output

- Retain packets and generic elements per source, with packet order, protocol position and local element order.
  Association is many-to-many; decoder positions are not physical RAW offsets.
- Treat callback output as provisional until the synchronous decoder operation returns and its diagnostics have been
  classified. Accept only valid records outside any discarded transaction suffix; callback arrival alone is insufficient.
  Retain observed parser-status bytes and diagnostics even when reconstruction output from that transaction is discarded.
- A confirmed instruction range is complete, no longer speculative or cancelable under the qualified decoder contract,
  and validated against the image bytes as specified in section 4. Let the decoder resolve commit, cancel, mispredict
  and discard before PC export. Confirmation concerns reconstruction, not architectural retirement or completion.
- Preserve generic-element order and confirmed PC prefixes. A source's packet monitor additionally preserves fields
  omitted by generic elements, including ETMv3 cancellation. Only generic output drives instruction/context classification.
- Preserve start/halt loopback information in `pc`/`ranges`, including the required protocol `packet`/`index` selectors.
  Define retention and duplicate handling when the same event also produces a generic element or image-gap packet.
  Do not silently lose `I_SYNC`, `I_TRACE_ON`, `TRIGGER` or `I_EVENT` selectors through the previous replay suppression.
- `ADDR_NACC` opens an image-gap interval at its originating packet. Keep that complete packet and subsequent
  packets through the interval; stop before the next successfully reconstructed packet origin.
  If that origin also contains a gap, retain its valid PCs and its packet once.
- For one origin: generic rows/expanded PCs first, then its fallback packet. Set `partial=1` when it also produced PCs.
  Missing generic output alone does not establish an image gap; canceled/unresolved atoms are not PC rows.
- An image gap does not create synchronization or reset another source. Resume PCs only when code and sufficient
  decoder state support reconstruction. A range inconsistent with available image bytes is an Error, not `image_gap`.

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

- Discard only the affected source's invalid transaction suffix. Reset its packet processor, full decoder and dependent
  instruction/classifier state, including speculative and return-stack state. Preserve confirmed results, formatter
  state and unaffected sources. Advance the RAW cursor by the returned consumed count, then drain buffered formatter
  segments; never re-feed consumed input bytes or reset the entire tree for a source-local error.
- ETM owns its recovery interval and records a `no_sync` boundary. M4 reconstruction resumes only after A-Sync and a
  usable I-Sync with a complete address; M7 requires A-Sync, TRACE_INFO, usable address and context. A-Sync or TRACE_INFO
  alone is insufficient. Reset classifier state at the boundary before processing resumed instructions.
  Report whether the source resumed or remained unresolved at EOT; do not infer exact lost instruction counts.
  These are instruction-reconstruction gates. Event-only trace-halt sources need separately qualified synchronization
  and EOF rules; do not require instruction addresses that their configured stream does not emit.
- Native warnings that represent these operational failures retain Error impact. Successful resynchronization never
  clears that impact, including when type/stream filters hide associated CSV rows. ITM recovery intervals and state
  remain with the existing ITM collector; ETM recovery does not depend on an ITM hardware-sync callback.
- An observed malformed-packet status without a matching native diagnostic still receives a structured source Error.
  A confirmed `INCOMPLETE_EOT` ends only that source; it cannot resume at EOF. Preserve its earlier confirmed records
  and status bytes, discard its EOT generic callbacks, and finalize healthy ETM/ITM sources normally. The Error still
  makes the CLI fail; this isolated case produces no global abort marker and performs no reset or retry at EOF.
  Unknown errors, unsupported configuration/features/ISA, image inconsistency, allocation, memory-access API,
  interface and formatter failures also abort. A missing image address remains the separate nonfatal `ADDR_NACC`
  fallback case and does not authorize recovery from an operational memory-access failure.
  Before retaining ETM callbacks, qualify non-ETM errors against the session's configured ITM routes too;
  a missing or unknown source cannot commit the current transaction merely because its code is usually recoverable.
- Only `FATAL_INVALID_DATA` explained entirely by qualified source failures may enter recovery. Other fatal responses,
  an unqualified error in the same operation, reset failure or exhausted bounded progress/flush retries abort the input.
  EOF isolation additionally requires the adapter's exact incomplete-packet diagnostic, source and position. WAIT plus
  an incomplete EOF packet is input-fatal. A fatal response without a diagnostic is not an implicit packet error.

The local [error-propagation patch](../cmake/dependencies/OpenCSD-error-propagation.patch) makes decoder setup failures
and ETMv3 operational code-follower errors observable. These errors must remain distinguishable from ordinary missing
code bytes; dependency changes and limitations are recorded in the [OpenCSD issue notes](opencsd-issues.md).

The [ETM recovery patch](../cmake/dependencies/OpenCSD-etm-recovery.patch) makes both packet processors honor
`OCSD_OPFLG_PKTPROC_ERR_BAD_PKTS` after monitoring a faulty packet, before parsing subsequent bytes. All ETM sources
enable that flag and `OCSD_OPFLG_PKTPROC_NOFWD_BAD_PKTS`; image-backed full decoders additionally enable
`OCSD_OPFLG_PKTDEC_HALT_BAD_PKTS` and
`OCSD_OPFLG_PKTDEC_ERROR_BAD_PKTS`. Existing WAIT and fatal responses retain priority. The source reset can therefore
drain the remaining formatter payload without repeating consumed bytes. The patch also gives a COMMIT on an empty
M7 speculative stack its actual packet origin, preserving ordered recovery boundaries.

The [packet-validation patch](../cmake/dependencies/OpenCSD-etm-packet-validation.patch) converts ETMv3 parser
exceptions that retain an ordinary packet type into `BAD_SEQUENCE`, retaining the original type and bytes.
Together with `NOFWD_BAD_PKTS`, this prevents an invalid branch from confirming a pending instruction, and prevents
`BAD_TRACEMODE` from reaching the full decoder and producing a secondary configuration error.

The [range-limit patch](../cmake/dependencies/OpenCSD-instruction-range-limit.patch) makes the existing optional
`OPENCSD_INSTR_RANGE_LIMIT` bound effective before reading the next instruction. Atom, exception and Q paths emit
no partial range on overrun; their callers report one error with the packet origin and Trace ID. The option remains
disabled when unset. ctrace qualifies resynchronization only for the supported M7 profile with Q disabled;
bounding the dependency's Q loop does not qualify Q reconstruction.

#### EOT, abort and buffering

- On normal input exhaustion, process decoder EOT, classify its output and diagnostics, then finalize the merge.
  EOT must not artificially confirm outstanding speculative or still-cancelable elements. Export only confirmed results
  and observed status. Previously confirmed records that were merely buffered remain exportable; callback timing alone
  does not establish confirmation, so do not reject all EOT callbacks indiscriminately.
- ETMv3 requires cancellation lookahead. At normal EOT, withhold any reconstruction elements still pending that decision,
  including instruction ranges and exception-return markers. Annotate `eo_trace` as specified in the CSV contract;
  do not label the pending result canceled, not-executed, an image gap or an incomplete packet.
  The local state patch replaces the pin's forced `commitAllPendElem()` at EOT: only the unresolved suffix is removed;
  confirmed queued elements remain exportable. An `ocsd_eot_pending_t` extension on generic `EO_TRACE` supplies exact
  pending range/exception-return counts and the cancellation-lookahead reason. The adapter checks `struct_size` and
  copies it during the callback; no decoder-owned pointer escapes. Correcting the packed-atom guard alone would not
  satisfy this contract. [O31]
- The M4 reference therefore requires 7,933 confirmed instruction positions and one unresolved terminal range.
  Only the last occurrence at `0x08100e34` is withheld; earlier occurrences of that address remain eligible.
  The historical 7,934-range export includes the EOT-promoted range and is not the confirmed-output oracle; section 6.1.
- Distinguish normal EOT from an `INCOMPLETE_EOT` parser status: preserve that status and available bytes without
  manufacturing a complete packet or trusting stale payload fields. The local state patch corrects the ETMv3 defect.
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

Normalize exception metadata to architectural vector numbers, not protocol encodings or an IPSR sample.
Only the dedicated `exception` CSV type has the already-defined architectural-vector `index` contract. ETM protocol
`index` follows I-Sync/event selectors; retain normalized/raw exception details in notes until generic mapping is settled.
Reset is vector 1; exception-return/tail-chain markers alone do not identify the destination exception.
Read raw structured fields; OpenCSD passes them unchanged into generic `exception_number`. [O25], [O31]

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
SecureFault is outside M4/M7. Preserve raw code and event kind. Sources: IHI0014Q Table 7-11, pp. 319–320;
IHI0064H.a Table 6-13, pp. 268–269; DDI0403E.e pp. 517, 525. [A11], [A10], [A12]

## 4. Instruction execution classification

- Verify range instruction count, exclusive end and final size against code bytes. M4/M7 use mixed-width Thumb;
  neither PC bit zero nor range byte length establishes instruction count.
- A failed complete-range validation is an Error. Emit no PCs from that range; retain earlier confirmed ranges and
  apply the recovery/abort rules in section 3.2. Unavailable code follows the separate image-gap fallback contract.
- The execution classification describes condition and branch outcomes, not completion. Encode it in `value`
  using the new `0x00`, `0x01`, `0x03`, `0xFF` contract, with the opcode moved to `opcode`.
  Canceled/interrupted instruction facts remain separate events;
  no invented completed PC for a partially resumed instruction.
- Track IT state: ordinary taken branches leave an IT block; Armv7-M exception entry starts with ITSTATE=0.
  Exception return restores unknown IT state until evidence establishes it. Repeated unchanged context preserves state.
  Debug halt, lazy FP push and lockup are not handler-entry indications and do not by themselves clear IT state.
- Omitted Context-ID/VMID fields retain knowledge, including unknown. Gaps/unexplained context changes invalidate IT state.
- ETMv3 E/N normally reports passed/failed predicates; apply instruction-specific exceptions such as CBZ/CBNZ first.
  Use resolved endpoints after cancellation. ETMv4 interpretation also depends on enabled features. [A11], [A10]
- `last_executed` describes only the range endpoint. An N atom may mean branch not taken; it does not always mean an
  unexecuted instruction. A non-branch endpoint with `last_executed=1` alone does not prove an IT predicate. [O3], [A12]
- Use structured context and protocol fields. The prototype's display-string parser is not the production interface.

| `execution_basis` | Meaning |
| --- | --- |
| `unpredicated_path` | Known outside IT predication. |
| `conditional_branch_predicate` | Conditional branch result establishes its predicate. |
| `etmv3_atom_predicate` | Resolved E/N predicate after instruction-specific exceptions, including CBZ/CBNZ. |
| `IT_state_unavailable` | IT state cannot be reconstructed. |
| `IT_predicate_not_traced` | IT block known, predicate result absent from trace. |
| `CBZ_CBNZ_comparison` | Comparison executes even when the branch is not taken. |
| `IT_instruction` | IT instruction establishes the following block. |
| `branch_taken` | Observed taken branch establishes that instruction's predicate. |
| `IT_branch_predicate_failed` | Untaken branch in a known IT block has a failed predicate. |
| `missing_branch_outcome` | Branch outcome is unavailable. |
| `branch_predicate_context_unavailable` | Untaken branch without sufficient predicate context. |
| `nonbranch_last_flag_unqualified` | Endpoint flag alone cannot establish a non-branch predicate. |
| `predicate_analysis_profile_unqualified` | No qualified classifier for this profile/ISA. |

Do not infer missing predicate results from later register snapshots. Derive the taken-branch bit from the confirmed
instruction and trace outcome, not from the old textual `executed` classification alone. CBZ/CBNZ N outcomes use
`0x01`; a failed conditional-branch predicate uses `0x00`. Preserve unknown as `0xFF`, never as reserved `0x02`.
The previous reference comparison validated predicate classifications; it did not validate the new `0x01`/`0x03`
partition of executed instructions. Recompute and independently check that partition during migration.

## 5. OpenCSD restrictions and qualification risks

Details and reproducible defects: [Known OpenCSD issues](opencsd-issues.md).

| Area | Pinned-version result / consequence |
| --- | --- |
| Thumb instruction at image end | Four-byte fetch rejects complete Thumb-16; corrected by the local Thumb-fetch patch. |
| Memory-access cache | Can suppress valid short reads; disabled for the owned image provider. |
| ETMv3 cancellation | Local state patch corrects the packed-atom pending guard and cancellation queue state. |
| ETMv3 pending output at EOT | Local state patch withholds pending ranges/ERET and exposes structured EOT counts. |
| ETMv3 IRQ8 field | `cm_irq_n` is 24 instead of 8; normalize from the raw exception code. |
| ETMv3 truncated branch at EOT | State patch emits `INCOMPLETE_EOT` with original bytes and cleared stale fields. |
| ETMv3 exception metadata | Generic `EXCEPTION` omits the raw Cancel bit; preserve it through packet monitoring. |
| ETMv4 unresolved EOT state | Uncommitted P0 may be discarded without a count/identity; EOT is not completeness proof. |
| ETMv4 reset address | Generic return-address flag does not establish architectural validity for reset. |
| ETMv4 conditional non-branch trace | Parser recognizes it; full decoder rejects configuration with `HW_CFG_UNSUPP`. |
| Armv8.1-M branch-forward | Not qualified here; fixtures do not establish complete support. |
| Cortex-M23 / ETMv3 | Decoder checks `ARCH_V7`, core map selects `ARCH_V8`; qualification required. |

- [`OpenCSD-etmv3-state.patch`](../cmake/dependencies/OpenCSD-etmv3-state.patch) supplies the three ETMv3 corrections.
  The 12 dependency regressions cover packed/split cancellation, resolving lookahead, pending ranges and ERET,
  confirmed queues and callback WAIT at EOT, truncated packets, packet-only output and reset isolation.
  The CM4 hardware capture has no cancellation packet; its terminal EE leaves exactly one range unresolved.
  Synthetic canceling/noncanceling continuations distinguish those outcomes without claiming what happened after
  the real capture ended. [O31]
- The Thumb-fetch correction covers ETMv3, ETMv4 and PTM fetch sites, including shared ETE source-address code.
  It does not establish ETE qualification or replace ELF/HEX import and end-to-end instruction-output tests.
- The M7 reference has conditional non-branch tracing disabled; absent IT predicate results remain `unknown`.
  Enabling it requires a decoder that supports the configuration; changing archived metadata cannot recover results.
- Additional cores, security/dynamic mappings and protocol revisions need separate qualification. Unsupported features
  must remain explicit; packet-parser support is not full instruction-decoder support. [O1], [O8], [O13], [O25], [O28]

## 6. Evidence and acceptance criteria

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
- Fresh patched host callbacks reproduce both sources at input chunk sizes 16 and 65,536, with the M4 unresolved-tail
  correction applied. Product CLI runs additionally validate the AXF reader.

#### Prepared ctrace reference inputs

Preserve the original RAW, AXF/BIN, JSON metadata and archived exports in the external reference workspace.
Checked-in [replay metadata and copy instructions](examples/README.md) create isolated directories with
byte-identical RAW/AXF copies and the implemented metadata contract.

| Reference input | Target core / type | Stream | Target image entry |
| --- | --- | --- | --- |
| M7 | `core: CM7`, `type: etmv4` | `0x12` | `{file: InstructionTrace.axf, type: elf}` |
| M4 | `core: CM4`, `type: etmv3` | `0x22` | `{file: InstructionTrace.axf, type: elf}` |

The M7 system has one processor: omit `pname` and use `ref: instructions`. The STM32H747 M4 capture has one recorded
source but comes from a multi-processor system: add `pname: CM4` to its image, capabilities and references, plus any
nonempty disable group, and use `ref: CM4/instructions`. A single recorded stream does not make the system single-core.
Both examples use an empty `ctrace-disable`; full active writes establish the required RW decoder values. Populate
capabilities from archived identification values and prefixed RW `regs` from the actual capture setup.
The JSON metadata records the captured register values. Preserve M7 `TRCCONFIGR=1`;
enabling return-stack compression in metadata cannot retroactively change the captured protocol. Use only the matching
`InstructionTrace.axf`; M4 `Boot_CM7.axf` is bootstrap code for another processor.

Run each directory with `ctrace <input-directory> --csv --channel TB`, then
`--csv --channel TB --etm-output packets`. These produce `capture.TB.instructions.csv` and `capture.TB.packets.csv`.
The current CLI does not accept `--instructions` or `ranges`.

After the separate output migration, run image-backed `pc` and `--instructions packets` in separate working directories;
both will produce `capture.TB.csv`. If ranges is retained, add a third isolated run using `--instructions ranges`.
Discovery remains nonrecursive. [C18]

Run without `--crc`; no missing-checksum diagnostic is expected. Fixture SHA-256 checks establish test provenance,
not a new runtime checksum requirement. These are two single-source hardware captures; additionally qualify
multi-processor routing with explicit names and different code bytes mapped at the same address.

#### Expected results for the two RAW files

The reconstruction checks passed with the previous interface on 2026-11-10/11. Their semantic sequences remain
regression oracles; filenames, columns, protocol names and execution encoding must be migrated and checked afresh.
The former textual execution state does not by itself supply the new taken-branch bit. This evidence does not establish
new-interface, full CI or additional-profile qualification.
Both RAW files are 4,096-byte memory-aligned inputs with an initial unsynchronized prefix and later usable synchronization.
With the matching AXF, neither should encounter an image gap, invalid/incomplete packet or global abort.
Both references must exit zero in `pc` and `packets`. The table and reconstruction annotations below apply
only to image-backed `pc` and, if retained, equivalent confirmed ranges/status in `ranges`.
`packets` preserves the observed packet sequence and parser status without asserting pending reconstruction state.

| Reference | Required instruction result | Required completion |
| --- | --- | --- |
| M7 | 3,809 positions from 1,076 ranges; exact instruction sequence. | Terminal discontinuity, nonfailing Info. |
| M4 | 7,933 confirmed positions; exact instruction sequence. | One unresolved terminal range, nonfailing Info. |

- M7's PC/opcode/width/execution/basis sequence matches the reference. Its packet tail is DebugHalt, COMMIT, DISCARD;
  the instruction output retains the DebugHalt event, `no_sync` with the discard reason, and `eo_trace`, plus one
  discontinuity CLI Info. Do not add COMMIT/DISCARD packet rows to image-covered instruction output solely for this test.
- M7 classification must retain the semantic groups: 3,531 executed, 145 condition-failed and 133 unknown positions.
  Map failed/unknown to `0x00`/`0xFF`; independently determine the `0x01`/`0x03` split of the executed group.
  The unknown reasons are one unavailable initial IT state and 132 untraced IT predicates. Check the absence of generic
  `TRACE_ON`: successful synchronization must not depend on that element being present.
- M4's historical export has 7,934 single-instruction ranges. Exclude only its final range occurrence
  `[0x08100e34, 0x08100e36)` at decoder position 4,071 (`sequence=8095` in `capture.decoded.csv`), not all matching PCs.
  Preserve earlier confirmed output from the same packet origin. The instruction-mode `eo_trace` must carry
  `unresolved=1`, `unresolved_reason=etmv3_cancel_lookahead_missing` and `pending_ranges=1`.
  The final complete P-header `88` (EE) remains in packet output without pending-range annotations.
  Neither the packet nor the unresolved reconstruction is `INCOMPLETE_EOT`.
- Independent M4 comparison reconstructs expected opcodes from the archived BIN and range boundaries. It confirms
  7,418 executed and 515 condition-failed positions. All 499 CBZ/CBNZ comparisons execute; the 238 N outcomes require
  `0x01`, not `0x00`. Check other taken/not-taken cases independently before asserting new execution-code parity.
- Preserve every archived packet class, byte sequence, length and order: 2,653 M4 and 1,267 M7 protocol packets.
  Compare protocol enums and bytes, not obsolete lowercase spellings or former column positions. A future multi-event
  row-expansion rule must preserve the distinction between physical packet counts and output row counts.
  Independent byte checks verify 1,719 M4 P-header and 453 M7 atom payloads; 78 M4 and 37 M7 generic exceptions
  retain their expected normalized architectural entries or non-entry kinds.
- Confirm AXF/BIN code-byte parity as required in section 2. M7's existing LLVM validation checks BIN bytes and
  instruction boundaries within decoder-provided ranges; it does not validate AXF import or independently prove
  trace control flow/predication. Neither reference qualifies general ELF/HEX layouts or multiple sources by itself.
- Product `CodeImageProvider` import was compared against every corresponding archived BIN byte in its executable
  regions, not just visited PCs: M4 11,324 bytes and M7 45,772 bytes, one merged region each, with no differences.
  Output and reference SHA-256 values were retained with the local comparison report; original bundles were unchanged.

### 6.2 Production qualification

YAML metadata support passed a native macOS arm64 Debug build and all seven ctrace CTest entries on 2026-11-24:
782 unit cases (776 passed, six platform skips) and 63 integration cases. The current metadata tests cover:

| Area | Verified behavior |
| --- | --- |
| YAML shapes | Capabilities, register values/masks, flat image fields and scalar/list packet selectors. |
| Decoder configuration | Required RO values, core/protocol checks, ordered masked writes and Trace-ID conflicts. |
| Processor binding | Unnamed single processor, explicit multi-processor names, image isolation and route collisions. |
| Setup identities | Retain active processor identities even when their setup fields are otherwise unconsumed. |
| Reference aggregation | One decoder for compatible refs; retain packet/index selectors and DWT start/stop conditions. |
| Trace halt metadata | Configure an ETM source without instruction setup; include trigger-reference writes. |
| Images | Relative paths, mixed ELF/HEX imports, matching overlaps, conflicting bytes and unchanged CRC selection. |

On 2026-11-23, all four replays using the checked-in YAML examples exited zero without warnings or errors.
The M7's 3,809 instruction
positions match the archived PC/opcode/execution/basis sequence. The M4's 7,933 confirmed positions match the archived
PCs and BIN-derived opcodes, with the established CBZ/CBNZ execution correction and unresolved tail exclusion.
Packet bytes, sizes and source order match all 1,267 M7 and 2,653 M4 protocol packets. Terminal M7 DISCARD and the M4's
one unresolved range retain their nonfailing diagnostics and output state. The archived RAW and image files are unchanged.
See the [replay validation summary](examples/README.md#validation) for the retained scope and output counts.

These runs use `--etm-output` and the implemented CSV schemas. They validate YAML metadata with the current
decoder, not the proposed CLI/CSV migration. Linux and the remote CI matrix were not rerun for this change; no new
cross-platform or coverage qualification is claimed.

Focused dependency, mapper, image, classifier, spool, adapter and output tests also provide historical decoder evidence.
The following results describe the source validated on those dates, not the current revision.
On 2026-11-11, source-local recovery and all seven OpenCSD patches passed all seven native macOS
arm64 Release CTest entries: 771 unit cases (765 passed, six platform skips) and 63 integration cases.
Linux aarch64 Debug with GCC 13.3.0 passed all 771 unit cases, 63 integration cases, the seven standard CTest entries
and the separate pinned Babeltrace `2.0.5-3build2` consumer gate. Source-line coverage for `tools/ctrace/src` is
100% (9,585/9,585); branch coverage is 11,076/12,421 and is not claimed as 100%.
The 216 source, test, fixture, CMake and patch files matched the two validation snapshots. Four prepared-reference runs
using `instructions`/`packets` exited zero and passed independent instruction, packet and image-byte comparisons.
Those results do not qualify the current source or the proposed CLI/CSV contract.
Recovery tests use real malformed packets, commit overrun, return-stack exhaustion and range-limit failures,
repeated source resets, complete synchronization gates, unaffected ETM/ITM sources and file-backed replay.
M4 regressions prevent malformed branches from confirming pending PCs and keep invalid trace modes out of the full
decoder. EOF tests preserve healthy ETM completion and buffered ITM events while retaining the damaged source's Error.
Unknown/missing error sources, mismatched EOF evidence, WAIT and hard fatal responses cannot release provisional output.
Fresh application and repeated patch detection passed with dependency source byte-identical to the tested build.
Successful resynchronization retained a failing CLI status; both diagnostic styles distinguished resumed and unresolved
recovery. These behaviors are migration regressions, not reasons to retain incompatible output columns.
The scenario list below includes the remaining output migration acceptance work and decoder regressions.
Output implementation and validation, the full platform CI matrix and release qualification remain open.
Passing references and historical source-line coverage are not blanket evidence for every row or protocol profile.
Cover both required profiles and vary input chunk boundaries where applicable.
Each test checks exact records and source order, packet bytes/association, diagnostics and exit status.

Focused failure tests cover callback spool-creation failures, partial writes, flush/read/close failures,
corrupt record and field lengths, and replay stopping before an unreadable middle segment. A real temporary-file
creation failure is exercised with a scoped POSIX descriptor limit, including restoration before exception propagation.
Multi-source tests retain the primary replay/output failure and continue the other source. Secondary cleanup errors
keep source attribution; a further diagnostic-writer failure never replaces the primary error or interrupts remaining
cleanup. These storage tests complement the protocol recovery tests described above.

| Scenario | Required evidence |
| --- | --- |
| `ctrace-caps` and core/protocol binding | Correct RO/RW mapping; reject unknown or incompatible combinations. |
| RW baseline and masked writes | Same effective setup as capture; unknown required bits remain errors. |
| Single-/multi-processor metadata | Omitted versus explicit names; unambiguous capability/image/reference binding. |
| Flat image inventory | Per-file type/path; checked mixed-format merging; missing-image output change still pending. |
| Several refs per ETM stream | One decoder, all start/stop/halt/timing writes, independent loopback identities. |
| `--instructions` / selection / CRC | Mode validation; agreed selected-source rule; exact one-file CRC counting. |
| Shared CSV and filename | Ten columns for all inputs/modes; no suffix; update consumers and ITM/DWT regressions. |
| Instruction execution encoding | Correct `opcode`, `0x00/01/03/FF`; no reserved `0x02`; branch-bit oracle. |
| `ranges` decision | Implement/test output or defer explicitly in the shared release contract. |
| Protocol packet selectors | Exact names; I-Sync reason and event-number mapping, including multiple event bits. |
| Start/stop/halt loopback | Scalar/list selectors; all matches; retention without duplication in `pc`/`ranges`. |
| Tracehalt-only source | ETM/decoder active; settle image requirement; qualify event-only synchronization/EOF. |
| Sink trigger | No stream ID; correct origin; no fabricated sink trigger from an inline ETM event. |
| Capture base/timing presets | Return-stack on for new ETMv4 captures; conditional trace off; distinct clock domains. |
| Prepared M4/M7 AXF inputs | Section 6.1 semantic sequences, completion and AXF/BIN parity. |
| ETMv3 tail and resolving/canceling continuations | Only confirmed results; faithful packets. |
| Terminal M7 DISCARD | Prefix retained, nonfailing Info; no missing-sync error or abort. |
| Valid prefix, image gap, then reconstruction | Prefix retained; PCs resume only with code and decoder state. |
| Multiple ranges and a gap sharing one packet origin | Packet emitted once after generic rows; accurate `partial=1`. |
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

Use different code bytes at the same addresses for the two-source case. Missing images must fail `pc`/`ranges`, while
`packets` opens no images. Separately test recovery from an image gap; absent code alone does not validate resumption.
Inject failures at spool creation/write/flush/read/close and CSV write/close, including abort-marker publication.
Exercise an unreadable middle spool segment: no later source records may silently bridge it. Repeat fatal-abort tests
with type/stream filters; data rows obey selection and the single global abort marker remains visible.
Exercise ETMv3 pending ranges and exception-return markers, as well as confirmed output buffered until EOT;
only the unresolved elements are withheld. Use the real M4 terminal EE and clearly labeled synthetic continuations:
a following noncanceling packet confirms its tail, while a canceling exception removes it. Keep the original RAW unchanged;
synthetic extensions are decoder tests, not evidence of what happened on the board. Compare packing/chunk variants.
Cancellation, pending-EOT and ETMv3 truncation regressions run against the local dependency corrections in section 5.

## Appendix A. Trace representations

| Representation | Meaning |
| --- | --- |
| Architectural elements | ETMv4 P0: atoms, exceptions, Q, M-profile returns; other elements: state/resolution. |
| Protocol packets | Encodings of elements, potentially several per packet; Appendix B. |
| OpenCSD generic elements | Decoded ranges, events and status; mapped in the CSV specification. |
| Instruction rows | Image-backed expansion of complete generic ranges, with qualified predication. |

ETMv4 element groups: IHI0064H.a Figure 2-3, p. 34. [A10]
One protocol packet is not one range or one instruction; packet names do not imply instruction execution.

## Appendix B. CSV types and packet names

### B.1 Trace types

| Family or output | Target CSV `type` | Scope |
| --- | --- | --- |
| ITM / DWT | `itm`, `dwt` | Existing software/data trace. |
| Profiling and PMU | `event`, `pmu` | Existing categories; do not reuse for ETM event packets. |
| Exceptions / samples | `exception`, `pcsample` | Existing category meanings. |
| Timing / errors | `global_ts`, `overflow`, `error` | Existing categories. |
| ETMv3 / ETMv4 | `etmv3`, `etmv4` | Lowercase protocol types in both YAML and CSV. |
| Trace-sink trigger | `trigger` | No individual source stream. |
| Input annotations | `info` | Existing local ctrace skipped-byte extension, not a type selector. |

The supplied comparison does not add PTM, ETE or STM to the public selectors. Minor ETM revisions are capabilities,
not extra type values. DWT records still travel through an ITM decoder. Broader parser enum coverage does not establish
full-decoder support for another core, revision or feature. [O1], [O6], [toolbox-etm]

### B.2 Packet inventory

Protocol names follow the pinned OpenCSD `packetTypeName` spelling. Avoid lowercase aliases and preserve the `I_`
prefix on ETMv4 instruction-stream packets. The implementation maps enums directly; the display methods are a naming
reference, not a parseable runtime interface. [O32], [O33]

| Role | ETMv3 | ETMv4 |
| --- | --- | --- |
| Alignment synchronization | `A_SYNC` | `I_ASYNC` |
| Timestamp | `TIMESTAMP` | `I_TIMESTAMP` |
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
| `P_HDR` | Atoms; retain the actual P-header format in structured notes. |
| `CYCLE_COUNT` | Cycle-count packet where supported/configured. |
| `TRIGGER` | Inline trigger; its stream identifies the source. |
| `CONTEXT_ID`, `VMID` | Context updates; VMID depends on ETMv3.5 support. |
| `EXCEPTION_EXIT` | Exception-return indication. |

Data-trace classes and internal exception markers are not thereby qualified for M4 instruction decoding. Preserve the
raw exception code and cancellation fields independently of their eventual public generic-record mapping. [O12], [O14]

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
| `I_EVENT` | Event mask in the native packet; public index needs event-number mapping. |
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
source-address, transaction and PE-reset entries likewise remain outside scope. [O1], [O10], [O28], [A10]

### B.3 Parser status and generic records

Parser status is not an on-wire packet. Retain its reason and source bytes without inventing fields from stale payload.
The previous lowercase status names and normalized generic names are not specified by the toolbox comparison.
The pin exposes these naming details, which must be resolved explicitly in the public mapper:

| Status | ETMv3 display name | ETMv4 display name |
| --- | --- | --- |
| Awaiting synchronization | `NOTSYNC` | `I_NOT_SYNC` |
| Incomplete EOF packet | `INCOMPLETE_EOT.` (including the pin's trailing period). | `I_INCOMPLETE_EOT` |
| Invalid sequence | `BAD_SEQUENCE` | `I_BAD_SEQUENCE` |
| Invalid trace mode | `BAD_TRACEMODE` | `I_BAD_TRACEMODE` |
| Reserved packet/configuration | Reserved falls through to default `I_RESERVED`. | `I_RESERVED`, `I_RESERVED_CFG` |

Choose and document any public normalization rather than accidentally inheriting a display typo. `NOERROR`/
`I_NO_ERR_TYPE` are sentinels; `BRANCH_OR_BYPASS_EOT` and `I_EXTENSION` are internal dispatch states, not exported
protocol classes. Generic `INSTRUCTION`, `instr_range`, `no_sync`, `eo_trace` and related names used in this document
are internal record identifiers pending the shared CSV mapping decision. [O32], [O33]

The existing correctness rules remain mandatory through that naming change:

- The ETMv3 state patch reports true incomplete EOF status and clears stale fields; preserve original bytes.
- Awaiting initial sync is not an immediate Error while later synchronization is possible. At EOF distinguish a source
  with no bytes from a nonempty source that never achieved usable sync.
- A complete final packet awaiting cancellation resolution remains complete. Withhold pending reconstruction and
  annotate terminal state; do not rename it as an incomplete protocol packet.
- Malformed/incomplete/reserved packets produce source-attributed Error impact. Recovery cannot clear that impact.
- Valid DISCARD/NO_SYNC is a nonfailing discontinuity after prior synchronization. Retain confirmed output; it does not
  require a later sync or prove failure to synchronize initially.
- Keep source-local terminal isolation and input-fatal precedence as specified in section 3.2.

## Sources

OpenCSD links identify the inspected pin; architecture editions/pages are stated at each use.

[O1]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/README.md
[O2]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/docs/prog_guide/prog_guide_main.md
[O3]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/docs/prog_guide/prog_guide_generic_pkts.md
[O6]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/ocsd_lib_dcd_register.cpp
[O8]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/include/opencsd/etmv3/trc_cmp_cfg_etmv3.h
[O10]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/include/opencsd/etmv4/trc_pkt_types_etmv4.h
[O12]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/etmv3/trc_pkt_proc_etmv3_impl.cpp
[O13]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/trc_core_arch_map.cpp
[O14]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/include/opencsd/etmv3/trc_pkt_types_etmv3.h
[O17]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/include/opencsd/trc_gen_elem_types.h
[O19]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/mem_acc/trc_mem_acc_mapper.cpp
[O23]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/include/mem_acc/trc_mem_acc_cache.h
[O24]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/mem_acc/trc_mem_acc_cache.cpp
[O25]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/etmv4/trc_pkt_decode_etmv4i.cpp
[O26]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/include/opencsd/c_api/opencsd_c_api.h
[O27]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/include/common/trc_pkt_decode_base.h
[O28]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/etmv4/trc_pkt_proc_etmv4i.cpp

[A10]: https://documentation-service.arm.com/static/60017fbb3f22832ff1d6872b
[A11]: https://documentation-service.arm.com/static/5f90158b4966cd7c95fd5b5e
[A12]: https://documentation-service.arm.com/static/606dc36485368c4c2b1bf62f

[E1]: https://gabi.xinuos.com/elf/07-pheader.html
[E2]: https://github.com/ARM-software/abi-aa/blob/main/aaelf32/aaelf32.rst
[E4]: https://gabi.xinuos.com/elf/03-sheader.html
[E6]: https://developer.arm.com/documentation/100070/0612

[H1]: https://www.keil.com/support/docs/1584/default.htm
[H2]: https://onlinedocs.microchip.com/oxy/GUID-C3F66E96-7CDD-47A0-9AB7-9068BADB46C0-en-US-4/GUID-DF9E479D-6BA8-49E3-A2A5-997BBA49D34D.html

[I1]: https://docs.python.org/3/library/zlib.html#zlib.crc32

[C4]: ../src/tracerun/CtraceRunMeta.cpp
[C10]: ../src/model/TraceSelection.h
[C11]: ../src/output/csv/CsvRowMapper.cpp
[C13]: ../src/tracerun/YmlTraceRunConfigReader.cpp
[C16]: ../src/tracerun/CtraceRunMeta.h
[C17]: constraints.md#observable-behavior-and-output-safety
[C18]: ../src/tracerun/TraceRunDiscovery.cpp

[O30]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/include/opencsd/c_api/ocsd_c_api_types.h
[O31]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/etmv3/trc_pkt_decode_etmv3.cpp

[O32]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/etmv3/trc_pkt_elem_etmv3.cpp
[O33]: https://github.com/Linaro/OpenCSD/blob/59f15320637ce6e510604e7bed550d7ad109d15d/decoder/source/etmv4/trc_pkt_elem_etmv4i.cpp
