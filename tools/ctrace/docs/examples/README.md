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
`ctrace-disable` is empty because the references supply full writes for all required RW decoder fields.
The provisional `trace-format: formatted` override selects memory-aligned frames.

## Replay

From the `devtools` repository root, set `CTRACE_BIN` to the built executable. The example assumes a sibling
`TraceBufferExamples` workspace; adjust `reference_root` if needed. It copies the inputs into a new temporary
directory and leaves the archived files unchanged.

```sh
CTRACE_BIN="$PWD/build/tools/ctrace/darwin-arm64/Debug/ctrace"
reference_root="../TraceBufferExamples/ReferenceTraces"
replay_root="$(mktemp -d "${TMPDIR:-/tmp}/ctrace-yaml-replay.XXXXXX")"

for board in STM32H7B3I-DK-ETMv4 STM32H747I-DISCO-CM4-ETMv3; do
  replay_dir="$replay_root/$board"
  mkdir "$replay_dir"
  cp "tools/ctrace/docs/examples/$board/capture.ctrace-run.yml" "$replay_dir/"
  cp "$reference_root/$board/capture.TB.raw" "$replay_dir/"
  cp "$reference_root/$board/InstructionTrace.axf" "$replay_dir/"
  "$CTRACE_BIN" "$replay_dir" --csv --channel TB
  "$CTRACE_BIN" "$replay_dir" --csv --channel TB --etm-output packets
done
```

The current CLI uses `--etm-output instructions|packets` and produces
`capture.TB.instructions.csv` and `capture.TB.packets.csv` with the existing mode-specific schemas.
The proposed `--instructions` option, shared ten-column CSV and suffixless filename remain separate work.

Both captures should return zero with matching images. The instruction output must retain 3,809 M7 positions and
7,933 confirmed M4 positions. M7 ends with a nonfailing discontinuity; M4 retains one unresolved terminal range with
nonfailing Info. Protocol packet counts are 1,267 M7 and 2,653 M4. See the
[reference acceptance criteria](../instruction-trace-design.md#expected-results-for-the-two-raw-files) for complete checks.

## Validation

On 2026-11-24, the native macOS arm64 Debug build passed all seven ctrace CTest entries:
782 unit cases (776 passed, six platform skips) and 63 integration cases. On 2026-11-23, all four replays with these
YAML files returned zero without warnings or errors; expected nonfailing synchronization and terminal-state Info remained.

| Reference | Confirmed instruction positions | Protocol packets |
| --- | --- | --- |
| M7 | 3,809; exact archived PC/opcode/execution/basis sequence. | 1,267; exact bytes, sizes and order. |
| M4 | 7,933; exact PCs and BIN opcodes, with corrected CBZ/CBNZ execution. | 2,653; exact bytes, sizes and order. |

M7's terminal DISCARD and M4's one unresolved terminal range remain visible; the unresolved M4 instruction is excluded.
The runs use the implemented `--etm-output` CLI and CSV schemas. They qualify the YAML metadata support with
these two captures, without qualifying the proposed CLI/CSV interface. Linux and remote CI were not rerun for this
change. The original reference bundles remain unchanged.
