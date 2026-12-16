# F6 — CMSIS-Toolbox proposal for ETM timing loopback

Selecting an ETM timing row in the CSV should open the corresponding **Trace Generation** setting.
Local processor cycles belong to `timestamps`. Global timestamps belong to `timesync.ETM`.

## Why type and stream can be ambiguous

A [run-file reference][refs] such as `{ref: timestamps, type: dwt, stream: 1}` can omit `packet`.
ETM register setup and decoding also work without it. For [loopback][loopback], both `timestamps` and
`timesync` can have `type: etmv4` and `stream: 18`. Without a packet selector, the dialog would need
its own mapping from CSV records to capture settings.

## Protocol packets under the existing specification

Match `type`, `stream` and `packet` within the selected solution set. The existing [packet names][packet]
and list matching cover ETMv3 `TIMESTAMP` and `CYCLE_COUNT` where supported, as well as ETMv4 `I_TIMESTAMP`,
`I_CCNT_F1`, `I_CCNT_F2` and `I_CCNT_F3`.

## Proposed changes for derived CSV rows

Keep the same fields for the two derived records.

1. Allow `CYCLE_COUNT` in the ETMv4 `timestamps` packet list as a selector for decoded cycle counts.
   It identifies a CSV record and introduces no new ETMv4 protocol packet.
2. Allow a second `ref: timesync` with `type: global_ts` on the same ETM stream and processor.
   This entry points to the same setting for navigation only. Omit `packet`, `index` and `regs`.
   Keep register writes on the ETM reference. Both entries describe one setup and use one decoder.

## ETMv4 example

Proposed `*.ctrace-run.yml` excerpt for a single processor with both timing features enabled.
The example omits register writes. The two extensions above require reader support.

```yaml
ctrace-run:
  ctrace-refs:
    - ref: timestamps
      type: etmv4
      stream: 18
      packet: [I_CCNT_F1, I_CCNT_F2, I_CCNT_F3, CYCLE_COUNT]
    - ref: timesync
      type: etmv4
      stream: 18
      packet: I_TIMESTAMP
    - ref: timesync
      type: global_ts
      stream: 18
```

In `pc` mode, one complete `I_TIMESTAMP` carrying 4096 global ticks and a delta of 12 CPU cycles produces
three rows. The cumulative CPU cycle count is unknown.

```csv
cycles,stream,type,packet,index,value,pc,address,opcode,note
,18,etmv4,I_TIMESTAMP,,0x1000,,,,
4096,18,global_ts,,,,,,,
,18,etmv4,CYCLE_COUNT,,0x0C,,,,
```

Within the selected solution set, match the row's `type` and `stream`. When the row has a `packet`, require
an exact scalar match or membership in the reference's packet list. Omit empty fields from the request.

| Selected row on stream 18 | Matching `ref` | Setting to open |
| --- | --- | --- |
| `etmv4` with `I_TIMESTAMP` | `timesync` | `timesync.ETM` |
| `global_ts` with empty `packet` | `timesync` | `timesync.ETM` |
| `etmv4` with `CYCLE_COUNT` | `timestamps` | `timestamps` |
| `etmv4` with any of the three `I_CCNT_*` packets | `timestamps` | `timestamps` |

In `packets` mode, the embedded delta stays internal. Selecting the `I_TIMESTAMP` row opens `timesync.ETM`.
A standalone `I_CCNT_*` packet opens `timestamps`.

For ETMv3, use `type: etmv3` with `TIMESTAMP` for `timesync` and `CYCLE_COUNT` for `timestamps` where supported.
The `global_ts` rule is the same. ITM lookup, CSV output and filtering remain unchanged.

[refs]: https://github.com/Open-CMSIS-Pack/cmsis-toolbox/blob/main/docs/Experimental-Features.md#file-structure-of-ctrace-runyml
[packet]: https://github.com/Open-CMSIS-Pack/cmsis-toolbox/blob/main/docs/Experimental-Features.md#packet
[loopback]: https://github.com/Open-CMSIS-Pack/cmsis-toolbox/blob/main/docs/Experimental-Features.md#loopback-requests
