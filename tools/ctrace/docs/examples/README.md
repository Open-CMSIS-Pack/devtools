# Instruction-trace replay metadata

These YAML files describe the two archived hardware references in the `ctrace-run` metadata format.
They describe the recorded configuration for offline decoding; they are not complete target capture presets.
The RAW files and matching AXF images remain in the separate `TraceBufferExamples/ReferenceTraces` workspace.

| Example directory | Processor binding | Trace ID |
| --- | --- | --- |
| [STM32H7B3I-DK-ETMv4](STM32H7B3I-DK-ETMv4/capture.ctrace-run.yml) | Single processor; `pname` omitted. | `0x12` |
| [STM32H747I-DISCO-CM4-ETMv3](STM32H747I-DISCO-CM4-ETMv3/capture.ctrace-run.yml) | `pname: CM4` in a multi-processor system. | `0x22` |

Identification values and active decoder registers come from each archive's `capture.instruction-trace.json`.
The M7 example retains `TRCCONFIGR=1`, including disabled return-stack compression, and the recorded `TRCIDR12=1`.
Changing these values to newer capture presets would misdescribe the existing RAW input.
The M4 example maps only `InstructionTrace.axf`; its archive's `Boot_CM7.axf` belongs to the other processor.
Both examples use `ctrace-setup[].instructions:` without conditions for continuous instruction trace.
`ctrace-disable` is present and empty because the references supply full writes for all required RW decoder fields.
The `.TB.raw` channel selects memory-aligned frames by default. Both examples omit `trace-format`.

## Conditional trace examples

The [synthetic test inputs](../../test/data/README.md#etm-conditions) exercise conditions separately from the captures.

- [ETMv3 Start/Stop](../../test/data/etm-conditions/StartStop.ctrace-run.yml) uses DWT comparators without a
  `stream`. Both conditions drive ETM directly. Only the start reference selects I-Sync packets with `index: 1`.
- [ETMv4 Trace Halt](../../test/data/etm-conditions/TraceHalt.ctrace-run.yml) selects `I_EVENT` with `index: 0`,
  uses a separate DWT match stream and configures a sink `trigger` without a stream.
  The test combines the Armv8-M example with CM7 decoder metadata for offline validation only.

## Replay

From the `devtools` repository root, set `CTRACE_BIN` to the built executable. The example assumes a sibling
`TraceBufferExamples` workspace; adjust `reference_root` if needed. It copies the inputs into a new temporary
directory and leaves the archived files unchanged.

```sh
CTRACE_BIN="$PWD/build/tools/ctrace/darwin-arm64/Debug/ctrace"
reference_root="../TraceBufferExamples/ReferenceTraces"
replay_root="$(mktemp -d "${TMPDIR:-/tmp}/ctrace-yaml-replay.XXXXXX")"

for board in STM32H7B3I-DK-ETMv4 STM32H747I-DISCO-CM4-ETMv3; do
  for mode in pc packets; do
    replay_dir="$replay_root/$board/$mode"
    mkdir -p "$replay_dir"
    cp "tools/ctrace/docs/examples/$board/capture.ctrace-run.yml" "$replay_dir/"
    cp "$reference_root/$board/capture.TB.raw" "$replay_dir/"
    cp "$reference_root/$board/InstructionTrace.axf" "$replay_dir/"
    "$CTRACE_BIN" "$replay_dir" --csv --channel TB --instructions "$mode"
  done
done
```

Each directory receives `capture.TB.csv` with the [shared header](../instruction-trace-design.md#csv-format).
Omitting `--instructions` selects `pc`. In `packets` mode the image copy is optional.

Both captures should return zero with matching images. The instruction output must retain 3,809 M7 positions and
7,933 confirmed M4 positions. M7 ends with a nonfailing discontinuity; M4 retains one unresolved terminal range with
nonfailing Info. Protocol packet counts are 1,267 M7 and 2,653 M4. See the
[reference acceptance criteria](../instruction-trace-design.md#expected-results-for-the-two-raw-files) for complete checks.

## Validation

Run the [replay check](../../test/integration/validate_etm_replay.py) from the repository root with the variables
defined above. It uses Python 3 and the standard library. It runs packet mode before copying the AXF, compares
default and explicit PC output, and checks each instruction and packet against the archived reference files.

```sh
python3 tools/ctrace/test/integration/validate_etm_replay.py "$CTRACE_BIN" "$reference_root"
```

The native macOS arm64 Debug build decoded both captures in both modes on 2026-12-16.
The comparison used the archived packet exports, instruction ranges and BIN bytes.
Every instruction row has empty `cycles`, `packet`, `index`, `address` and `note` fields. The replay checks that
only the two formatter annotations and the PC-mode discontinuity or incomplete reconstruction carry notes.

| Reference | Confirmed instruction positions | Protocol packets |
| --- | --- | --- |
| M7 | 3,809 with matching PCs, opcodes and execution codes. | 1,267 with matching names, streams and order. |
| M4 | 7,933 with matching PCs, BIN opcodes and CBZ/CBNZ execution. | 2,653 with matching names, streams and order. |

M7 ends with `I_DISCARD` in packet mode and a discard discontinuity in PC mode.
M4 retains one unresolved terminal range and excludes its final instruction.
The executed instructions include 741 taken branches on M7 and 1,522 on M4.
The M4 capture includes 238 CBZ/CBNZ comparisons with an untaken branch, all encoded as `0x01`.
These replays use prepared run files. Generated metadata remains a separate integration check.
