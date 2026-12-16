# ctrace TODO

## CMSIS-Toolbox integration

- [ ] Validate M4 and M7 conversion in ctrace with generated `ctrace-run.yml` files. Check the
      [decoder configuration][config], image bindings, Trace IDs, start/stop, halt and supported timing features.
- [ ] Document [packet fallback during image gaps][gaps] in the CMSIS-Toolbox specification.

## Other ctrace work

### Inputs and time correlation

- [ ] Add FSYNC and FSYNC+HSYNC once the framing contract is published.
      See [cmsis-toolbox #699][format] and [debugger #1150][framing].
- [ ] Derive stream offsets where a shared time reference exists. For independent clocks, support separate
      Trace Compass experiments per clock domain when needed.
- [ ] Document the existing ITM/DWT path `<solution-set>.<channel>.ctf` in the CMSIS-Toolbox specification.

### Decoders

- [ ] Complete Armv7-M DWT linked-comparator, range and value matching. Verify reference and setup identities
      after comparator expansion.
- [ ] Resolve programmable PMU counter names from trace metadata.
- [ ] Add ETE/PTM and MTB in separate PRs. Defer Event Recorder decoding until it enters scope.

### OpenCSD and release

- [ ] Replace private OpenCSD `common/` and `interfaces/` headers with public APIs.
- [ ] Track [local patches](opencsd-patches.md#maintenance-across-upstream-revisions) upstream and rerun the
      [issue reproductions](opencsd-issues.md) on each OpenCSD update.
- [ ] Decide production signing, macOS notarization and SBOM requirements.

[gaps]: instruction-trace-design.md#confirmed-results-and-image-gaps
[config]: instruction-trace-design.md#31-source-configuration
[format]: https://github.com/Open-CMSIS-Pack/cmsis-toolbox/pull/699
[framing]: https://github.com/Open-CMSIS-Pack/vscode-cmsis-debugger/issues/1150
