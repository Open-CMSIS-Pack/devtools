/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "CtraceRunMeta.h"
#include "TestPath.h"
#include "TestSupport.h"
#include "YmlTraceRunConfigReader.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

/** @brief Counts source metadata directly from canonical normalized routes. */
static std::size_t sourceCount(const CtraceRunMeta& meta)
{
  std::size_t count = 0U;
  for (const auto& route : meta.routes()) {
    count += route.sources.size();
  }
  return count;
}

/** @brief Returns one source in deterministic route/source order. */
static const CtraceRunSourceMeta& sourceAt(const CtraceRunMeta& meta, std::size_t index)
{
  for (const auto& route : meta.routes()) {
    if (index < route.sources.size()) {
      return route.sources[index];
    }
    index -= route.sources.size();
  }
  throw std::out_of_range("source index exceeds normalized route sources");
}

/** @brief Owns one temporary trace-run file used by YAML reader tests. */
class TraceRunFixture {
public:
  /** @brief Creates a fixture with a process-specific file path. */
  explicit TraceRunFixture(const std::string& name)
    : m_root(name),
      m_path(m_root.path() / "Board.ctrace-run.yml")
  {
  }

  /** @brief Reads the current file content. */
  TraceRunConfig read() const
  {
    return YmlTraceRunConfigReader().read(m_path.string());
  }

  /** @brief Writes and reads the supplied YAML document. */
  TraceRunConfig read(std::string_view yaml)
  {
    write(yaml);
    return read();
  }

  /** @brief Returns the error produced by reading the current file. */
  std::string error() const
  {
    return captureExceptionMessage([this] { (void)read(); }).value_or("");
  }

  /** @brief Writes YAML and returns its reader error. */
  std::string error(std::string_view yaml)
  {
    write(yaml);
    return error();
  }

private:
  /** @brief Writes YAML content to the fixture file. */
  void write(std::string_view yaml)
  {
    writeTestFile(m_path, std::string(yaml));
  }

  TemporaryTestPath m_root;
  std::filesystem::path m_path;
};

/** @brief Requires YAML input to produce expected reader error text. */
static void expectReadError(TraceRunFixture& file, std::string_view yaml, std::string_view expected)
{
  const auto error = file.error(yaml);
  EXPECT_NE(error.find(expected), std::string::npos) << "unexpected result for:\n" << yaml << "\nerror: " << error;
}

TEST(CtraceUnitTests, TraceRunReaderParsesConsumedFields)
{
  TraceRunFixture file("ctrace-run-reader-consumed-fields-test");
  const auto config = file.read(R"yml(ctrace-run:
  generated-by: pyTS test
  trace-format: formatted
  ctrace-setup:
    - pname: core0
      timestamps:
        clock: 400000000
        itm-prescaler: 4
      itm:
        enable: 0x00000006
      data:
        - size: 4
  ctrace-refs:
    - ref: core0/itm
      pname: core0
      type: itm
      stream: 2
      index: 1
      label: Console
    - ref: core0/data#0
      pname: core0
      type: dwt
      stream: 2
      index: 0
      address: 0x20000100
      symbol-file: ../symbols/Core.axf
      data-type: signed
      size: 1
      label: Current
)yml");
  ASSERT_EQ(config.references.size(), 2U);
  EXPECT_EQ(config.references[0].ref, "core0/itm");
  EXPECT_EQ(config.references[1].ref, "core0/data#0");
  EXPECT_EQ(config.generatedBy, "pyTS test");
  EXPECT_EQ(config.references[1].symbolFile, "../symbols/Core.axf");
  ASSERT_EQ(config.setups.size(), 1U);

  const auto meta = CtraceRunMeta::fromConfig(config);
  EXPECT_EQ(meta.generatedBy(), config.generatedBy);
  EXPECT_TRUE(meta.images().empty());
  ASSERT_EQ(meta.routes().size(), 1U);
  EXPECT_EQ(meta.routes().front().timestampClockHz, std::optional<std::uint64_t>(400000000U));
  EXPECT_EQ(meta.routes().front().timestampPrescaler, 4U);
  ASSERT_EQ(meta.routes().front().itmEnableMask, 0x00000006U);

  ASSERT_EQ(sourceCount(meta), 2U);
  const auto& itm = sourceAt(meta, 0);
  EXPECT_EQ(itm.type, "itm");
  EXPECT_EQ(itm.route.traceBusId, 2U);
  EXPECT_EQ(itm.source, 1U);
  EXPECT_EQ(itm.label, std::optional<std::string>("Console"));

  const auto& dwt = sourceAt(meta, 1);
  EXPECT_EQ(dwt.type, "dwt");
  EXPECT_EQ(dwt.route.traceBusId, 2U);
  EXPECT_EQ(dwt.source, 0U);
  EXPECT_EQ(dwt.dataType, "signed");
  EXPECT_EQ(dwt.dataSize, 1U);
  EXPECT_EQ(dwt.address, std::optional<std::uint64_t>(0x20000100U));
  EXPECT_EQ(dwt.label, std::optional<std::string>("Current"));
  EXPECT_EQ(dwt.symbolFile, config.references[1].symbolFile);
  EXPECT_FALSE(itm.symbolFile.has_value());
}

TEST(CtraceUnitTests, TraceRunReaderAcceptsScalarAndArrayIndexNotation)
{
  TraceRunFixture file("ctrace-run-reader-consumed-fields-test");
  const auto config = file.read(R"yml(ctrace-run:
  ctrace-refs:
    - ref: relevant/itm
      type: itm
      index: [1, 2]
    - ref: relevant/dwt-scalar
      type: dwt
      index: 3
    - ref: relevant/dwt-array
      type: dwt
      index: [4, 5]
    - ref: ignored/unsupported
      type: unsupported
      index: [invalid]
)yml");
  ASSERT_EQ(config.references.size(), 3U);
  EXPECT_TRUE(config.references[0].indices == std::vector<std::uint32_t>({1U, 2U}));
  EXPECT_TRUE(config.references[1].indices == std::vector<std::uint32_t>({3U}));
  EXPECT_TRUE(config.references[2].indices == std::vector<std::uint32_t>({4U, 5U}));
}

TEST(CtraceUnitTests, TraceRunReaderParsesTraceFormatDeclaration)
{
  TraceRunFixture file("ctrace-run-reader-trace-format-test");
  const auto absent = file.read("ctrace-run:\n  ctrace-refs: []\n");
  EXPECT_FALSE(absent.traceFormat.has_value());
  EXPECT_EQ(TraceRunSchema::effectiveTraceFormat(absent.traceFormat), TraceRunFormat::Unformatted);

  const auto nullValue = file.read("ctrace-run:\n  trace-format: null\n  ctrace-refs: []\n");
  EXPECT_FALSE(nullValue.traceFormat.has_value());
  EXPECT_EQ(TraceRunSchema::effectiveTraceFormat(nullValue.traceFormat), TraceRunFormat::Unformatted);

  const auto unformatted = file.read("ctrace-run:\n  trace-format: unformatted\n  ctrace-refs: []\n");
  EXPECT_EQ(unformatted.traceFormat, std::optional<TraceRunFormat>(TraceRunFormat::Unformatted));

  const auto formatted = file.read("ctrace-run:\n  trace-format: formatted\n  ctrace-refs: []\n");
  EXPECT_EQ(formatted.traceFormat, std::optional<TraceRunFormat>(TraceRunFormat::Formatted));
}

TEST(CtraceUnitTests, TraceRunReaderRejectsInvalidTraceFormatDeclaration)
{
  TraceRunFixture file("ctrace-run-reader-trace-format-errors-test");
  expectReadError(file, "ctrace-run:\n  trace-format: unknown\n  ctrace-refs: []\n",
                  "'trace-format' must be 'unformatted' or 'formatted'");
  expectReadError(file, "ctrace-run:\n  trace-format: ''\n  ctrace-refs: []\n",
                  "'trace-format' must be 'unformatted' or 'formatted'");
  expectReadError(file, "ctrace-run:\n  trace-format: []\n  ctrace-refs: []\n",
                  "'trace-format' must be a scalar value");
  expectReadError(file, "ctrace-run:\n  trace-format: {}\n  ctrace-refs: []\n",
                  "'trace-format' must be a scalar value");
}

TEST(CtraceUnitTests, TraceRunReaderIgnoresUnspecifiedTraceFramingField)
{
  TraceRunFixture file("ctrace-run-reader-ignored-trace-framing-test");
  const auto config = file.read(R"yml(ctrace-run:
  trace-format: formatted
  trace-framing:
    unsupported: [fsync, hsync]
  ctrace-refs: []
)yml");

  EXPECT_EQ(config.traceFormat, std::optional<TraceRunFormat>(TraceRunFormat::Formatted));
}

TEST(CtraceUnitTests, TraceRunReaderIgnoresCopiedItmAtbidForRouting)
{
  TraceRunFixture file("ctrace-run-reader-itm-atbid-test");
  const auto config = file.read(R"yml(ctrace-run:
  trace-format: formatted
  ctrace-setup:
    - pname: core
      itm: { enable: 3, atbid: [127] }
  ctrace-refs:
    - { type: itm, ref: core/itm, pname: core, stream: 1 }
)yml");

  ASSERT_EQ(config.setups.size(), 1U);
  ASSERT_TRUE(config.setups.front().itm.has_value());
  EXPECT_EQ(config.setups.front().itm->enableMask, 3U);
  const auto meta = CtraceRunMeta::fromConfig(config);
  ASSERT_EQ(meta.routes().size(), 1U);
  EXPECT_EQ(meta.routes().front().identity.traceBusId, std::optional<std::uint8_t>(1U));
}

TEST(CtraceUnitTests, TraceRunReaderUsesReferencedSetupSizeAsFallback)
{
  TraceRunFixture file("ctrace-run-reader-setup-size-test");
  const auto config = file.read(R"yml(ctrace-run:
  ctrace-setup:
    - data:
        - size: 2
  ctrace-refs:
    - ref: data#0
      type: dwt
      index: 0
      data-type: signed
)yml");

  const auto meta = CtraceRunMeta::fromConfig(config);
  ASSERT_EQ(sourceCount(meta), 1U);
  EXPECT_FALSE(sourceAt(meta, 0).address.has_value());
  EXPECT_EQ(sourceAt(meta, 0).dataType, "signed");
  EXPECT_EQ(sourceAt(meta, 0).dataSize, 2U);
}

TEST(CtraceUnitTests, TraceRunReaderIgnoresUnconsumedFields)
{
  TraceRunFixture file("ctrace-run-reader-unconsumed-fields-test");
  const auto config = file.read(R"yml(unconsumed-document-data:
  ctrace-run: invalid
ctrace-run:
  unconsumed: { ctrace-refs: invalid }
  ctrace-setup:
    - unconsumed: { pname: [] }
      timestamps:
        clock: 1000000
        unconsumed: { clock: invalid }
      itm:
        enable: 3
        unconsumed: [invalid]
      data:
        - symbol-type: signed int
          symbol-size: 1
          unconsumed: { size: [] }
  ctrace-refs:
    - ref: data#0
      type: dwt
      index: 0
      symbol-address: 0x20000100
      unconsumed: { index: [], stream: [] }
    - type: unsupported
      ref: []
      index: invalid
)yml");

  ASSERT_EQ(config.references.size(), 1U);
  ASSERT_EQ(config.setups.size(), 1U);
  const auto meta = CtraceRunMeta::fromConfig(config);
  ASSERT_EQ(meta.routes().size(), 1U);
  EXPECT_EQ(meta.routes().front().timestampClockHz, std::optional<std::uint64_t>(1000000U));
  EXPECT_EQ(meta.routes().front().itmEnableMask, 3U);
  ASSERT_EQ(sourceCount(meta), 1U);
  EXPECT_EQ(sourceAt(meta, 0).source, 0U);
  EXPECT_FALSE(sourceAt(meta, 0).address.has_value());
  EXPECT_EQ(sourceAt(meta, 0).dataType, "unsigned");
  EXPECT_EQ(sourceAt(meta, 0).dataSize, 4U);
}

TEST(CtraceUnitTests, TraceRunReaderDefersMalformedDwtMetadataToOutputPlanning)
{
  TraceRunFixture file("ctrace-run-reader-malformed-data-metadata-test");
  for (const auto* value : {"[]", "invalid"}) {
    SCOPED_TRACE(value);
    const auto config = file.read(std::string(R"yml(ctrace-run:
  ctrace-refs:
    - ref: data#0
      type: dwt
      index: 0
      address: )yml") + value + R"yml(
      data-type: []
      size: )yml" + value + "\n");

    ASSERT_EQ(config.references.size(), 1U);
    const auto& reference = config.references.front();
    EXPECT_TRUE(reference.addressError.has_value());
    EXPECT_TRUE(reference.dataTypeError.has_value());
    EXPECT_TRUE(reference.dataSizeError.has_value());

    const auto meta = CtraceRunMeta::fromConfig(config);
    ASSERT_EQ(sourceCount(meta), 1U);
    const auto& source = sourceAt(meta, 0U);
    EXPECT_EQ(source.addressError, reference.addressError);
    EXPECT_EQ(source.dataTypeError, reference.dataTypeError);
    EXPECT_EQ(source.dataSizeError, reference.dataSizeError);
  }
}

TEST(CtraceUnitTests, TraceRunReaderAcceptsProcessorItmReferenceWithoutEnabledChannels)
{
  TraceRunFixture file("ctrace-run-reader-empty-itm-reference-test");
  const auto config = file.read(R"yml(ctrace-run:
  trace-format: formatted
  ctrace-setup:
    - pname: core0
      itm:
        enable: 0
  ctrace-refs:
    - ref: core0/itm
      pname: core0
      type: itm
      stream: 2
)yml");

  ASSERT_EQ(config.references.size(), 1U);
  EXPECT_TRUE(config.references.front().indices.empty());

  const auto meta = CtraceRunMeta::fromConfig(config);
  EXPECT_TRUE(sourceCount(meta) == 0U);
  ASSERT_EQ(meta.routes().size(), 1U);
  EXPECT_EQ(meta.routes().front().itmEnableMask, 0U);
}

TEST(CtraceUnitTests, TraceRunReaderReportsDocumentErrors)
{
  TraceRunFixture file("ctrace-run-reader-document-errors-test");
  EXPECT_EQ(captureExceptionMessage([] { (void)YmlTraceRunConfigReader().read(""); }),
            std::optional<std::string>("trace-run configuration path is empty"));
  EXPECT_NE(file.error().find("failed to parse trace-run configuration"), std::string::npos);

  expectReadError(file, "ctrace-run: [\n", "failed to parse trace-run configuration");
  expectReadError(file, "ctrace-run: {}\n---\nctrace-run: {}\n", "expected exactly one YAML document");
  expectReadError(file, "[]\n", "expected a YAML map containing 'ctrace-run'");
  expectReadError(file, "{}\n", "missing top-level 'ctrace-run' node");
  expectReadError(file, "ctrace-run: {}\nctrace-run: {}\n", "map keys must be unique");
  expectReadError(file, "ctrace-run: []\n", "top-level 'ctrace-run' node must be a map");
}

TEST(CtraceUnitTests, TraceRunReaderRejectsMalformedReferenceContainers)
{
  TraceRunFixture file("ctrace-run-reader-reference-container-errors-test");
  expectReadError(file, "ctrace-run: {}\n", "missing required 'ctrace-refs' array");
  expectReadError(file, "ctrace-run:\n  generated-by: []\n  ctrace-refs: []\n", "'generated-by' must be a scalar string");
  expectReadError(file, "ctrace-run:\n  ctrace-refs: [{ref: data#0, type: dwt, symbol-file: {}}]\n",
                  "'symbol-file' must be a scalar string");
  expectReadError(file, "ctrace-run:\n  ctrace-refs: {}\n", "'ctrace-refs' must be an array");
  expectReadError(file, "ctrace-run:\n  ctrace-refs: []\n  ctrace-refs: []\n", "map keys must be unique");
  expectReadError(file, "ctrace-run:\n  ctrace-refs: [invalid]\n", "each 'ctrace-refs' entry must be a map");
  expectReadError(file, "ctrace-run:\n  ctrace-refs:\n    - { ref: core/itm, index: 1 }\n",
                  "missing required 'type' scalar");
  expectReadError(file, "ctrace-run:\n  ctrace-refs:\n    - { type: [], ref: core/itm, index: 1 }\n",
                  "missing required 'type' scalar");
  expectReadError(file, "ctrace-run:\n  ctrace-refs:\n    - { type: null, ref: core/itm, index: 1 }\n",
                  "missing required 'type' scalar");
  expectReadError(file, "ctrace-run:\n  ctrace-refs:\n    - { type: '', ref: core/itm, index: 1 }\n",
                  "missing required 'type' scalar");
  expectReadError(file, "ctrace-run:\n  ctrace-refs:\n    - type: itm\n      index: 1\n",
                  "missing required 'ref' scalar");
  expectReadError(file, "ctrace-run:\n  ctrace-refs:\n    - { type: itm, ref: [], index: 1 }\n",
                  "missing required 'ref' scalar");
  expectReadError(file, "ctrace-run:\n  ctrace-refs:\n    - { type: itm, ref: null, index: 1 }\n",
                  "missing required 'ref' scalar");
  expectReadError(file, "ctrace-run:\n  ctrace-refs:\n    - { type: itm, ref: '', index: 1 }\n",
                  "missing required 'ref' scalar");
}

TEST(CtraceUnitTests, TraceRunReaderRejectsMalformedReferenceRoutes)
{
  TraceRunFixture file("ctrace-run-reader-reference-route-errors-test");
  /** @brief Describes malformed route fields and their expected errors. */
  struct Case {
    const char* fields;
    const char* error;
  };
  constexpr Case cases[] = {
      {"pname: []\n      index: 1", "'pname' must be a scalar string"},
      {"stream: []\n      index: 1", "'stream' must be a scalar unsigned integer"},
      {"index: {}", "'index' must be an array"},
      {"index: 0x", "'index' must be an unsigned integer"},
      {"index: -1", "'index' must be an unsigned integer in range"},
      {"index: 4294967296", "'index' must be an unsigned integer in range"},
      {"index: [1, {}]", "each 'index' entry must be an unsigned integer"},
      {"index: [1, '']", "each 'index' entry must be an unsigned integer"},
      {"index: 1\n      index: 2", "map keys must be unique"},
      {"index: 1\n      info: {}", "'info' must be a string or list of strings"},
      {"index: 1\n      warning: [valid, {}]", "each 'warning' entry must be a string"},
      {"index: 1\n      error: [valid, []]", "each 'error' entry must be a string"},
  };
  for (const auto& testCase : cases) {
    const auto yaml = std::string("ctrace-run:\n  ctrace-refs:\n    - type: itm\n      ref: core/itm\n      ") +
                      testCase.fields + "\n";
    expectReadError(file, yaml, testCase.error);
  }

  expectReadError(file,
                  "ctrace-run:\n  ctrace-refs:\n    - { type: exception, ref: core/exceptions, stream: [], "
                  "error: producer-error }\n",
                  "'stream' must be a scalar unsigned integer");
}

TEST(CtraceUnitTests, TraceRunReaderIgnoresNullAndNonScalarOptionalReferenceValues)
{
  TraceRunFixture file("ctrace-run-reader-null-optional-reference-test");
  const auto config = file.read(R"yml(ctrace-run:
  ctrace-setup: null
  ctrace-refs:
    - null
    - type: dwt
      ref: data#0
      pname: null
      stream: null
      index: null
      address: null
      data-type: null
      size: null
      label: []
      info: null
      warning: null
      error: null
    - type: itm
      ref: itm
      index: [1, null]
      label: []
      info: [note, null]
      warning: [null]
      error: [null]
)yml");

  EXPECT_TRUE(config.setups.empty());
  ASSERT_EQ(config.references.size(), 2U);
  const auto& emptyRoute = config.references[0];
  EXPECT_FALSE(emptyRoute.processorName.has_value());
  EXPECT_FALSE(emptyRoute.stream.has_value());
  EXPECT_TRUE(emptyRoute.indices.empty());
  EXPECT_FALSE(emptyRoute.address.has_value());
  EXPECT_FALSE(emptyRoute.addressError.has_value());
  EXPECT_FALSE(emptyRoute.dataType.has_value());
  EXPECT_FALSE(emptyRoute.dataTypeError.has_value());
  EXPECT_FALSE(emptyRoute.dataSize.has_value());
  EXPECT_FALSE(emptyRoute.dataSizeError.has_value());
  EXPECT_FALSE(emptyRoute.label.has_value());
  EXPECT_TRUE(emptyRoute.info.empty());
  EXPECT_TRUE(emptyRoute.warning.empty());
  EXPECT_TRUE(emptyRoute.error.empty());

  EXPECT_EQ(config.references[1].indices, (std::vector<std::uint32_t>{1U}));
  EXPECT_FALSE(config.references[1].label.has_value());
  EXPECT_EQ(config.references[1].info, (std::vector<std::string>{"note"}));
  EXPECT_TRUE(config.references[1].warning.empty());
  EXPECT_TRUE(config.references[1].error.empty());
}

TEST(CtraceUnitTests, TraceRunReaderPreservesDiagnosticReferences)
{
  TraceRunFixture file("ctrace-run-reader-diagnostic-references-test");
  const auto config = file.read(R"yml(ctrace-run:
  ctrace-refs:
    - { type: event, ref: core/events#0, pname: core0, stream: 1, info: [note, detail], warning: [] }
    - { type: pmu, ref: core/events#1, pname: core1, stream: 2, warning: [warning] }
    - { type: pcsample, ref: core/pcsampling, pname: null, stream: 3, error: unavailable }
    - type: dwt
      ref: core/data#
      index: 0
      address: invalid
      size: []
      data-type: []
      label: unused
      error: [diagnostic, detail]
    - { type: dwt, ref: core/notdata#2, error: null }
    - { type: itm, ref: core/itm0, index: 0, error: disabled }
    - { type: itm, ref: core/itm1, index: 1, error: usable, label: null }
    - { type: exception, ref: core/exceptions, pname: core0, stream: 4, error: exception-error, label: unused }
    - { type: global_ts, ref: core/timesync, pname: core0, stream: 5, warning: global-warning }
    - { type: overflow, ref: core/overflow, pname: core0, stream: 6, info: overflow-info }
)yml");
  ASSERT_EQ(config.references.size(), 10U);
  EXPECT_EQ(config.references[0].processorName, std::optional<std::string>("core0"));
  EXPECT_EQ(config.references[0].stream, std::optional<std::uint32_t>(1U));
  EXPECT_EQ(config.references[0].info, (std::vector<std::string>{"note", "detail"}));
  EXPECT_TRUE(config.references[0].warning.empty());
  EXPECT_EQ(config.references[1].processorName, std::optional<std::string>("core1"));
  EXPECT_EQ(config.references[1].stream, std::optional<std::uint32_t>(2U));
  EXPECT_EQ(config.references[1].warning, (std::vector<std::string>{"warning"}));
  EXPECT_FALSE(config.references[2].processorName.has_value());
  EXPECT_EQ(config.references[2].stream, std::optional<std::uint32_t>(3U));
  EXPECT_EQ(config.references[2].error, (std::vector<std::string>{"unavailable"}));
  EXPECT_EQ(config.references[3].error, (std::vector<std::string>{"diagnostic", "detail"}));
  EXPECT_FALSE(config.references[3].address.has_value());
  EXPECT_FALSE(config.references[3].addressError.has_value());
  EXPECT_FALSE(config.references[3].dataSizeError.has_value());
  EXPECT_FALSE(config.references[3].dataTypeError.has_value());
  EXPECT_FALSE(config.references[3].label.has_value());
  EXPECT_FALSE(config.references[3].dataSetupIndex.has_value());
  EXPECT_TRUE(config.references[4].error.empty());
  EXPECT_TRUE(config.references[5].indices == std::vector<std::uint32_t>{0U});
  EXPECT_FALSE(config.references[6].label.has_value());
  EXPECT_EQ(config.references[7].error, (std::vector<std::string>{"exception-error"}));
  EXPECT_EQ(config.references[7].stream, std::optional<std::uint32_t>(4U));
  EXPECT_FALSE(config.references[7].label.has_value());
  EXPECT_EQ(config.references[8].warning, (std::vector<std::string>{"global-warning"}));
  EXPECT_EQ(config.references[8].stream, std::optional<std::uint32_t>(5U));
  EXPECT_EQ(config.references[9].info, (std::vector<std::string>{"overflow-info"}));
  EXPECT_EQ(config.references[9].stream, std::optional<std::uint32_t>(6U));
}

TEST(CtraceUnitTests, TraceRunReaderRetainsBindingsWithoutIndicesWithProducerErrors)
{
  TraceRunFixture file("ctrace-run-reader-bindings-without-indices-test");
  const auto config = file.read(R"yml(ctrace-run:
  trace-format: formatted
  ctrace-refs:
    - { type: itm, ref: core/itm, pname: core, stream: 7, error: itm-error }
    - { type: itm, ref: core/timestamps, pname: core, stream: 7, error: normative-error }
    - { type: dwt, ref: core/timestamps, pname: core, stream: 7, error: transitional-error }
    - { type: itm, ref: core/itm, pname: core, stream: 7, index: [invalid], error: index-error }
)yml");

  ASSERT_EQ(config.references.size(), 4U);
  for (const auto& reference : config.references) {
    EXPECT_EQ(reference.processorName, std::optional<std::string>("core"));
    EXPECT_EQ(reference.stream, std::optional<std::uint32_t>(7U));
    EXPECT_TRUE(reference.indices.empty());
    ASSERT_EQ(reference.error.size(), 1U);
  }
  const auto meta = CtraceRunMeta::fromConfig(config);
  ASSERT_EQ(meta.routes().size(), 1U);
  EXPECT_TRUE(meta.routes().front().sources.empty());

  auto unformatted = config;
  unformatted.traceFormat.reset();
  unformatted.references = {config.references.back()};
  unformatted.references.front().type = "dwt";
  unformatted.references.front().ref = "core/data#0";
  unformatted.references.front().dataSetupIndex = 0U;
  const auto singleMeta = CtraceRunMeta::fromConfig(unformatted);
  EXPECT_EQ(singleMeta.routes().front().processorName, std::optional<std::string>("core"));
  EXPECT_TRUE(singleMeta.routes().front().sources.empty());
}

TEST(CtraceUnitTests, TraceRunReaderParsesTimestampSetupVariants)
{
  TraceRunFixture file("ctrace-run-reader-timestamp-variants-test");
  const auto config = file.read(R"yml(ctrace-run:
  ctrace-setup:
    - { timestamps: null }
    - { timestamps: invalid }
    - { timestamps: [] }
    - timestamps: { clock: [] }
    - timestamps: { clock: invalid }
    - timestamps: { clock: null }
    - timestamps: { clock: 0X10, itm-prescaler: 0x4 }
  ctrace-refs: []
)yml");
  ASSERT_EQ(config.setups.size(), 7U);
  EXPECT_FALSE(config.setups[0].timestamps->clockError.has_value());
  EXPECT_EQ(config.setups[1].timestamps->clockError, std::optional<std::string>("'timestamps' must be empty or a map"));
  EXPECT_EQ(config.setups[2].timestamps->clockError, std::optional<std::string>("'timestamps' must be empty or a map"));
  EXPECT_EQ(config.setups[3].timestamps->clockError,
            std::optional<std::string>("'timestamps.clock' must be a scalar unsigned integer"));
  EXPECT_TRUE(config.setups[4].timestamps->clockError.has_value());
  EXPECT_FALSE(config.setups[5].timestamps->clockHz.has_value());
  EXPECT_FALSE(config.setups[5].timestamps->clockError.has_value());
  EXPECT_EQ(config.setups[6].timestamps->clockHz, std::optional<std::uint64_t>(16U));
  EXPECT_EQ(config.setups[6].timestamps->timestampPrescaler, std::optional<std::uint32_t>(4U));

  expectReadError(file, "ctrace-run:\n  ctrace-setup:\n    - timestamps: { clock: 1, clock: 2 }\n",
                  "map keys must be unique");
  expectReadError(file, "ctrace-run:\n  ctrace-setup:\n    - timestamps: {}\n      timestamps: {}\n",
                  "map keys must be unique");
}

TEST(CtraceUnitTests, TraceRunReaderTreatsNullOptionalSetupValuesAsAbsent)
{
  TraceRunFixture file("ctrace-run-reader-null-optional-setup-test");
  const auto config = file.read(R"yml(ctrace-run:
  ctrace-setup:
    - timestamps:
        clock: null
        itm-prescaler: null
      itm: null
  ctrace-refs: []
)yml");

  ASSERT_EQ(config.setups.size(), 1U);
  ASSERT_TRUE(config.setups[0].timestamps.has_value());
  EXPECT_FALSE(config.setups[0].timestamps->clockHz.has_value());
  EXPECT_FALSE(config.setups[0].timestamps->timestampPrescaler.has_value());
  EXPECT_FALSE(config.setups[0].timestamps->clockError.has_value());
  EXPECT_FALSE(config.setups[0].itm.has_value());

  const auto meta = CtraceRunMeta::fromConfig(config);
  EXPECT_FALSE(meta.routes().front().timestampClockHz.has_value());
  EXPECT_EQ(meta.routes().front().timestampPrescaler, TraceRunSchema::kDefaultTimestampPrescaler);

  const auto generatedSetup = file.read(R"yml(ctrace-run:
  ctrace-setup:
    - null
    - pname: itm-null-only
      itm: null
    - pname: null-enable
      timestamps: null
      itm:
        enable: null
        atbid: 1
    - pname: absent-enable
      timestamps: null
      itm:
        atbid: 2
  ctrace-refs: []
)yml");
  ASSERT_EQ(generatedSetup.setups.size(), 2U);
  EXPECT_FALSE(generatedSetup.setups[0].itm.has_value());
  EXPECT_FALSE(generatedSetup.setups[1].itm.has_value());
}

TEST(CtraceUnitTests, TraceRunReaderRejectsMalformedConsumedSetups)
{
  TraceRunFixture file("ctrace-run-reader-setup-errors-test");
  expectReadError(file, "ctrace-run:\n  ctrace-refs: []\n  ctrace-setup:\n    - itm: { enable: 1, enable: 2 }\n",
                  "map keys must be unique");

  expectReadError(file, "ctrace-run:\n  ctrace-refs: []\n  ctrace-setup: {}\n", "'ctrace-setup' must be an array");
  expectReadError(file, "ctrace-run:\n  ctrace-refs: []\n  ctrace-setup: [invalid]\n",
                  "each 'ctrace-setup' entry must be a map");

  expectReadError(file, R"yml(ctrace-run:
  ctrace-refs:
    - { type: dwt, ref: core/data#0, index: 0 }
  ctrace-setup:
    - pname: []
      data: [{}]
)yml",
                  "'pname' must be a scalar string");
}

TEST(CtraceUnitTests, TraceRunReaderValidatesPrescalerOnlyForConsumedSetups)
{
  TraceRunFixture file("ctrace-run-reader-selected-prescaler-test");
  struct Case {
    const char* value;
    const char* error;
  };
  constexpr Case cases[] = {
      {"[]", "'timestamps.itm-prescaler' must be a scalar unsigned integer"},
      {"{}", "'timestamps.itm-prescaler' must be a scalar unsigned integer"},
      {"invalid", "'itm-prescaler' must be an unsigned integer in range"},
      {"4294967296", "'itm-prescaler' must be an unsigned integer in range"},
      {"0x", "'itm-prescaler' must be an unsigned integer"},
      {"2", "'timestamps.itm-prescaler' must be one of 1, 4, 16, or 64"},
  };
  for (const auto* format : {"unformatted", "formatted"}) {
    for (const auto& testCase : cases) {
      SCOPED_TRACE(format);
      SCOPED_TRACE(testCase.value);
      auto config = file.read(std::string("ctrace-run:\n  trace-format: ") + format + R"yml(
  ctrace-setup:
    - pname: selected
      timestamps: { clock: 1000000, itm-prescaler: 4 }
    - pname: unused
      timestamps: { itm-prescaler: )yml" + testCase.value + R"yml( }
  ctrace-refs:
    - { type: itm, ref: selected/itm, pname: selected, stream: 1, index: 1 }
)yml");

      const auto meta = CtraceRunMeta::fromConfig(config);
      ASSERT_EQ(meta.routes().size(), 1U);
      EXPECT_EQ(meta.routes().front().processorName, std::optional<std::string>("selected"));
      EXPECT_EQ(meta.routes().front().timestampClockHz, std::optional<std::uint64_t>(1000000U));
      EXPECT_EQ(meta.routes().front().timestampPrescaler, 4U);
      EXPECT_TRUE(meta.warnings().empty());

      config.references.front().processorName = "unused";
      config.references.front().ref = "unused/itm";
      const auto error = captureExceptionMessage([&] { (void)CtraceRunMeta::fromConfig(config); });
      ASSERT_TRUE(error.has_value());
      EXPECT_NE(error->find(testCase.error), std::string::npos) << *error;
      EXPECT_EQ(error->find(config.path + "(7): "), 0U) << *error;
      EXPECT_EQ(error->find(config.path, config.path.size()), std::string::npos) << *error;
    }
  }
}

TEST(CtraceUnitTests, TraceRunReaderDefersMalformedItmSetupMetadata)
{
  TraceRunFixture file("ctrace-run-reader-deferred-itm-errors-test");
  constexpr std::string_view cases[] = {
      "itm: []",
      "itm: { enable: [] }",
      "itm: { enable: '' }",
      "itm: { enable: invalid }",
  };
  for (const auto setup : cases) {
    const auto yaml = std::string(R"yml(ctrace-run:
  trace-format: formatted
  ctrace-refs:
    - { type: itm, ref: core/itm, pname: core, stream: 1 }
  ctrace-setup:
    - pname: core
      )yml") + std::string(setup) +
                      "\n";
    const auto config = file.read(yaml);
    ASSERT_EQ(config.setups.size(), 1U) << setup;
    ASSERT_TRUE(config.setups.front().itm.has_value()) << setup;
    EXPECT_FALSE(config.setups.front().itm->enableMask.has_value()) << setup;
    ASSERT_TRUE(config.setups.front().itm->enableError.has_value()) << setup;
    EXPECT_NE(config.setups.front().itm->enableError->find("(7):"), std::string::npos) << setup;

    EXPECT_THROW((void)CtraceRunMeta::fromConfig(config), std::runtime_error) << setup;

    auto unformattedConfig = config;
    unformattedConfig.traceFormat.reset();
    EXPECT_THROW((void)CtraceRunMeta::fromConfig(unformattedConfig), std::runtime_error) << setup;
  }
}

TEST(CtraceUnitTests, TraceRunReaderParsesReferencedDataVariants)
{
  TraceRunFixture file("ctrace-run-reader-data-variants-test");
  const auto config = file.read(R"yml(ctrace-run:
  ctrace-refs:
    - { type: dwt, ref: core0/data#1, pname: core0, index: 0 }
    - { type: dwt, ref: core0/data#2, pname: core0, index: 1 }
    - { type: dwt, ref: core0/data#3, pname: core0, index: 2 }
    - { type: dwt, ref: core0/data#4, pname: core0, index: 3 }
    - { type: dwt, ref: core0/data#5, pname: core0, index: 4 }
    - { type: dwt, ref: core1/data#0, pname: core1, index: 0 }
    - { type: dwt, ref: core2/data#9, pname: core2, index: 0 }
    - { type: dwt, ref: data#0, index: 6 }
    - { type: dwt, ref: data#9, index: 7 }
  ctrace-setup:
    - pname: core0
      data:
        - {}
        - not-a-map
        - { size: [] }
        - { size: null }
        - { size: invalid }
        - { size: 2 }
        - {}
    - pname: core1
      data: not-an-array
    - pname: core2
      data: [{}]
    - data:
        - { size: null }
    - data: [{}]
)yml");
  ASSERT_EQ(config.setups.size(), 5U);
  ASSERT_EQ(config.setups[0].data.size(), 7U);
  EXPECT_TRUE(config.setups[0].data[0].present);
  EXPECT_TRUE(config.setups[0].data[1].present);
  EXPECT_FALSE(config.setups[0].data[1].size.has_value());
  EXPECT_EQ(config.setups[0].data[1].sizeError, std::optional<std::string>("each 'data' entry must be a map"));
  EXPECT_EQ(config.setups[0].data[2].sizeError,
            std::optional<std::string>("'data.size' must be a scalar unsigned integer"));
  EXPECT_FALSE(config.setups[0].data[3].size.has_value());
  EXPECT_TRUE(config.setups[0].data[4].sizeError.has_value());
  EXPECT_EQ(config.setups[0].data[5].size, std::optional<std::uint64_t>(2U));
  EXPECT_TRUE(config.setups[1].data.empty());
  EXPECT_EQ(config.setups[1].dataError, std::optional<std::string>("'data' must be an array"));
  EXPECT_EQ(config.setups[1].featurePaths, (std::vector<std::string>{"core1/data"}));
  ASSERT_EQ(config.setups[2].data.size(), 1U);
  EXPECT_TRUE(config.setups[2].data[0].present);
  EXPECT_FALSE(config.setups[2].dataError.has_value());
  ASSERT_EQ(config.setups[3].data.size(), 1U);
  EXPECT_TRUE(config.setups[3].data[0].present);
  ASSERT_EQ(config.setups[4].data.size(), 1U);
  EXPECT_TRUE(config.setups[4].data[0].present);

  expectReadError(file, R"yml(ctrace-run:
  ctrace-refs: [{ type: dwt, ref: data#0, index: 0 }]
  ctrace-setup:
    - data: [{ size: 1, size: 2 }]
)yml",
                  "map keys must be unique");
}

TEST(CtraceUnitTests, TraceRunReaderDefersMalformedDataContainerWithoutIndexSizedAllocation)
{
  TraceRunFixture file("ctrace-run-reader-deferred-data-container-error-test");
  const auto index = std::to_string(std::numeric_limits<std::size_t>::max());
  const auto config = file.read(std::string(R"yml(ctrace-run:
  ctrace-setup:
    - pname: core
      data: invalid
  ctrace-refs:
    - { type: dwt, ref: core/data#)yml") +
                                index + ", pname: core, index: 0 }\n");

  ASSERT_EQ(config.setups.size(), 1U);
  EXPECT_TRUE(config.setups.front().data.empty());
  EXPECT_EQ(config.setups.front().dataError, std::optional<std::string>("'data' must be an array"));
  const auto meta = CtraceRunMeta::fromConfig(config);
  ASSERT_EQ(sourceCount(meta), 1U);
  EXPECT_EQ(sourceAt(meta, 0U).dataSize, TraceRunSchema::kDefaultDwtDataSize);
  EXPECT_EQ(sourceAt(meta, 0U).dataSizeError, std::optional<std::string>("'data' must be an array"));
}

TEST(CtraceUnitTests, TraceRunReaderPropagatesMalformedDataEntryToSourceMetadata)
{
  TraceRunFixture file("ctrace-run-reader-deferred-data-entry-error-test");
  const auto config = file.read(R"yml(ctrace-run:
  trace-format: formatted
  ctrace-setup:
    - pname: core
      data: [invalid]
  ctrace-refs:
    - { type: itm, ref: core/itm, pname: core, stream: 1 }
    - { type: dwt, ref: core/data#0, pname: core, stream: 1, index: 0 }
)yml");

  ASSERT_EQ(config.setups.size(), 1U);
  ASSERT_EQ(config.setups.front().data.size(), 1U);
  EXPECT_EQ(config.setups.front().data.front().sizeError,
            std::optional<std::string>("each 'data' entry must be a map"));
  const auto meta = CtraceRunMeta::fromConfig(config);
  ASSERT_EQ(sourceCount(meta), 1U);
  EXPECT_EQ(sourceAt(meta, 0U).dataSize, TraceRunSchema::kDefaultDwtDataSize);
  EXPECT_EQ(sourceAt(meta, 0U).dataSizeError, std::optional<std::string>("each 'data' entry must be a map"));
}

TEST(CtraceUnitTests, TraceRunReaderDoesNotCreateSetupMetadataFromNullDataEntries)
{
  TraceRunFixture file("ctrace-run-reader-null-data-entry-test");
  const auto config = file.read(R"yml(ctrace-run:
  trace-format: formatted
  ctrace-setup:
    - pname: core
      data: [null]
  ctrace-refs:
    - { type: dwt, ref: core/data#0, pname: core, stream: 1, index: 0 }
)yml");

  EXPECT_TRUE(config.setups.empty());
  const auto meta = CtraceRunMeta::fromConfig(config);
  ASSERT_EQ(sourceCount(meta), 1U);
  EXPECT_EQ(sourceAt(meta, 0U).dataSize, TraceRunSchema::kDefaultDwtDataSize);
  EXPECT_FALSE(sourceAt(meta, 0U).dataSizeError.has_value());

  const auto otherProcessor = file.read(R"yml(ctrace-run:
  ctrace-setup:
    - pname: core
      data: [null]
    - pname: other
      timestamps: null
  ctrace-refs:
    - { type: dwt, ref: core/data#0, pname: core, index: 0 }
)yml");
  ASSERT_EQ(otherProcessor.setups.size(), 1U);
  EXPECT_EQ(otherProcessor.setups.front().processorName, std::optional<std::string>("other"));
  const auto otherMeta = CtraceRunMeta::fromConfig(otherProcessor);
  EXPECT_TRUE(sourceCount(otherMeta) == 0U);
  EXPECT_EQ(otherMeta.routes().front().processorName, std::optional<std::string>("other"));

  const auto malformedIndex = file.read(R"yml(ctrace-run:
  ctrace-setup:
    - data: [{ size: 2 }]
  ctrace-refs:
    - { type: dwt, ref: data#invalid, index: 0 }
)yml");
  ASSERT_EQ(malformedIndex.references.size(), 1U);
  EXPECT_FALSE(malformedIndex.references.front().dataSetupIndex.has_value());
  EXPECT_TRUE(malformedIndex.setups.empty());

  const auto foreignProcessor = file.read(R"yml(ctrace-run:
  ctrace-setup:
    - pname: core
      data: invalid-but-irrelevant
  ctrace-refs:
    - { type: dwt, ref: other/data#0, index: 0 }
)yml");
  ASSERT_EQ(foreignProcessor.setups.size(), 1U);
  EXPECT_FALSE(foreignProcessor.setups.front().dataError.has_value());
  const auto foreignMeta = CtraceRunMeta::fromConfig(foreignProcessor);
  ASSERT_EQ(sourceCount(foreignMeta), 1U);
  EXPECT_EQ(sourceAt(foreignMeta, 0U).processorName, std::optional<std::string>("other"));
  EXPECT_EQ(sourceAt(foreignMeta, 0U).dataSize, TraceRunSchema::kDefaultDwtDataSize);
}

TEST(CtraceUnitTests, TraceRunReaderSkipsEmptyActiveSetupsAndNullDataEntries)
{
  TraceRunFixture file("ctrace-run-reader-empty-active-setup-test");
  const auto config = file.read(R"yml(ctrace-run:
  ctrace-setup:
    - {}
    - pname: unused
    - pname: []
      ignored-node: []
    - pname: unused-event
      events:
    - pname: core
      data: [null, {}, null, { size: 2 }]
  ctrace-refs:
    - { type: dwt, ref: core/data#0, pname: core, index: 2 }
    - { type: dwt, ref: core/data#1, pname: core, index: 0 }
    - { type: dwt, ref: core/data#3, pname: core, index: 1 }
)yml");

  ASSERT_EQ(config.setups.size(), 1U);
  const auto& setup = config.setups.front();
  EXPECT_EQ(setup.ordinal, 4U);
  EXPECT_EQ(setup.processorName, std::optional<std::string>("core"));
  EXPECT_EQ(setup.featurePaths, (std::vector<std::string>{"core/data#1", "core/data#3"}));
  ASSERT_EQ(setup.data.size(), 4U);
  EXPECT_FALSE(setup.data[0].present);
  EXPECT_TRUE(setup.data[1].present);
  EXPECT_FALSE(setup.data[2].present);
  EXPECT_TRUE(setup.data[3].present);
  EXPECT_FALSE(setup.data[1].size.has_value());
  EXPECT_EQ(setup.data[3].size, std::optional<std::uint64_t>(2U));
}

TEST(CtraceUnitTests, TraceRunReaderPreservesDisabledSetupFragments)
{
  TraceRunFixture file("ctrace-run-reader-disabled-setup-test");
  const auto config = file.read(R"yml(ctrace-run:
  ctrace-setup:
    - null
    - pname: core
      disable: false
      timestamps:
        clock: []
      timesync:
      data: [{ size: [] }, null]
      exceptions:
      events: [{}, null, {}]
      itm: invalid
      pcsampling:
      synchronization:
      instructions:
      tracehalt:
    - pname: core
      timestamps:
        clock: 400000000
    - pname: []
      disable: []
      events: []
    - pname: null-disabled
      disable:
  ctrace-refs: []
)yml");

  ASSERT_EQ(config.setups.size(), 4U);
  const auto& disabled = config.setups[0];
  EXPECT_TRUE(disabled.disabled);
  EXPECT_EQ(disabled.ordinal, 1U);
  EXPECT_EQ(disabled.processorName, std::optional<std::string>("core"));
  EXPECT_FALSE(disabled.timestamps.has_value());
  EXPECT_FALSE(disabled.itm.has_value());
  EXPECT_TRUE(disabled.data.empty());
  EXPECT_EQ(disabled.featurePaths, (std::vector<std::string>{
                                       "core/timestamps",
                                       "core/timesync",
                                       "core/data#0",
                                       "core/exceptions",
                                       "core/events#0",
                                       "core/events#2",
                                       "core/itm",
                                       "core/pcsampling",
                                       "core/synchronization",
                                       "core/instructions",
                                       "core/tracehalt",
                                   }));

  EXPECT_FALSE(config.setups[1].disabled);
  EXPECT_EQ(config.setups[1].ordinal, 2U);
  EXPECT_EQ(config.setups[1].featurePaths, (std::vector<std::string>{"core/timestamps"}));
  ASSERT_TRUE(config.setups[1].timestamps.has_value());
  EXPECT_EQ(config.setups[1].timestamps->clockHz, std::optional<std::uint64_t>(400000000U));

  EXPECT_TRUE(config.setups[2].disabled);
  EXPECT_EQ(config.setups[2].ordinal, 3U);
  EXPECT_FALSE(config.setups[2].processorName.has_value());
  EXPECT_TRUE(config.setups[2].featurePaths.empty());

  EXPECT_TRUE(config.setups[3].disabled);
  EXPECT_EQ(config.setups[3].processorName, std::optional<std::string>("null-disabled"));
  EXPECT_TRUE(config.setups[3].featurePaths.empty());
}

TEST(CtraceUnitTests, TraceRunReaderRetainsUnconsumedProcessorIdentitiesForEtmBinding)
{
  TraceRunFixture file("ctrace-run-reader-etm-setup-identity-test");
  for (const auto* unconsumed : {"", "      future-trace: {ignored: [invalid]}\n",
                                 "      data: invalid-but-unreferenced\n"}) {
    for (const bool namedImage : {false, true}) {
      SCOPED_TRACE(unconsumed);
      SCOPED_TRACE(namedImage);
      const auto config = file.read(std::string(R"yml(ctrace-run:
  trace-format: formatted
  ctrace-disable:
  ctrace-setup:
    - pname: CM4
      instructions:
    - pname: CM7
)yml") + unconsumed + R"yml(  ctrace-caps:
    - pname: CM4
      core: CM4
      regs:
        - {name: ETMv3_ETMIDR, value: 0x4114f250}
        - {name: ETMv3_ETMCCER, value: 0x18541800}
  ctrace-images:
    - file: InstructionTrace.axf
      type: elf
)yml" + (namedImage ? "      pname: CM4\n" : "") + R"yml(  ctrace-refs:
    - ref: instructions
      type: etmv3
      stream: 0x22
      regs: [{name: ETMv3_ETMCR, value: 0x810}]
)yml");
      ASSERT_EQ(config.setups.size(), 2U);
      const auto& unused = config.setups.back();
      EXPECT_EQ(unused.processorName, std::optional<std::string>("CM7"));
      EXPECT_EQ(unused.ordinal, 1U);
      EXPECT_TRUE(unused.featurePaths.empty());
      EXPECT_TRUE(unused.data.empty());
      EXPECT_FALSE(unused.dataError.has_value());
      EXPECT_FALSE(unused.itm.has_value());
      EXPECT_FALSE(unused.timestamps.has_value());
      const auto error = captureExceptionMessage([&] { (void)CtraceRunMeta::fromConfig(config); });
      ASSERT_TRUE(error.has_value());
      const auto node = namedImage ? "ctrace-refs" : "ctrace-images";
      EXPECT_NE(error->find(std::string("'") + node + "' requires explicit 'pname'"), std::string::npos) << *error;
    }
  }
}

TEST(CtraceUnitTests, TraceRunReaderRetainsSetupIdentitiesForCapabilitiesOrImagesWithoutEtmRefs)
{
  TraceRunFixture file("ctrace-run-reader-inventory-setup-identity-test");
  for (const auto* metadata : {"  ctrace-caps: [{core: CM4, regs: []}]\n",
                               "  ctrace-images: [{file: InstructionTrace.axf, type: elf}]\n"}) {
    SCOPED_TRACE(metadata);
    const auto config = file.read(std::string(R"yml(ctrace-run:
  ctrace-setup: [{pname: CM4}, {pname: CM7}]
  ctrace-refs: []
)yml") + metadata);
    ASSERT_EQ(config.setups.size(), 2U);
    const auto error = captureExceptionMessage([&] { (void)CtraceRunMeta::fromConfig(config); });
    ASSERT_TRUE(error.has_value());
    EXPECT_NE(error->find("requires explicit 'pname' in a multi-processor trace run"), std::string::npos) << *error;
  }
}

TEST(CtraceUnitTests, TraceRunReaderMatchesInstructionConditionsToTheirParentSetup)
{
  TraceRunFixture file("ctrace-run-reader-instruction-condition-setup-test");
  const auto config = file.read(R"yml(ctrace-run:
  trace-format: formatted
  ctrace-setup:
    - pname: core
      instructions:
        start: [{location: 0x1000, access: X, size: 4}]
        stop: [{location: 0x2000, access: X, size: 4}]
  ctrace-refs:
    - {ref: core/instructions:start#0, pname: core, type: dwt, stream: 1, index: 0}
    - {ref: core/instructions:stop#0, pname: core, type: dwt, stream: 1, index: 1}
)yml");
  ASSERT_EQ(config.setups.size(), 1U);
  EXPECT_EQ(config.setups.front().featurePaths, (std::vector<std::string>{"core/instructions"}));
  const auto meta = CtraceRunMeta::fromConfig(config);
  ASSERT_EQ(meta.routes().size(), 1U);
  EXPECT_EQ(meta.routes().front().processorName, std::optional<std::string>("core"));
  EXPECT_EQ(sourceCount(meta), 2U);
}

TEST(CtraceUnitTests, TraceRunReaderRetainsCapabilitiesImagesAndOrderedMaskedWrites)
{
  TraceRunFixture file("ctrace-run-reader-etm-metadata-test");
  const auto config = file.read(R"yml(ctrace-run:
  trace-format: formatted
  ctrace-caps:
    - pname: CM7
      core: CM7
      regs:
        - {name: ETMv4_TRCIDR0, value: 0x080006e1}
        - {name: ETMv4_TRCIDR1, value: 0x4100f401}
        - {name: ETMv4_TRCIDR2, value: 4}
        - {name: ETMv4_TRCIDR8, value: 1}
        - {name: ETMv4_TRCIDR9, value: 0}
        - {name: ETMv4_TRCIDR10, value: 0}
        - {name: ETMv4_TRCIDR11, value: 0}
        - {name: ETMv4_TRCIDR12, value: 0}
        - {name: ETMv4_TRCIDR13, value: 0}
    - pname: CM4
      core: CM4
      regs:
        - {name: ETMv3_ETMIDR, value: 0x4114f250}
        - {name: ETMv3_ETMCCER, value: 0x18541800}
  ctrace-disable:
    - pname: CM7
      regs:
        - {name: ETMv4_TRCCONFIGR, value: 0}
  ctrace-images:
    - {pname: CM7, file: absent/Bootloader.axf, type: elf}
    - {pname: CM7, file: ../Firmware.elf, type: elf}
    - {pname: CM4, file: absent/Firmware.hex, type: hex}
  ctrace-refs:
    - ref: CM7/instructions
      type: etmv4
      pname: CM7
      stream: 0x12
      regs:
        - {name: ETMv4_TRCCONFIGR, value: 1, mask: 0x00000001}
        - {name: ETMv4_TRCCONFIGR, value: 0x1000, mask: 0x00001000}
    - ref: CM4/instructions
      type: etmv3
      pname: CM4
      stream: 0x22
      regs:
        - {name: ETMv3_ETMCR, value: 0x810}
)yml");
  ASSERT_EQ(config.capabilities.size(), 2U);
  EXPECT_EQ(config.capabilities[0].core, "CM7");
  EXPECT_EQ(config.capabilities[0].processorName, std::optional<std::string>("CM7"));
  ASSERT_EQ(config.capabilities[0].registers.size(), 9U);
  EXPECT_EQ(config.capabilities[0].registers[0].name, "ETMv4_TRCIDR0");
  EXPECT_EQ(config.capabilities[0].registers[0].value, 0x080006e1U);
  EXPECT_EQ(config.capabilities[1].core, "CM4");
  ASSERT_EQ(config.disableRegisters.size(), 1U);
  EXPECT_EQ(config.disableRegisters[0].processorName, std::optional<std::string>("CM7"));
  ASSERT_EQ(config.disableRegisters[0].registers.size(), 1U);
  EXPECT_EQ(config.disableRegisters[0].registers[0].value, 0U);
  EXPECT_EQ(config.disableRegisters[0].registers[0].mask, 0xffffffffU);
  ASSERT_EQ(config.references.size(), 2U);
  EXPECT_EQ(config.references[0].type, "etmv4");
  EXPECT_EQ(config.references[1].type, "etmv3");
  ASSERT_EQ(config.references[0].registers.size(), 2U);
  EXPECT_EQ(config.references[0].registers[0].mask, 1U);
  EXPECT_EQ(config.references[0].registers[1].value, 0x1000U);
  EXPECT_EQ(config.references[0].registers[1].mask, 0x1000U);
  EXPECT_GT(config.references[0].registers[1].line, config.references[0].registers[0].line);
  ASSERT_EQ(config.images.size(), 3U);
  EXPECT_EQ(config.images[0].file, "absent/Bootloader.axf");
  EXPECT_EQ(config.images[1].file, "../Firmware.elf");
  EXPECT_EQ(config.images[0].processorName, config.images[1].processorName);
  EXPECT_EQ(config.images[2].type, "hex");
}

TEST(CtraceUnitTests, TraceRunReaderAcceptsUnnamedSingleProcessorEtmMetadata)
{
  TraceRunFixture file("ctrace-run-reader-etm-unnamed-test");
  const auto config = file.read(R"yml(ctrace-run:
  ctrace-disable:
  ctrace-caps:
    - core: CM4
      regs:
        - {name: ETMv3_ETMIDR, value: 0x4114f250}
        - {name: ETMv3_ETMCCER, value: 0x18541800}
  ctrace-images:
    - {file: InstructionTrace.axf, type: elf}
  ctrace-refs:
    - ref: instructions
      type: etmv3
      stream: 0x22
      regs:
        - {name: ETMv3_ETMCR, value: 0x810}
)yml");
  EXPECT_TRUE(config.disableRegisters.empty());
  ASSERT_EQ(config.capabilities.size(), 1U);
  EXPECT_FALSE(config.capabilities.front().processorName.has_value());
  ASSERT_EQ(config.images.size(), 1U);
  EXPECT_FALSE(config.images.front().processorName.has_value());
  ASSERT_EQ(config.references.size(), 1U);
  EXPECT_FALSE(config.references.front().processorName.has_value());
  EXPECT_TRUE(file.read("ctrace-run:\n  ctrace-disable: []\n  ctrace-refs: []\n").disableRegisters.empty());
  EXPECT_TRUE(file.read("ctrace-run:\n  ctrace-refs: []\n").disableRegisters.empty());
  EXPECT_TRUE(file.read("ctrace-run:\n  ctrace-disable:\n  ctrace-refs:\n").references.empty());
  EXPECT_TRUE(file.read("ctrace-run:\n  ctrace-disable: []\n  ctrace-refs: null\n").references.empty());
  expectReadError(file, "ctrace-run:\n  ctrace-refs: [{ref: instructions, type: etmv3, stream: 1}]\n",
                  "missing required 'ctrace-disable'");
  expectReadError(file, "ctrace-run:\n  ctrace-refs: [{ref: tracehalt#0, type: trigger}]\n",
                  "missing required 'ctrace-disable'");
}

TEST(CtraceUnitTests, TraceRunReaderConfiguresTraceHaltWithAndWithoutDwtMatchPackets)
{
  const auto example = std::filesystem::path{CTRACE_TEST_DATA_DIR} / "etm-conditions" / "TraceHalt.ctrace-run.yml";
  auto config = YmlTraceRunConfigReader{}.read(example.string());
  EXPECT_FALSE(config.traceFormat.has_value());
  ASSERT_EQ(config.references.size(), 3U);
  EXPECT_EQ(config.references[0].indices, (std::vector<std::uint32_t>{2U}));
  EXPECT_EQ(config.references[0].symbolFile, "../symbols/control.axf");
  EXPECT_EQ(config.references[0].address, 0x24000030U);
  EXPECT_EQ(config.references[1].warning, (std::vector<std::string>{"limited", "experimental"}));
  EXPECT_FALSE(config.references[2].stream.has_value());
  EXPECT_EQ(config.references[2].label, "sink stop");
  ASSERT_EQ(config.references[2].registers.size(), 3U);
  EXPECT_EQ(config.references[2].registers.back().mask, 0x800U);

  config.traceFormat = TraceRunFormat::Formatted;
  const auto withMatch = CtraceRunMeta::fromConfig(config);
  ASSERT_EQ(withMatch.routes().size(), 2U);
  ASSERT_EQ(sourceCount(withMatch), 2U);
  EXPECT_EQ(sourceAt(withMatch, 1).type, "dwt");
  EXPECT_EQ(sourceAt(withMatch, 1).source, 2U);
  EXPECT_EQ(sourceAt(withMatch, 1).symbolFile, "../symbols/control.axf");

  config.references[0].stream.reset();
  const auto meta = CtraceRunMeta::fromConfig(config);
  ASSERT_EQ(meta.routes().size(), 1U);
  ASSERT_TRUE(meta.routes()[0].etmDecoder.has_value());
  EXPECT_EQ(meta.routes()[0].etmDecoder->registers.at("TRCCONFIGR"), 1U);
  ASSERT_EQ(sourceCount(meta), 1U);
  EXPECT_EQ(sourceAt(meta, 0).packets, (std::vector<std::string>{"I_EVENT"}));
  EXPECT_EQ(sourceAt(meta, 0).indices, (std::vector<std::uint32_t>{0U}));
  EXPECT_EQ(sourceAt(meta, 0).label, "capture stop");
}

TEST(CtraceUnitTests, TraceRunReaderValidatesCapabilityAndRegisterFieldShapes)
{
  TraceRunFixture file("ctrace-run-reader-etm-register-errors-test");
  const std::vector<std::pair<std::string, std::string>> invalid{
      {"  ctrace-caps: {}\n", "'ctrace-caps' must be an array"},
      {"  ctrace-caps: [null]\n", "each 'ctrace-caps' entry must be a map"},
      {"  ctrace-caps: [{regs: []}]\n", "missing required nonempty 'core'"},
      {"  ctrace-caps: [{core: '', regs: []}]\n", "missing required nonempty 'core'"},
      {"  ctrace-caps: [{core: CM4}]\n", "'regs' must be an array"},
      {"  ctrace-caps: [{core: CM4, regs: {}}]\n", "'regs' must be an array"},
      {"  ctrace-caps: [{core: CM4, regs: [null]}]\n", "each 'regs' entry must be a map"},
      {"  ctrace-caps: [{core: CM4, regs: [{value: 0}]}]\n", "missing required nonempty 'name'"},
      {"  ctrace-caps: [{core: CM4, regs: [{name: ETMv3_ETMIDR}]}]\n", "'regs.value' must be a scalar unsigned integer"},
      {"  ctrace-caps: [{core: CM4, regs: [{name: ETMv3_ETMIDR, value: []}]}]\n", "'regs.value' must be a scalar unsigned integer"},
      {"  ctrace-caps: [{core: CM4, regs: [{name: ETMv3_ETMIDR, value: 0x100000000}]}]\n", "unsigned integer in range"},
      {"  ctrace-caps: [{core: CM4, regs: [{name: ETMv3_ETMIDR, value: -1}]}]\n", "unsigned integer in range"},
      {"  ctrace-caps: [{core: CM4, regs: [{name: ETMv3_ETMIDR, value: 0, mask: 1}]}]\n", "must not declare 'mask'"},
      {"  ctrace-caps: [{core: CM4, regs: [{name: ETMv3_ETMIDR, value: 0, mask: null}]}]\n", "must not declare 'mask'"},
      {"  ctrace-disable: {}\n", "'ctrace-disable' must be an array"},
      {"  ctrace-disable: [null]\n", "each 'ctrace-disable' entry must be a map"},
      {"  ctrace-disable: [{pname: CM4}]\n", "'regs' must be an array"},
      {"  ctrace-disable: [{regs: [{name: ETMv3_ETMCR, value: 0, mask: null}]}]\n", "'regs.mask' must be a scalar unsigned integer"},
      {"  ctrace-disable: [{regs: [{name: ETMv3_ETMCR, value: 0, mask: 0x100000000}]}]\n", "unsigned integer in range"},
  };
  for (const auto& [metadata, expected] : invalid) {
    expectReadError(file, "ctrace-run:\n" + metadata + "  ctrace-refs: []\n", expected);
  }
  const auto config = file.read(R"yml(ctrace-run:
  ctrace-caps:
    - core: CM7
      regs: [{name: ETMv4_TRCIDR12, value: 0xffffffff}]
  ctrace-disable:
    - regs: [{name: ETMv4_TRCCONFIGR, value: 0, mask: 0}]
  ctrace-refs: []
)yml");
  EXPECT_EQ(config.capabilities[0].registers[0].value, 0xffffffffU);
  EXPECT_EQ(config.disableRegisters[0].registers[0].mask, 0U);
}

TEST(CtraceUnitTests, TraceRunReaderValidatesFlatImageInventory)
{
  TraceRunFixture file("ctrace-run-reader-etm-image-validation-test");
  const std::vector<std::pair<std::string, std::string>> invalid{
      {"null", "'ctrace-images' must be an array"},
      {"[null]", "each 'ctrace-images' entry must be a map"},
      {"[{type: elf}]", "missing required nonempty 'file'"},
      {"[{file: '', type: elf}]", "missing required nonempty 'file'"},
      {"[{file: x.axf}]", "missing required nonempty 'type'"},
      {"[{file: x.bin, type: bin}]", "unsupported instruction image type 'bin'"},
      {"[{file: x.axf, type: elf, pname: []}]", "'pname' must be a scalar string"},
  };
  for (const auto& [images, expected] : invalid) {
    expectReadError(file, "ctrace-run:\n  ctrace-images: " + images + "\n  ctrace-refs: []\n", expected);
  }
}

TEST(CtraceUnitTests, TraceRunReaderValidatesEtmStreamAndPacketSelectors)
{
  TraceRunFixture file("ctrace-run-reader-etm-selector-errors-test");
  const auto document = [](const std::string& fields) {
    return "ctrace-run:\n  ctrace-disable:\n  ctrace-refs:\n    - ref: instructions\n      type: etmv4\n" + fields;
  };
  expectReadError(file, document(""), "ETM references require 'stream'");
  expectReadError(file, document("      stream: null\n"), "ETM references require 'stream'");
  expectReadError(file, document("      stream: []\n"), "'stream' must be a scalar unsigned integer");
  for (const auto packet : {"null", "{}", "[]", "''", "[null]", "['']", "[I_EVENT, {}]"}) {
    EXPECT_FALSE(file.error(document(std::string("      stream: 18\n      packet: ") + packet + "\n")).empty());
  }
  expectReadError(file, "ctrace-run:\n  ctrace-refs: [{ref: itm, type: itm, index: 0, packet: I_EVENT}]\n",
                  "'packet' selectors require type 'etmv3' or 'etmv4'");
  expectReadError(file, document("      stream: 18\n      index: [0, -1]\n"), "unsigned integer in range");
  expectReadError(file, document("      stream: 18\n      regs: [{name: ETMv4_TRCCONFIGR, value: 0, mask: []}]\n"),
                  "'regs.mask' must be a scalar unsigned integer");
}

TEST(CtraceUnitTests, TraceRunReaderChecksEtmPacketNamesAndConditionSelectors)
{
  TraceRunFixture file("ctrace-run-reader-etm-selector-rules");
  const auto document = [](const std::string& fields) {
    return "ctrace-run:\n  ctrace-disable:\n  ctrace-refs:\n    - {" + fields + "}\n";
  };
  for (const auto* fields : {
           "ref: instructions:start#2, type: etmv3, stream: 1, packet: [I_SYNC_CYCLE, I_SYNC], index: [1]",
           "ref: instructions:start#0, type: etmv4, stream: 1, packet: [I_TRACE_ON]",
           "ref: instructions:stop#3, type: etmv4, stream: 1",
           "ref: tracehalt#0, type: etmv3, stream: 1, packet: TRIGGER",
           "ref: tracehalt#12, type: etmv4, stream: 1, packet: I_EVENT, index: 0",
           "ref: instructions, type: etmv3, stream: 1, packet: [TIMESTAMP, P_HDR]",
           "ref: instructions, type: etmv4, stream: 1, packet: [I_TIMESTAMP, I_ATOM_F6]",
           "ref: instructions, type: etmv3, stream: 1, packet: I_SYNC, index: [0, 3]",
           "ref: instructions, type: etmv4, stream: 1, packet: I_EVENT, index: [1, 2]"}) {
    SCOPED_TRACE(fields);
    EXPECT_EQ(file.read(document(fields)).references.size(), 1U);
  }
  const std::vector<std::pair<std::string, std::string>> invalid{
      {"ref: instructions, type: etmv3, stream: 1, packet: I_EVENT", "unknown etmv3 packet 'I_EVENT'"},
      {"ref: instructions, type: etmv4, stream: 1, packet: [I_TIMESTAMP, BAD_NAME]", "unknown etmv4 packet 'BAD_NAME'"},
      {"ref: instructions, type: etmv4, stream: 1, packet: I_EVENT, index: 99", "event number from 0 to 3"},
      {"ref: instructions, type: etmv4, stream: 1, index: 0", "invalid 'packet' or 'index'"},
      {"ref: instructions, type: etmv4, stream: 1, packet: I_TIMESTAMP, index: 1", "invalid 'packet' or 'index'"},
      {"ref: instructions:start#0, type: etmv3, stream: 1", "expected packet [I_SYNC, I_SYNC_CYCLE] and index 1"},
      {"ref: instructions:start#0, type: etmv3, stream: 1, packet: [I_SYNC, I_SYNC], index: 1", "expected packet"},
      {"ref: instructions:start#0, type: etmv3, stream: 1, packet: [I_SYNC, I_SYNC_CYCLE], index: 0", "and index 1"},
      {"ref: instructions:start#0, type: etmv4, stream: 1, packet: I_TRACE_ON, index: 0", "without an index"},
      {"ref: instructions:stop#0, type: etmv3, stream: 1, packet: TRIGGER", "expected no packet or index"},
      {"ref: instructions:stop#0, type: etmv4, stream: 1, index: 1", "expected no packet or index"},
      {"ref: tracehalt#1, type: etmv3, stream: 1, packet: TRIGGER, index: 0", "expected packet TRIGGER"},
      {"ref: tracehalt#1, type: etmv4, stream: 1, packet: I_EVENT", "expected packet I_EVENT and index 0"},
      {"ref: CM7/tracehalt#0, type: etmv4, stream: 1, packet: I_EVENT, index: [0, 1]", "and index 0"},
      {"ref: tracehalt#0, type: etmv4, stream: 1, packet: I_EVENT, index: [0, null]", "unsigned integer"},
      {"ref: tracehalt#0, type: etmv4, stream: 1, packet: I_EVENT, index: []", "nonempty list"},
      {"ref: instructions:stop#0, type: etmv4, stream: 1, index: null", "nonempty list"},
      {"ref: tracehalt#0, type: trigger, stream: 1", "must not declare 'stream'"},
      {"ref: tracehalt#0, type: trigger, index: 0", "must not declare 'index'"},
  };
  for (const auto& [fields, expected] : invalid) {
    expectReadError(file, document(fields), expected);
  }
}
