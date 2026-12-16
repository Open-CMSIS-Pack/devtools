# ctrace Third-Party Notices

The ctrace executable incorporates the following open-source components. The
release archive contains the unmodified license text for each component under
`THIRD_PARTY_LICENSES`. OpenCSD's retained source-file copyright notices are
provided in `THIRD_PARTY_LICENSES/OpenCSD-NOTICE.txt`.

| Component | Version | License      | Source                                 |
| --------- | ------: | ------------ | -------------------------------------- |
| cxxopts   |   3.0.0 | MIT          | <https://github.com/jarro2783/cxxopts> |
| yaml-cpp  |   0.8.0 | MIT          | <https://github.com/jbeder/yaml-cpp>   |
| OpenCSD   |   1.9.0 | BSD-3-Clause | <https://github.com/Linaro/OpenCSD>    |

The source revisions used for this notice are pinned by the devtools gitlinks:

- cxxopts: `df229cff0d5b96e146f3f11441f714e8e240cad0`
- yaml-cpp: `f7320141120f720aecc4c32be25586e7da9eb978`
- OpenCSD: `212cb7a24992c09c591425bfb78fb09de628ede4`

GoogleTest is used only to build the test executable and is not incorporated
into the released ctrace executable.

## Dependency build configuration

ctrace consumes the repository-wide cxxopts and yaml-cpp targets configured by devtools.

`tools/ctrace/cmake/dependencies/ConfigureOpenCSD.cmake` builds OpenCSD's
upstream minimal static target, enables large trace-source IDs, and adjusts its
MSVC build options. It applies seven local patches in the order listed below.

- `tools/ctrace/cmake/dependencies/OpenCSD.patch` replaces an invalid empty-vector
  subscript in the ITM sync search with `std::vector::data()`.
- `tools/ctrace/cmake/dependencies/OpenCSD-thumb-fetch.patch` permits complete
  Thumb-16 instructions after short memory reads in the ETMv3, ETMv4 and PTM
  fetch paths, while retaining inaccessible-code handling for partial instructions.
- `tools/ctrace/cmake/dependencies/OpenCSD-etmv3-state.patch` corrects ETMv3
  packed-atom cancellation, withholds unresolved ranges and exception returns at
  end of trace, and reports unfinished packets as incomplete without stale fields.
  A typed EOT extension exposes exact pending counts through the existing generic
  element extension pointer; the generic element layout is unchanged.
- `tools/ctrace/cmake/dependencies/OpenCSD-error-propagation.patch` propagates
  operational ETMv3 atom-decoding errors while preserving missing-image fallback.
  Decoder creation returns rejected configuration or attachment errors and releases
  partially constructed components before publishing a handle.
- `tools/ctrace/cmake/dependencies/OpenCSD-etm-recovery.patch` implements the optional
  ETMv3/ETMv4 packet-error stop boundary after packet monitoring, preserves precise
  ETMv4 commit/return-stack error origins, and keeps unsynchronized terminal bytes
  distinct from incomplete synchronized packets.
- `tools/ctrace/cmake/dependencies/OpenCSD-etm-packet-validation.patch` gives ETMv3
  parser exceptions an explicit bad-packet status while retaining their original
  type and bytes, so the existing no-forward option protects the full decoder.
- `tools/ctrace/cmake/dependencies/OpenCSD-instruction-range-limit.patch` enforces
  the optional ETMv4 instruction limit before the next memory access, including Q,
  and leaves one source/index-attributed error to the calling decode path.

See the [OpenCSD issue notes](opencsd-issues.md).
Supported ETM profiles and validation scope are recorded in the
[instruction-trace specification](instruction-trace-design.md#62-production-qualification).

The OpenCSD minimal static target still contains upstream decoders beyond the
ITM and ETM profiles used by ctrace. OpenCSD 1.9.0 does not expose a supported
CMake target restricted to those profiles.
ctrace does not maintain a private source list that could silently diverge
from upstream.

Compiler and operating-system runtime code is separate from the application
dependency list above and must be reviewed for every production artifact.
