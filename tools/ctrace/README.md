# ctrace

`ctrace` converts CMSIS Cortex-M trace captures into outputs that can be inspected or processed by other tools. It
combines a `<solution-set>.ctrace-run.yml` description with matching raw trace files from one trace directory.
The [architecture description](docs/architecture.md) documents the supported feature profile and internal design.

## Usage

```text
ctrace <trace-dir> [options]

  -t, --target <name>       Process one solution set; otherwise process all
  -c, --channel <name>      Select one input channel; repeat to select several
      --csv                 Generate CSV output
      --ctf                 Generate CTF and Trace Compass XML output
  -a, --all                 Generate all output formats
      --type <type ...>     Select event types
      --stream <id ...>     Select streams (0 for unformatted; ATB IDs 1 to 111)
      --instructions <mode> ETM CSV mode: pc (default) or packets
  -v, --verbose             Show detailed CLI diagnostics and run information
  -h, --help                Print command-line help
  -V, --version             Print the version
```

Values for `--type` and `--stream` are space-separated, so place the trace directory before these multi-value options.
If the directory follows them, terminate option parsing explicitly, for example
`ctrace --type itm dwt -- .trace`. With no output option, `ctrace` validates and decodes the capture without writing
output files. Run `ctrace --help` for the current option details.

`--channel` selects exact, case-sensitive names (`SWO`, `TB`, `TB_<name>`). Repeat it for multiple channels,
e.g. `ctrace .trace --all -c SWO -c TB_ETB_0`; duplicates are ignored. Default: all supported channels.
`TB` selects only the unnamed buffer; `--type` and `--stream` filter events within the selected inputs.

Normal CLI diagnostics use the same compact trace messages as CSV. Add `--verbose` (or `-v`) to include detailed
reasons, raw positions with bounded inspection windows, native decoder codes, packet previews and technical run
information on stderr. This option does not change CSV or CTF output, event selection or the exit status.

## Trace directory

Input and output files share a solution-set base name:

```text
.trace/
  Board.ctrace-run.yml
  Board.SWO.raw
```

For `ctrace .trace --target Board --all`, the supported input produces:

```text
.trace/
  Board.SWO.csv
  Board.SWO.ctf/
    metadata
    stream_0
  Board.traceanalysis.xml     # graphical views from eligible completed CTF bundles
```

Discovery processes selected `Board.SWO.raw`, `Board.TB.raw`, and `Board.TB_<name>.raw` inputs independently,
one after another. `--target Board` selects the solution set; `--channel` further restricts its inputs. Each input gets
its own CSV and CTF bundle, using `<solution-set>.<channel>` as their common base name.
CTF uses
this channel-qualified name even for a single input; older `Board.ctf` bundles are neither reused nor removed.
The [CTF profile](docs/ctf-format.md#files-and-common-structure) records the required specification alignment.

Trace references use `index:` for ITM channel and DWT comparator numbers, as a scalar or array. The YAML reader
ignores fields it does not consume. The fifth CSV column is `index` for all inputs.

One optional `Board.traceanalysis.xml` collects graphical views from all eligible CTF bundles completed for that
target in the current invocation. Each contributing bundle must retain exactly one clock domain. A multi-clock bundle
remains valid CTF but is omitted from the XML with a warning. Independent single-clock bundles can contribute together;
their clock UUIDs keep sources separate without synchronizing or rebasing their timestamps. No old per-channel XML
files are migrated or deleted. An XML failure leaves completed CSV and CTF outputs intact.

With `--channel`, sets without matches are skipped and their outputs preserved. Each requested channel must exist
in at least one selected set; otherwise ctrace returns `1` after processing available matches. Excluded CSV/CTF
files remain untouched and are omitted from regenerated XML.

Without a format declaration, each SWO input defaults to unformatted ITM and each TB or named-TB input defaults to
formatted CoreSight. Missing or null `trace-format` uses these channel-based defaults; an explicit value overrides
the format for every supported input in that trace-run:

```yaml
ctrace-run:
  trace-format: formatted  # formatted or unformatted
  # ctrace-setup and ctrace-refs follow here
```

This optional, ctrace-private provisional field does not select a file. The channel-based default is a heuristic, not
byte-content detection. Formatted input currently requires complete 16-byte
memory-aligned CoreSight frames; there is no public `trace-framing` field yet. See the
[constraints](docs/constraints.md) for the full discovery, routing, and
compatibility contract.

Event Recorder (`Board.ER.raw`) remains unsupported: unfiltered discovery skips it with a warning, and `--channel ER`
is rejected. Without a channel filter, a solution set without a supported input reports an error.
A failure in one input leaves the remaining inputs and solution sets available for processing;
the command returns non-zero if any input fails. This also applies when validating without output options.

## Instruction trace

Formatted input supports Cortex-M4 ETMv3.5 and Cortex-M7 ETMv4.0 instruction trace. Each `type: etmv3` or `type: etmv4`
reference declares its ATB `stream`; `ctrace-caps` provides the processor's `core` and read-only identification registers.
Include `ctrace-disable:` even when there are no disable writes. The decoder applies those writes first, then active
reference writes in file order, including register masks. Unknown required register bits are errors.
Compatible references for one stream share a decoder. The reader checks `packet` and `index` against the protocol
and the [start, stop or halt condition](test/data/README.md#etm-conditions). DWT conditions without `stream`
program comparators without requiring an ITM stream. Sink `trigger` references omit both `stream` and `index`.

`ctrace-images` is a flat list of `{file, type, pname}` entries, with `type: elf` or `type: hex` and paths relative to
the trace-run file. Omit `pname` for a single processor; use explicit matching names for multiple processors.
See the [replay examples](docs/examples/README.md) for metadata using the archived M4/M7 captures.

### Selecting ETM output

```bash
ctrace .trace --target Board --channel TB --csv
ctrace .trace --target Board --channel TB --csv --instructions packets
ctrace .trace --csv --type itm
ctrace .trace --csv --type global_ts --stream 18
ctrace .trace --csv --type trigger
```

Both modes write `<set>.<channel>.csv`. Use separate directories to keep both results.
Explicit `--instructions` requires `--csv` or `--all`. All CSV files use the same header.

```csv
cycles,stream,type,packet,index,value,pc,address,opcode,note
```

- `pc` (default) writes one row per confirmed instruction. Only `stream`, `type`, `value`, `pc` and `opcode`
  are populated. The `opcode` preserves instruction width.
  The `value` is `0x00` for a failed condition, `0x01` for execution without a taken branch,
  `0x03` for a taken branch and `0xFF` for unknown execution.
- `packets` uses the OpenCSD packet names and opens no images. In both modes, routine ETM rows leave `note` empty.
  Short notes flag gaps, synchronization loss or incomplete reconstruction. Raw bytes and decoder fields stay internal.
- `--type itm` skips ETM decoding in a mixed capture. Only selected instruction sources in `pc` mode
  require images. A missing or invalid image fails the input before CSV creation. For a gap within a
  loaded image, ctrace keeps confirmed instructions, emits packets for the gap and resumes at known code.
- `--type error` and `--type overflow` preserve the chosen decoder mode. Without output switches,
  ctrace validates every configured source of the selected inputs in default mode regardless of event filters.
- Event-only sources, timestamps alone and trigger requests alone use the packet decoder without images.
  A complete ETM timestamp produces the protocol row followed by `global_ts` with decimal ticks and the same
  stream. In `pc` mode, local deltas use separate `CYCLE_COUNT` rows.
- `--type trigger` selects streamless ETM halt requests matched through `ctrace-refs`. Any explicit stream
  filter excludes them. A short note identifies the requesting ETM and stream. In `pc` mode each set `I_EVENT`
  bit gets its own event index. Packet mode preserves the mask.

See the [conversion contract](docs/instruction-trace-design.md#2-conversion-contract) for details.

Qualified malformed-packet and decode-state errors reset only the affected ETM source. Confirmed instructions and
other sources remain available; reconstruction resumes after complete source synchronization. The error still makes
the invocation return nonzero, including when output filters hide its rows. Unsupported configurations, operational
memory/interface errors and unrecoverable decoder failures abort that input. An incomplete ETM packet at EOF ends
only its source with Error; healthy sources finish normally and the CLI still returns nonzero. Image gaps continue
to use the nonfatal packet fallback above. See the
[recovery contract](docs/instruction-trace-design.md#source-local-recovery) for the supported error families.

ETM and trigger output is CSV-only. Selecting ETM for CTF reports an error. With `--all`, valid CSV can still
complete. Filtering a mixed capture to ITM/DWT keeps the existing CTF profile.

ELF/AXF import accepts little-endian Arm ELF32 executables with file-backed executable sections at their execution
addresses. Intel HEX import preserves its explicit address ranges. Images are owned in memory; holes remain unmapped,
and conflicting overlaps are errors. ELF and HEX files for one processor share the same checked address map.
Binary `.bin` images are not runtime inputs.

A complete ETMv3 packet can leave reconstruction awaiting cancellation lookahead at EOF. Confirmed instructions
remain, the `EO_TRACE` row records the known pending state, and CLI reports nonfailing Info. A valid terminal
ETMv4 DISCARD likewise retains the confirmed prefix and reports a nonfailing discontinuity. Neither condition is
an incomplete protocol packet or a fabricated instruction outcome.

## Incomplete captures

Formatted input accounts for payload skipped because its source ID is missing, NULL, reserved, or unconfigured,
and for initial protocol bytes skipped while seeking hardware synchronization. Each accounting record is CLI Info and a
CSV `info` row, retained regardless of type or stream filters. `info` is an input annotation, not a new `--type`
selector. The row has no time; `stream` contains the observed formatter ID, including `0` or `127`, or is empty when
no ID is known. These observations do not create decoded routes.

The note counts **deformatted payload bytes**, not formatter control bytes or differences between raw offsets.
CSV and normal CLI use `N bytes skipped: reason`; `--verbose` also reports the first formatter output group's raw offset.
No raw bytes are rewritten and no synchronization is invented.
Before synchronization, the skipped bytes cannot be classified as ITM software packets or DWT hardware packets
(including exception trace), so the CSV note uses `N bytes skipped: no SYNC`.
This accounting covers formatter skips and initial ITM synchronization, not every possible decoder-recovery loss.

If a configured formatted route receives bytes but never reaches usable synchronization for its protocol, ctrace reports
an Error at end of input and exits non-zero. Completed diagnostic and decoded outputs are retained, including data
from healthy routes. Continuing past an unassigned prefix therefore does not guarantee decodable payload.

A fatal OpenCSD error, including a framing error, aborts decoding and returns a non-zero status. A CSV output that
has already started retains the previously committed rows and ends with a global `type=error` row. Its `note` starts
with `Decode aborted; trace incomplete` and adds a compact structured cause when available;
all other fields are empty. Normal CLI uses the same message; `--verbose` adds the processed-byte count and detailed
abort reason. This final record describes the entire input,
so it bypasses both `--type` and `--stream`. The incomplete CTF bundle is removed
and contributes no views to the target XML; completed bundles from other inputs remain eligible. A failure before
CSV starts creates no CSV, and a CSV write or close failure still
removes the unreliable file. Preserving partial CSV with this global marker is an explicit ctrace contract; the
published CSV specification does not define fatal-abort handling.

## Packet diagnostics

CLI diagnostics from active decoders remain visible regardless of CSV filters. Ordinary route-bound CSV warnings
and errors follow `--stream` and `--type`. Use `--type dwt error` to retain DWT data and diagnostics for the
selected streams. Use `--type dwt` for DWT data alone. The global fatal-abort record described above is the exception.
The [published CSV specification](https://open-cmsis-pack.github.io/cmsis-toolbox/Experimental-Features/#csv-format)
defines `error` and its free-text `note`, but no `warning` type or severity column; ctrace adds neither.

CSV diagnostic notes and normal CLI messages state what happened, retaining the cause and meaningful byte counts.
They omit raw positions, intervals, native error/response codes and packet data. The captured SWO errors produce

```csv
cycles,stream,type,packet,index,value,pc,address,opcode,note
29249610,,error,,,,,,,Invalid ITM packet sequence
29249610,,error,,,,,,,2179 raw bytes without usable ITM packets
39449474,,error,,,,,,,Incomplete ITM packet at EOF
```

Normal CLI adds severity and input/stream identity so diagnostics can be attributed across inputs. `--verbose`
additionally shows native OpenCSD details, the structured `raw_offset` and known recovery timestamps. Raw positions
are zero-based byte offsets in the original input file. `position_kind=exact` identifies an unformatted location,
`formatter_hint` a formatted source-position group, and `input_progress` a progress boundary rather than a packet start.
`read_offset` and `read_length` identify an inspection window of at most 128 bytes, with nearby context and clipping
at the file boundaries. Formatted windows start at a 16-byte frame boundary. For example, a window with `read_offset=0`
and `read_length=64` can be inspected with `xxd -g 1 -s 0 -l 64 capture.SWO.raw`. This is a hex-inspection window;
independent decoding may require earlier synchronization and decoder state.

When the raw-packet callback identifies the failing packet, the verbose CLI diagnostic also
includes `packet=ASYNC, packet_size=2, packet_bytes=[00 fe], packet_bytes_truncated=false`, for example. Sizes count
bytes; previews contain at most 16 bytes, with `packet_bytes_truncated=true` when shortened. Unavailable bytes use
`packet_bytes=unavailable`; this remains distinct from an empty packet. Incomplete packets
at end of input receive the same context even when OpenCSD reports them only
through the packet monitor, without a logger error.

For formatted input, the reported raw index can identify a deformatter output
group rather than the exact physical position of the failing byte. `packet_bytes_kind=deformatted` identifies ITM
payload bytes that need not be contiguous in the file; unformatted previews use `packet_bytes_kind=file`. A recovery
message distinguishes a later hardware SYNC from reaching end of input without resynchronization. Compact wording
reports `N raw bytes affected`; `--verbose` also gives the raw interval and synchronization position. The interval
includes formatter control and potentially other routes: its length is not a count of
zero bytes or discarded ITM payload bytes. `raw_end` is exclusive; unknown `previous_sync_offset` and
`next_sync_offset` values are explicitly `unknown`. Errors still make the invocation
fail even when decoding resumes and completed outputs are retained.

Overflow warnings remain aggregated once per route: `Trace overflow; timestamp discontinuity`, followed by
`N more occurred` when needed. `--verbose` also reports the first known timestamp, first and last raw positions,
up to three sample positions and the number of omitted samples. Overflow alone does not make the command fail.

Each input emits a verbose-only inspection Info with `input_path` (absolute path), `input_size` (bytes), effective
`format`, `framing`, selected `config`, `ctrace_version`, `offset_unit=byte` and `offset_base=0`. Configuration selection,
trace-run metadata, prescalers and processing statistics also appear only with `--verbose`; byte-skip information,
warnings and errors remain visible normally. File and configuration failures retain the file, field and cause needed
to act on them in either mode.

The input size is measured from the retained file handle during preflight. The absolute path keeps symbolic links
and `..` intact.

CSV diagnostic notes and default CLI wording intentionally change. Consumers that compare complete diagnostic
strings must update those expectations. ITM/DWT payloads retain their widths and use the shared CSV header.
Use `type` and `stream` for selection and `--verbose` for full diagnostic context.
Internal message IDs are not additional CSV fields.
See the [message-system design](docs/message-system-design.md) for catalog and parameter handling.

## Build and test

Initialize all dependencies and configure the repository from its root:

```bash
git submodule update --init --recursive
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build --target ctrace CtraceUnitTests CtraceIntegTests
```

Run the GoogleTest unit and integration suites plus the executable smoke tests:

```bash
ctest --test-dir build -C Debug -R '^(CtraceUnitTests|CtraceIntegTests|CtraceFixtureIntegrity|ctrace-)'
```

On native Linux, installing exactly Babeltrace `2.0.5` before configuration
also registers the external consumer gate:

```bash
ctest --test-dir build -C Debug --no-tests=error -L '^linux-consumer$'
```

CI installs the pinned consumer and treats a missing labelled test as a
failure. The separate versioned Trace Compass acceptance record is documented
with the [integration tests](test/integration/README.md).

The [instruction-trace qualification status](docs/instruction-trace-design.md#62-production-qualification)
records the M4 and M7 replay results and the scope of local verification.

Editors using `clangd` should open the devtools repository root and configure into `build`. The tool-local
`.clangd` file points clangd at that compilation database.

## Further documentation

- [Architecture](docs/architecture.md): supported features, runtime flow, module boundaries, dependencies, tests,
  and CI.
- [Instruction trace](docs/instruction-trace-design.md): ETM configuration, images, CSV contracts, implementation
  status and reference qualification.
- [CTF profile](docs/ctf-format.md): generated CTF structure, event groups, field semantics, and Trace Compass
  representation.
- [Constraints](docs/constraints.md): contracts that implementation changes must preserve.
- [Message system](docs/message-system-design.md): central message IDs, parameter handling, and CLI/CSV wording.
- [Multi-source design](docs/multi-source-design.md): rationale and migration from single-source SWO to routed
  CoreSight input, with later contract changes identified separately.
- [TODO](docs/todo.md): planned work and pull-request boundaries.
- [OpenCSD patch specification](docs/opencsd-patches.md) covers patch order, decoder behavior and regression tests.
- [OpenCSD issues](docs/opencsd-issues.md): known issues in the pinned decoder revision.
- [Third-party notices](docs/THIRD_PARTY_NOTICES.md): dependency versions, licenses, and build configuration.
- [Test data](test/data/README.md) and [integration tests](test/integration/README.md): fixture provenance and test
  scope.
