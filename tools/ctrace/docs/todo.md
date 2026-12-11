# ctrace TODO

## DWT

- [ ] Preserve logical DWT reference and setup identities when expanding comparator index arrays.
- [ ] Complete Armv7-M linked-comparator, range, and value-match decoding.
- [ ] Resolve programmable PMU event-counter names from trace-run configuration.

## Inputs and time correlation

- [ ] Align caller-facing transport format/framing with the outcome of
      [cmsis-toolbox #699](https://github.com/Open-CMSIS-Pack/cmsis-toolbox/pull/699), also tracked by
      [vscode-cmsis-debugger #1150](https://github.com/Open-CMSIS-Pack/vscode-cmsis-debugger/issues/1150).
      Replace the provisional `trace-format` override while keeping trace communication separate from trace-source setup.
- [ ] Align the published CTF bundle path with ctrace's `<solution-set>.<channel>.ctf` naming, including single-input runs.
- [ ] Support FSYNC and FSYNC+HSYNC formatted input after a public framing contract is specified.
- [ ] Define cross-stream clock correlation and offsets once a common producer time reference is available.
- [ ] Add per-clock-domain Trace Compass bundles/experiments for uncorrelated streams when required.

## Additional decoders

- [x] Implement ETM YAML metadata and validate the [M4/M7 replay examples](examples/README.md) on macOS arm64 Debug.
- [ ] Migrate ETM CLI, CSV and missing-image behavior to the
      [updated contract](instruction-trace-design.md#1-status-and-scope), including output-interface validation.
- [ ] Complete start/stop/halt loopback and sink-trigger output using the retained metadata selectors.
- [ ] Add ETE/PTM instruction trace decoding and output in its own PR.
- [ ] Add MTB instruction trace decoding and output in its own PR.
- [ ] Add Event Recorder decoding and output when it enters the implementation scope.

## Dependencies and release

- [ ] Qualify ETM YAML metadata on Linux and the full platform CI matrix.
- [ ] Replace private OpenCSD `common/` and `interfaces/` headers with supported public APIs.
- [ ] Track all [local OpenCSD patches](opencsd-issues.md) upstream; update the pin and remove each patch after
      the corresponding upstream correction is qualified.
- [ ] Decide the signing, macOS notarization, and SBOM requirements for production releases. The release archive
      already includes `SHA256SUMS` for its binaries and license material.
