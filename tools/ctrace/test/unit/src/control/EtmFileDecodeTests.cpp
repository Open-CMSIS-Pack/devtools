/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "CtraceMain.h"
#include "CliOptions.h"
#include "FileDecodeJob.h"
#include "FormattedTraceTestSupport.h"
#include "TestPath.h"
#include "TestSupport.h"
#include "TraceDirectoryJob.h"
#include "TraceRunDiscovery.h"
#include "YmlTraceRunConfigReader.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

/** @brief Owns independent synthetic trace/image inputs and captures the public CLI result. */
class EtmFileFixture final {
public:
  struct Result {
    int status;
    std::string output;
    std::string diagnostics;
  };

  EtmFileFixture() : m_root("ctrace-etm-file-test")
  {
    m_root.createDirectory();
    // Two Thumb NOPs at 0x1000. Independent Python zlib.crc32 over this exact
    // ASCII file (including both line endings) is 0x9ebed97e.
    writeTestFile(path("image.hex"), ":0410000000BF00BF6E\n:00000001FF\n");
  }

  std::filesystem::path path(const std::string& name) const { return m_root.path() / name; }

  static std::string imageEntry(const std::string& file, const std::string& type = "hex", bool named = true)
  {
    return "    - file: " + file + "\n      type: " + type + "\n" +
        (named ? "      pname: CM4\n" : "");
  }

  static std::string inventory(const std::string& file = "image.hex", const std::string& type = "hex", bool named = true)
  {
    return "  ctrace-images:\n" + imageEntry(file, type, named);
  }

  void capture(const std::string& name = "capture", const std::string& images = inventory(),
               bool hasPayload = true, bool named = true)
  {
    writeTestFile(path(name + ".ctrace-run.yml"),
        "ctrace-run:\n" + images +
        "  ctrace-disable:\n"
        "  ctrace-caps:\n"
        "    - core: CM4\n" + (named ? "      pname: CM4\n" : "") +
        "      regs:\n"
        "        - {name: ETMv3_ETMIDR, value: 0x4114f250}\n"
        "        - {name: ETMv3_ETMCCER, value: 0x18541800}\n"
        "  ctrace-refs:\n"
        "    - ref: " + (named ? std::string("CM4/instructions") : std::string("instructions")) + "\n"
        "      type: etmv3\n" + (named ? "      pname: CM4\n" : "") +
        "      stream: 0x22\n"
        "      regs:\n"
        "        - {name: ETMv3_ETMCR, value: 0x810}\n"
        "        - {name: ETMv3_ETMTRACEIDR, value: 0x22}\n");
    if (!hasPayload) {
      writeTestFile(path(name + ".TB.raw"), "");
      return;
    }
    // Architectural A-Sync/I-Sync at 0x1000; packed EE followed by IGNORE
    // packet resolves cancellation lookahead for both NOPs.
    const std::vector<std::uint8_t> bytes{0U, 0U, 0U, 0U, 0U, 0x80U, 0x08U, 0x20U, 0x01U, 0x10U, 0U, 0U, 0x88U, 0x66U};
    const auto raw = FormattedTraceTestSupport::memoryAlignedFrames({{34U, bytes}});
    writeTestFile(path(name + ".TB.raw"), std::string(raw.begin(), raw.end()));
  }

  Result run(std::initializer_list<std::string> options) const
  {
    std::vector<std::string> arguments{"ctrace", m_root.path().string()};
    arguments.insert(arguments.end(), options.begin(), options.end());
    ConsoleCapture capture;
    const auto status = CtraceMain(arguments);
    return {status, capture.output.str(), capture.diagnostics.str()};
  }

  void expectNoCsv(const std::string& name = "capture") const
  {
    EXPECT_FALSE(std::filesystem::exists(path(name + ".TB.csv")));
    EXPECT_FALSE(std::filesystem::exists(path(name + ".TB.instructions.csv")));
    EXPECT_FALSE(std::filesystem::exists(path(name + ".TB.packets.csv")));
  }

  /** @brief Writes a minimal ELF32 ARM image with one executable section and no string table. */
  void elfImage(const std::string& name, std::uint32_t address, const std::vector<std::uint8_t>& code) const
  {
    std::string bytes(132U + code.size(), '\0');
    const auto word = [&](std::size_t offset, std::uint32_t value, std::size_t size = 4U) {
      for (std::size_t index = 0U; index < size; ++index) {
        bytes.at(offset + index) = static_cast<char>((value >> (index * 8U)) & 0xffU);
      }
    };
    bytes.replace(0U, 7U, "\x7f" "ELF\x01\x01\x01", 7U);
    word(16U, 2U, 2U); // ET_EXEC
    word(18U, 40U, 2U); // EM_ARM
    word(20U, 1U);
    word(32U, 52U); // Section table immediately follows the ELF header.
    word(40U, 52U, 2U);
    word(46U, 40U, 2U);
    word(48U, 2U, 2U);
    word(96U, 1U); // SHT_PROGBITS
    word(100U, 6U); // SHF_ALLOC | SHF_EXECINSTR
    word(104U, address);
    word(108U, 132U);
    word(112U, static_cast<std::uint32_t>(code.size()));
    word(124U, 1U);
    std::copy(code.begin(), code.end(), bytes.begin() + 132U);
    writeTestFile(path(name), bytes);
  }

private:
  class ConsoleCapture final {
  public:
    ConsoleCapture() : m_stdout(std::cout.rdbuf(output.rdbuf())), m_stderr(std::cerr.rdbuf(diagnostics.rdbuf())) {}
    ~ConsoleCapture()
    {
      std::cout.rdbuf(m_stdout);
      std::cerr.rdbuf(m_stderr);
    }
    std::ostringstream output;
    std::ostringstream diagnostics;
  private:
    std::streambuf* m_stdout;
    std::streambuf* m_stderr;
  };

  TemporaryTestPath m_root;
};

TEST(CtraceUnitTests, testEtmFileDecodeOptionalCrcAcceptsOneExactImage)
{
  for (const auto* crc : {"", "9ebed97e", "0x9EBED97E"}) {
    EtmFileFixture fixture;
    fixture.capture();
    const auto result = std::string(crc).empty()
        ? fixture.run({"--csv", "--channel", "TB"})
        : fixture.run({"--csv", "--channel", "TB", "--crc", crc});
    EXPECT_EQ(result.status, 0) << result.diagnostics;
    EXPECT_TRUE(result.output.empty());
    EXPECT_EQ(result.diagnostics.find("CRC"), std::string::npos);
    EXPECT_EQ(result.diagnostics.find("checksum"), std::string::npos);
    const auto csv = readTestTextFile(fixture.path("capture.TB.instructions.csv"));
    EXPECT_NE(csv.find(",34,ETMv3,INSTRUCTION,,0xbf00,0x00001000,"), std::string::npos);
    EXPECT_NE(csv.find(",34,ETMv3,INSTRUCTION,,0xbf00,0x00001002,"), std::string::npos);
    EXPECT_EQ(csv.find("record=packet"), std::string::npos);
    EXPECT_FALSE(std::filesystem::exists(fixture.path("capture.TB.csv")));
  }
}

TEST(CtraceUnitTests, testEtmFileDecodeCrcMismatchIncludingZeroFailsBeforeOutputStartup)
{
  for (const auto* crc : {"00000000", "ffffffff"}) {
    EtmFileFixture fixture;
    fixture.capture();
    const auto result = fixture.run({"--csv", "--crc", crc});
    EXPECT_NE(result.status, 0);
    EXPECT_NE(result.diagnostics.find("CRC32 mismatch"), std::string::npos);
    fixture.expectNoCsv();
  }
}

TEST(CtraceUnitTests, testEtmFileDecodeBindsUnnamedSingleProcessorImages)
{
  EtmFileFixture fixture;
  fixture.capture("capture", EtmFileFixture::inventory("image.hex", "hex", false), true, false);
  const auto result = fixture.run({"--csv", "--crc", "9ebed97e"});
  EXPECT_EQ(result.status, 0) << result.diagnostics;
  const auto csv = readTestTextFile(fixture.path("capture.TB.instructions.csv"));
  EXPECT_NE(csv.find(",34,ETMv3,INSTRUCTION,,0xbf00,0x00001000,"), std::string::npos);
  EXPECT_EQ(csv.find("reason=no_image"), std::string::npos);
}

TEST(CtraceUnitTests, testEtmFileDecodeMergesFlatElfAndHexImagesAndRejectsConflictingBytes)
{
  for (const bool conflict : {false, true}) {
    SCOPED_TRACE(conflict);
    EtmFileFixture fixture;
    // The first instruction comes from ELF, the second from HEX.
    fixture.elfImage("first.axf", 0x1000U, {0U, 0xbfU});
    writeTestFile(fixture.path("second.hex"), conflict
        ? ":0410000001BF00BF6D\n:00000001FF\n"
        : ":0210020000BF2D\n:00000001FF\n");
    fixture.capture("capture", EtmFileFixture::inventory("first.axf", "elf") +
        EtmFileFixture::imageEntry("second.hex"));
    const auto result = fixture.run({"--csv"});
    if (conflict) {
      EXPECT_NE(result.status, 0);
      EXPECT_NE(result.diagnostics.find("overlap"), std::string::npos) << result.diagnostics;
      fixture.expectNoCsv();
    } else {
      EXPECT_EQ(result.status, 0) << result.diagnostics;
      const auto csv = readTestTextFile(fixture.path("capture.TB.instructions.csv"));
      EXPECT_NE(csv.find(",34,ETMv3,INSTRUCTION,,0xbf00,0x00001000,"), std::string::npos);
      EXPECT_NE(csv.find(",34,ETMv3,INSTRUCTION,,0xbf00,0x00001002,"), std::string::npos);
      EXPECT_EQ(csv.find("reason=no_image"), std::string::npos);
    }
  }
}

TEST(CtraceUnitTests, testEtmFileDecodeCrcRequiresOneUsedImageAndOneSelectedConfiguration)
{
  for (const auto& images : {std::string{}, EtmFileFixture::inventory() + EtmFileFixture::imageEntry("missing.hex")}) {
    EtmFileFixture fixture;
    fixture.capture("capture", images);
    const auto result = fixture.run({"--csv", "--crc", "9ebed97e"});
    EXPECT_NE(result.status, 0);
    EXPECT_NE(result.diagnostics.find("requires exactly one selected instruction image"), std::string::npos);
    EXPECT_EQ(result.diagnostics.find("Cannot open"), std::string::npos);
    fixture.expectNoCsv();
  }
  EtmFileFixture fixture;
  fixture.capture("Alpha");
  fixture.capture("Beta");
  const auto ambiguous = fixture.run({"--csv", "--crc", "9ebed97e"});
  EXPECT_NE(ambiguous.status, 0);
  EXPECT_NE(ambiguous.diagnostics.find("requires exactly one selected instruction image"), std::string::npos);
  fixture.expectNoCsv("Alpha");
  fixture.expectNoCsv("Beta");
  const auto selected = fixture.run({"--csv", "--target", "Beta", "--crc", "9ebed97e"});
  EXPECT_EQ(selected.status, 0) << selected.diagnostics;
  EXPECT_TRUE(std::filesystem::is_regular_file(fixture.path("Beta.TB.instructions.csv")));
  fixture.expectNoCsv("Alpha");
}

TEST(CtraceUnitTests, testEtmFileDecodeDoesNotUseAnotherProcessorsImageOrCountItForCrc)
{
  EtmFileFixture fixture;
  fixture.capture("capture", EtmFileFixture::inventory() +
      "    - pname: CM7\n      file: missing-boot-CM7.axf\n      type: elf\n");
  const auto used = fixture.run({"--csv", "--crc", "9ebed97e"});
  EXPECT_EQ(used.status, 0) << used.diagnostics;

  EtmFileFixture unmatched;
  unmatched.capture("capture", "  ctrace-images:\n    - pname: CM7\n      file: missing-boot-CM7.axf\n      type: elf\n");
  const auto fallback = unmatched.run({"--csv"});
  EXPECT_EQ(fallback.status, 0) << fallback.diagnostics;
  EXPECT_NE(fallback.diagnostics.find("No instruction image for source; using packet fallback"), std::string::npos);
  const auto csv = readTestTextFile(unmatched.path("capture.TB.instructions.csv"));
  EXPECT_NE(csv.find("reason=no_image"), std::string::npos);
  EXPECT_EQ(csv.find(",INSTRUCTION,"), std::string::npos);
}

TEST(CtraceUnitTests, testEtmFileDecodeRejectsMissingAndInvalidDeclaredImagesBeforeCsv)
{
  for (const auto& file : {"missing.hex", "invalid.hex"}) {
    EtmFileFixture fixture;
    fixture.capture("capture", EtmFileFixture::inventory(file));
    writeTestFile(fixture.path("invalid.hex"), ":0410000000BF00BF00\n:00000001FF\n");
    const auto result = fixture.run({"--csv"});
    EXPECT_NE(result.status, 0);
    fixture.expectNoCsv();
    EXPECT_TRUE(result.diagnostics.find("Cannot open code image") != std::string::npos ||
                result.diagnostics.find("HEX record checksum mismatch") != std::string::npos)
        << result.diagnostics;
  }
}

TEST(CtraceUnitTests, testEtmFileDecodePacketsOpenNoImagesOfEitherFormat)
{
  EtmFileFixture fixture;
  fixture.capture("capture", EtmFileFixture::inventory("missing.axf", "elf") + EtmFileFixture::imageEntry("invalid.hex"));
  writeTestFile(fixture.path("invalid.hex"), "This is not an image\n");
  const auto result = fixture.run({"--csv", "--etm-output", "packets"});
  EXPECT_EQ(result.status, 0) << result.diagnostics;
  EXPECT_EQ(result.diagnostics.find("image"), std::string::npos);
  const auto csv = readTestTextFile(fixture.path("capture.TB.packets.csv"));
  EXPECT_EQ(csv.find("cycles,stream,type,packet,index,value,pc,address,packet_size,packet_bytes,note\n"), 0U);
  EXPECT_NE(csv.find(",34,ETMv3,p_hdr,,,,,1,88,"), std::string::npos);
  EXPECT_EQ(csv.find(",INSTRUCTION,"), std::string::npos);
  EXPECT_FALSE(std::filesystem::exists(fixture.path("capture.TB.instructions.csv")));
  EXPECT_FALSE(std::filesystem::exists(fixture.path("capture.TB.csv")));
}

TEST(CtraceUnitTests, testEtmFileDecodePacketsRejectCrcBeforeCreatingCsv)
{
  EtmFileFixture fixture;
  fixture.capture();
  const auto result = fixture.run({"--csv", "--etm-output", "packets", "--crc", "9ebed97e"});
  EXPECT_NE(result.status, 0);
  EXPECT_NE(result.diagnostics.find("--crc cannot be used with --etm-output packets"), std::string::npos);
  fixture.expectNoCsv();
}

TEST(CtraceUnitTests, testEtmFileDecodeEmptyConfiguredSourceKeepsSchemaBeforeFilters)
{
  for (const auto* mode : {"instructions", "packets"}) {
    EtmFileFixture fixture;
    fixture.capture("capture", EtmFileFixture::inventory(), false);
    const auto result = fixture.run({"--csv", "--etm-output", mode, "--type", "itm"});
    EXPECT_EQ(result.status, 0) << result.diagnostics;
    EXPECT_EQ(result.diagnostics.find("synchronization"), std::string::npos);
    EXPECT_EQ(result.diagnostics.find("SYNC"), std::string::npos);
    const auto lines = readTestLines(fixture.path(std::string("capture.TB.") + mode + ".csv"));
    ASSERT_EQ(lines.size(), 1U);
    EXPECT_EQ(lines.front(), std::string(mode) == "instructions"
        ? "cycles,stream,type,packet,index,value,pc,address,execution,note"
        : "cycles,stream,type,packet,index,value,pc,address,packet_size,packet_bytes,note");
    EXPECT_FALSE(std::filesystem::exists(fixture.path("capture.TB.csv")));
  }
}

TEST(CtraceUnitTests, testEtmFileDecodeDefaultWithoutOutputStillLoadsAndValidatesImage)
{
  EtmFileFixture valid;
  valid.capture();
  const auto result = valid.run({"--crc", "9ebed97e"});
  EXPECT_EQ(result.status, 0) << result.diagnostics;
  valid.expectNoCsv();
  EXPECT_FALSE(std::filesystem::exists(valid.path("capture.TB.ctf")));
  EtmFileFixture invalid;
  invalid.capture("capture", EtmFileFixture::inventory("missing.hex"));
  const auto rejected = invalid.run({});
  EXPECT_NE(rejected.status, 0);
  EXPECT_NE(rejected.diagnostics.find("Cannot open code image"), std::string::npos);
  invalid.expectNoCsv();
}

TEST(CtraceUnitTests, testEtmFileDecodeFilteredIncompleteEofKeepsFailureWithoutGlobalAbort)
{
  for (const auto* mode : {"instructions", "packets"}) {
    EtmFileFixture fixture;
    fixture.capture();
    const std::vector<std::uint8_t> bytes{
        0U, 0U, 0U, 0U, 0U, 0x80U, 0x08U, 0x20U, 0x01U, 0x10U, 0U, 0U, 0x88U, 0x66U, 0x95U};
    const auto raw = FormattedTraceTestSupport::memoryAlignedFrames({{34U, bytes}});
    writeTestFile(fixture.path("capture.TB.raw"), std::string(raw.begin(), raw.end()));
    const auto result = fixture.run({"--csv", "--etm-output", mode, "--type", "itm", "--verbose"});
    EXPECT_EQ(result.status, 1) << result.diagnostics;
    EXPECT_NE(result.diagnostics.find("incomplete_eot"), std::string::npos) << result.diagnostics;
    EXPECT_EQ(result.diagnostics.find("Decode aborted"), std::string::npos);
    const auto csv = readTestTextFile(fixture.path(std::string("capture.TB.") + mode + ".csv"));
    EXPECT_EQ(csv.find("Decode aborted"), std::string::npos);
    EXPECT_EQ(csv.find(",ETMv3,"), std::string::npos);
  }
}

TEST(CtraceUnitTests, testEtmFileDecodeAllReportsUnsupportedCtfWhileRetainingCsv)
{
  EtmFileFixture fixture;
  fixture.capture();
  const auto result = fixture.run({"--all"});
  EXPECT_NE(result.status, 0);
  EXPECT_NE(result.diagnostics.find("CTF output does not support selected ETM sources"), std::string::npos);
  const auto csv = readTestTextFile(fixture.path("capture.TB.instructions.csv"));
  EXPECT_NE(csv.find(",INSTRUCTION,"), std::string::npos);
  EXPECT_EQ(csv.find("Decode aborted"), std::string::npos);
  EXPECT_FALSE(std::filesystem::exists(fixture.path("capture.TB.ctf")));
  EXPECT_FALSE(std::filesystem::exists(fixture.path("capture.traceanalysis.xml")));
}

TEST(CtraceUnitTests, testEtmDirectoryJobContinuesOtherInputsAfterImagePreflightFailure)
{
  EtmFileFixture fixture;
  fixture.capture("Alpha", EtmFileFixture::inventory("missing.hex"));
  fixture.capture("Beta");
  CollectingDiagnosticSink diagnostics;
  CliOptions options;
  options.traceDir = fixture.path("").string();
  options.outputFormat = OutputFormat::Csv;
  YmlTraceRunConfigReader reader;
  TraceDirectoryJob(options, diagnostics, reader).run();
  EXPECT_GT(diagnostics.failureCount(), 0U);
  EXPECT_TRUE(diagnostics.containsMessage("Cannot open code image"));
  EXPECT_TRUE(diagnostics.containsContext("input", fixture.path("Alpha.TB.raw").string()));
  fixture.expectNoCsv("Alpha");
  const auto csv = readTestTextFile(fixture.path("Beta.TB.instructions.csv"));
  EXPECT_NE(csv.find(",INSTRUCTION,"), std::string::npos);
  EXPECT_TRUE(diagnostics.containsContext("input", fixture.path("Beta.TB.raw").string()));
}

TEST(CtraceUnitTests, testEtmFileDecodeDirectJobResolvesImageAgainstYamlDirectory)
{
  EtmFileFixture fixture;
  fixture.capture();
  auto config = YmlTraceRunConfigReader{}.read(fixture.path("capture.ctrace-run.yml").string());
  auto input = TraceRunDiscovery::resolveInput(config, {fixture.path("capture.TB.raw"), "TB"});
  CliOptions options;
  options.outputFormat = OutputFormat::Csv;
  options.crc = 0x9ebed97eU;
  CollectingDiagnosticSink diagnostics;
  FileDecodeJob(options, std::move(input), diagnostics).run();
  EXPECT_EQ(diagnostics.failureCount(), 0U);
  EXPECT_FALSE(diagnostics.containsMessage("checksum"));
  EXPECT_NE(readTestTextFile(fixture.path("capture.TB.instructions.csv")).find(",INSTRUCTION,"), std::string::npos);
}

TEST(CtraceUnitTests, testEtmFileDecodeRetainsConfirmedPrefixAfterInputReadFailure)
{
  // Cover both an empty read after a full chunk and EOF on a nonempty short read.
  for (const auto retainedBytes : {65536U, 65520U}) {
    SCOPED_TRACE(retainedBytes);
    EtmFileFixture fixture;
    fixture.capture();
    const auto rawPath = fixture.path("capture.TB.raw");
    auto bytes = readTestTextFile(rawPath);
    const auto payloadEnd = bytes.size();
    bytes.resize(131072U, '\0');
    bytes[payloadEnd] = '\x01'; // Switch the remaining formatter payload to NULL.
    writeTestFile(rawPath, bytes);
    YmlTraceRunConfigReader reader;
    auto input = TraceRunDiscovery::resolveInput(reader.read(fixture.path("capture.ctrace-run.yml").string()),
                                                 {rawPath, "TB"});
    std::filesystem::resize_file(rawPath, retainedBytes);
    CliOptions options;
    options.outputFormat = OutputFormat::Csv;
    CollectingDiagnosticSink diagnostics;
    FileDecodeJob job(options, std::move(input), diagnostics);
    EXPECT_NO_THROW(job.run());
    EXPECT_GT(diagnostics.failureCount(), 0U);
    const auto csv = readTestTextFile(fixture.path("capture.TB.instructions.csv"));
    EXPECT_NE(csv.find(",34,ETMv3,INSTRUCTION,,0xbf00,0x00001000,"), std::string::npos);
    EXPECT_NE(csv.find(",34,ETMv3,INSTRUCTION,,0xbf00,0x00001002,"), std::string::npos);
    EXPECT_NE(csv.find("Decode aborted; trace incomplete"), std::string::npos);
    EXPECT_EQ(csv.find(",eo_trace,"), std::string::npos);
  }
}

TEST(CtraceUnitTests, testEtmFileDecodeSkipsAnUnconfiguredTraceIdWithoutLosingConfirmedInstructions)
{
  EtmFileFixture fixture;
  fixture.capture();
  const auto rawPath = fixture.path("capture.TB.raw");
  auto bytes = readTestTextFile(rawPath);
  const auto unknown = FormattedTraceTestSupport::memoryAlignedFrames({{18U, {0x12U, 0x34U}}});
  bytes.append(unknown.begin(), unknown.end());
  writeTestFile(rawPath, bytes);
  auto input = TraceRunDiscovery::resolveInput(
      YmlTraceRunConfigReader{}.read(fixture.path("capture.ctrace-run.yml").string()), {rawPath, "TB"});
  CliOptions options;
  options.outputFormat = OutputFormat::Csv;
  CollectingDiagnosticSink diagnostics;
  FileDecodeJob(options, std::move(input), diagnostics).run();
  EXPECT_EQ(diagnostics.failureCount(), 0U);
  EXPECT_TRUE(diagnostics.containsMessage("skipping unsupported formatted CoreSight trace source"));
  EXPECT_TRUE(diagnostics.containsContext("stream", "18"));
  const auto csv = readTestTextFile(fixture.path("capture.TB.instructions.csv"));
  EXPECT_NE(csv.find(",34,ETMv3,INSTRUCTION,,0xbf00,0x00001000,"), std::string::npos);
  EXPECT_NE(csv.find(",34,ETMv3,INSTRUCTION,,0xbf00,0x00001002,"), std::string::npos);
  EXPECT_EQ(csv.find("Decode aborted"), std::string::npos);
}

/** @brief Fails once during ETM replay, then records the resulting completion diagnostics. */
class EtmReplayFailingDiagnosticSink final : public DiagnosticSink {
public:
  CollectingDiagnosticSink collected;
  bool failed = false;

protected:
  void write(const Event& event) override
  {
    if (!failed && event.message.find("No instruction image for source") != std::string::npos) {
      failed = true;
      throw std::runtime_error("synthetic ETM completion failure");
    }
    collected.report(event);
  }
};

TEST(CtraceUnitTests, testEtmFileDecodeCompletionFailurePreservesThePrimaryAbortAndOneUnfilteredMarker)
{
  for (const bool inputFailed : {false, true}) {
    SCOPED_TRACE(inputFailed);
    EtmFileFixture fixture;
    fixture.capture("capture", "");
    const auto rawPath = fixture.path("capture.TB.raw");
    if (inputFailed) {
      auto bytes = readTestTextFile(rawPath);
      const auto payloadEnd = bytes.size();
      bytes.resize(131072U, '\0');
      bytes[payloadEnd] = '\x01';
      writeTestFile(rawPath, bytes);
    }
    auto input = TraceRunDiscovery::resolveInput(
        YmlTraceRunConfigReader{}.read(fixture.path("capture.ctrace-run.yml").string()), {rawPath, "TB"});
    if (inputFailed) {
      std::filesystem::resize_file(rawPath, 65520U);
    }
    CliOptions options;
    options.outputFormat = OutputFormat::Csv;
    options.selection.types = {"itm"};
    EtmReplayFailingDiagnosticSink diagnostics;
    EXPECT_NO_THROW(FileDecodeJob(options, std::move(input), diagnostics).run());
    EXPECT_TRUE(diagnostics.failed);
    EXPECT_GT(diagnostics.failureCount(), 0U);
    const auto lines = readTestLines(fixture.path("capture.TB.instructions.csv"));
    ASSERT_GE(lines.size(), 2U);
    EXPECT_EQ(lines.back().find(",,error,,,,,,,Decode aborted; trace incomplete"), 0U);
    EXPECT_EQ(std::count_if(lines.begin(), lines.end(), [](const auto& line) {
      return line.find("Decode aborted; trace incomplete") != std::string::npos;
    }), 1);
    // Formatter byte-skip annotations retain their existing filter-independent policy.
    for (std::size_t index = 1U; index + 1U < lines.size(); ++index) {
      EXPECT_EQ(lines[index].find(",0,info,,,,,,,"), 0U);
      EXPECT_NE(lines[index].find("bytes skipped: null source ID"), std::string::npos);
    }
    const auto& events = diagnostics.collected.events();
    const auto abort = std::find_if(events.begin(), events.end(), [](const auto& event) {
      return event.message.find("Decode aborted; trace incomplete") != std::string::npos;
    });
    ASSERT_NE(abort, events.end());
    ASSERT_TRUE(abort->detailedMessage.has_value());
    if (inputFailed) {
      EXPECT_NE(abort->detailedMessage->find("failed to read input file"), std::string::npos);
      EXPECT_EQ(abort->detailedMessage->find("synthetic ETM completion failure"), std::string::npos);
      EXPECT_TRUE(diagnostics.collected.containsMessage("synthetic ETM completion failure"));
    } else {
      EXPECT_NE(abort->detailedMessage->find("synthetic ETM completion failure"), std::string::npos);
    }
  }
}
