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
    // Two Thumb NOPs at 0x1000.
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
    writeTraceBuffer(name, hasPayload);
  }

  void writeTraceBuffer(const std::string& name, bool hasPayload = true) const
  {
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

  void mixed(const std::vector<std::uint8_t>& etm, bool unknown = false)
  {
    capture("capture", "");
    const auto config = path("capture.ctrace-run.yml");
    writeTestFile(config, readTestTextFile(config) +
        "    - {ref: CM4/itm, type: itm, pname: CM4, stream: 1, index: 3}\n");
    const auto frames = FormattedTraceTestSupport::memoryAlignedFrames({
        {1U, FormattedTraceTestSupport::itmHardwareSync()},
        {1U, FormattedTraceTestSupport::itmSoftwarePacket(3U, 0x41U)},
        {34U, etm},
        {1U, FormattedTraceTestSupport::itmSoftwarePacket(3U, 0x42U)},
        {1U, FormattedTraceTestSupport::itmGlobalTimestampPacket(4096U)},
        {static_cast<std::uint8_t>(unknown ? 18U : 0U), {0U, 0U}}});
    writeTestFile(path("capture.TB.raw"), std::string(frames.begin(), frames.end()));
  }

  void halt(std::initializer_list<std::uint8_t> payload)
  {
    const auto yaml = std::filesystem::path{CTRACE_TEST_DATA_DIR} / "etm-conditions" / "TraceHalt.ctrace-run.yml";
    writeTestFile(path(yaml.filename().string()), readTestTextFile(yaml));
    std::vector<std::uint8_t> bytes(11U, 0U);
    bytes.insert(bytes.end(), {0x80U, 0x01U, 0x01U, 0U});
    bytes.insert(bytes.end(), payload);
    const auto frames = FormattedTraceTestSupport::memoryAlignedFrames({{1U, bytes}});
    writeTestFile(path("TraceHalt.TB.raw"), std::string(frames.begin(), frames.end()));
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

TEST(CtraceUnitTests, testEtmFileDecodeReconstructsInstructionsFromHex)
{
  EtmFileFixture fixture;
  fixture.capture();
  const auto result = fixture.run({"--csv", "--channel", "TB"});
  EXPECT_EQ(result.status, 0) << result.diagnostics;
  EXPECT_TRUE(result.output.empty());
  const auto csv = readTestTextFile(fixture.path("capture.TB.csv"));
  EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001000,,0xbf00,\n"), std::string::npos);
  EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001002,,0xbf00,\n"), std::string::npos);
  EXPECT_EQ(csv.find("packet fallback"), std::string::npos);
  EXPECT_FALSE(std::filesystem::exists(fixture.path("capture.TB.instructions.csv")));
  EXPECT_FALSE(std::filesystem::exists(fixture.path("capture.TB.packets.csv")));
  EXPECT_EQ(fixture.run({"--csv", "--instructions", "pc"}).status, 0);
  EXPECT_EQ(csv, readTestTextFile(fixture.path("capture.TB.csv")));
}

TEST(CtraceUnitTests, testEtmFileDecodeBindsUnnamedSingleProcessorImages)
{
  EtmFileFixture fixture;
  fixture.capture("capture", EtmFileFixture::inventory("image.hex", "hex", false), true, false);
  const auto result = fixture.run({"--csv"});
  EXPECT_EQ(result.status, 0) << result.diagnostics;
  const auto csv = readTestTextFile(fixture.path("capture.TB.csv"));
  EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001000,,0xbf00,"), std::string::npos);
  EXPECT_EQ(csv.find("packet fallback"), std::string::npos);
}

TEST(CtraceUnitTests, testEtmFileDecodeStartStopComparatorsDoNotRequireOrPopulateAnItmStream)
{
  for (const bool withItm : {false, true}) {
    SCOPED_TRACE(withItm);
    EtmFileFixture fixture;
    fixture.writeTraceBuffer("StartStop");
    const auto path = fixture.path("StartStop.ctrace-run.yml");
    const auto example = std::filesystem::path{CTRACE_TEST_DATA_DIR} / "etm-conditions" / path.filename();
    auto yaml = readTestTextFile(example);
    if (withItm) {
      yaml += "    - {ref: CM4/itm, type: itm, pname: CM4, stream: 1, index: 3}\n";
    }
    writeTestFile(path, yaml);
    const auto config = YmlTraceRunConfigReader{}.read(path.string());
    EXPECT_FALSE(config.traceFormat.has_value());
    const auto input = TraceRunDiscovery::resolveInput(config, {fixture.path("StartStop.TB.raw"), "TB"});
    EXPECT_EQ(input.format(), TraceRunFormat::Formatted);
    const auto& routes = input.metadata().routes();
    ASSERT_EQ(routes.size(), withItm ? 2U : 1U);
    if (withItm) {
      ASSERT_EQ(routes.front().sources.size(), 1U);
      EXPECT_EQ(routes.front().sources.front().type, "itm");
    }
    const auto& etm = routes.back();
    ASSERT_TRUE(etm.etmDecoder.has_value());
    ASSERT_EQ(etm.sources.size(), 3U);
    EXPECT_EQ(etm.sources[1].packets, (std::vector<std::string>{"I_SYNC", "I_SYNC_CYCLE"}));
    EXPECT_EQ(etm.sources[1].indices, (std::vector<std::uint32_t>{1U}));
    EXPECT_EQ(etm.sources[2].ref, "CM4/instructions:stop#0");
    EXPECT_TRUE(etm.sources[2].packets.empty());
    for (const auto packet : {"I_SYNC", "I_SYNC_CYCLE"}) {
      EXPECT_EQ(input.metadata().matchingReferences("etmv3", 34U, packet, 1U),
                std::vector<std::string>{"CM4/instructions:start#0"});
      EXPECT_TRUE(input.metadata().matchingReferences("etmv3", 34U, packet, 2U).empty());
    }
    const auto result = fixture.run({"--csv", "--channel", "TB"});
    EXPECT_EQ(result.status, 0) << result.diagnostics;
    const auto csv = readTestTextFile(fixture.path("StartStop.TB.csv"));
    EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001000,,0xbf00,"), std::string::npos);
  }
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
      const auto csv = readTestTextFile(fixture.path("capture.TB.csv"));
      EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001000,,0xbf00,"), std::string::npos);
      EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001002,,0xbf00,"), std::string::npos);
      EXPECT_EQ(csv.find("packet fallback"), std::string::npos);
    }
  }
}

TEST(CtraceUnitTests, testEtmFileDecodeLoadsImagesOnlyForSelectedTarget)
{
  EtmFileFixture fixture;
  fixture.capture("Alpha", EtmFileFixture::inventory("missing.hex"));
  fixture.capture("Beta");
  const auto result = fixture.run({"--csv", "--target", "Beta"});
  EXPECT_EQ(result.status, 0) << result.diagnostics;
  EXPECT_TRUE(std::filesystem::is_regular_file(fixture.path("Beta.TB.csv")));
  fixture.expectNoCsv("Alpha");
}

TEST(CtraceUnitTests, testEtmFileDecodeDoesNotUseAnotherProcessorsImage)
{
  EtmFileFixture fixture;
  fixture.capture("capture", EtmFileFixture::inventory() +
      "    - pname: CM7\n      file: missing-boot-CM7.axf\n      type: elf\n");
  const auto used = fixture.run({"--csv"});
  EXPECT_EQ(used.status, 0) << used.diagnostics;

  EtmFileFixture unmatched;
  unmatched.capture("capture", "  ctrace-images:\n    - pname: CM7\n      file: missing-boot-CM7.axf\n      type: elf\n");
  const auto rejected = unmatched.run({"--csv"});
  EXPECT_NE(rejected.status, 0);
  EXPECT_NE(rejected.diagnostics.find("No instruction image for ETM stream 34"), std::string::npos);
  unmatched.expectNoCsv();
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
  const auto result = fixture.run({"--csv", "--instructions", "packets"});
  EXPECT_EQ(result.status, 0) << result.diagnostics;
  EXPECT_EQ(result.diagnostics.find("image"), std::string::npos);
  const auto csv = readTestTextFile(fixture.path("capture.TB.csv"));
  EXPECT_EQ(csv.find("cycles,stream,type,packet,index,value,pc,address,opcode,note\n"), 0U);
  EXPECT_NE(csv.find(",34,etmv3,P_HDR,,,,,,\n"), std::string::npos);
  EXPECT_EQ(csv.find(",34,etmv3,,,"), std::string::npos);
  EXPECT_EQ(csv.find('='), std::string::npos);
}

TEST(CtraceUnitTests, testEtmFileDecodeNotesOnlyTheFirstPacketOfEachImageGap)
{
  EtmFileFixture fixture;
  fixture.capture();
  writeTestFile(fixture.path("image.hex"), ":0210000000BF2F\n:00000001FF\n");
  std::vector<std::uint8_t> bytes;
  // Alternate execution at the mapped NOP and the unmapped address, synchronizing before each.
  for (const auto address : {0x1000U, 0x2000U, 0x1000U, 0x2000U}) {
    const auto high = static_cast<std::uint8_t>(address >> 8U);
    bytes.insert(bytes.end(), {0U, 0U, 0U, 0U, 0U, 0x80U, 0x08U, 0x20U, 0x01U, high, 0U, 0U, 0x84U, 0x66U});
  }
  const auto raw = FormattedTraceTestSupport::memoryAlignedFrames({{34U, bytes}});
  writeTestFile(fixture.path("capture.TB.raw"), std::string(raw.begin(), raw.end()));
  const auto result = fixture.run({"--csv"});
  ASSERT_EQ(result.status, 0) << result.diagnostics;
  const auto warning = result.diagnostics.find("[warning] Instruction image gap");
  ASSERT_NE(warning, std::string::npos);
  EXPECT_EQ(result.diagnostics.find("[warning]", warning + 1U), std::string::npos);
  const auto lines = readTestLines(fixture.path("capture.TB.csv"));
  EXPECT_EQ(std::count(lines.begin(), lines.end(), ",34,etmv3,,,0x01,0x00001000,,0xbf00,"), 2);
  EXPECT_EQ(std::count_if(lines.begin(), lines.end(), [](const auto& line) {
    return line.find("Instruction image gap (packet fallback)") != std::string::npos;
  }), 2);
}

TEST(CtraceUnitTests, testEtmFileDecodeEmptyConfiguredSourceKeepsSchemaBeforeFilters)
{
  for (const auto* mode : {"pc", "packets"}) {
    EtmFileFixture fixture;
    fixture.capture("capture", EtmFileFixture::inventory(), false);
    const auto result = fixture.run({"--csv", "--instructions", mode, "--type", "itm"});
    EXPECT_EQ(result.status, 0) << result.diagnostics;
    EXPECT_EQ(result.diagnostics.find("synchronization"), std::string::npos);
    EXPECT_EQ(result.diagnostics.find("SYNC"), std::string::npos);
    const auto lines = readTestLines(fixture.path("capture.TB.csv"));
    ASSERT_EQ(lines.size(), 1U);
    EXPECT_EQ(lines.front(), "cycles,stream,type,packet,index,value,pc,address,opcode,note");
  }
}

TEST(CtraceUnitTests, testEtmFileDecodeDefaultWithoutOutputStillLoadsAndValidatesImage)
{
  EtmFileFixture valid;
  valid.capture();
  const auto result = valid.run({});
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
  for (const auto* mode : {"pc", "packets"}) {
    EtmFileFixture fixture;
    fixture.capture();
    const std::vector<std::uint8_t> bytes{
        0U, 0U, 0U, 0U, 0U, 0x80U, 0x08U, 0x20U, 0x01U, 0x10U, 0U, 0U, 0x88U, 0x66U, 0x95U};
    const auto raw = FormattedTraceTestSupport::memoryAlignedFrames({{34U, bytes}});
    writeTestFile(fixture.path("capture.TB.raw"), std::string(raw.begin(), raw.end()));
    const auto result = fixture.run({"--csv", "--instructions", mode, "--type", "error", "--verbose"});
    EXPECT_EQ(result.status, 1) << result.diagnostics;
    EXPECT_NE(result.diagnostics.find("INCOMPLETE_EOT."), std::string::npos) << result.diagnostics;
    EXPECT_EQ(result.diagnostics.find("Decode aborted"), std::string::npos);
    const auto csv = readTestTextFile(fixture.path("capture.TB.csv"));
    EXPECT_EQ(csv.find("Decode aborted"), std::string::npos);
    EXPECT_EQ(csv.find(",etmv3,"), std::string::npos);
  }
}

TEST(CtraceUnitTests, testEtmFileDecodeAllReportsUnsupportedCtfWhileRetainingCsv)
{
  EtmFileFixture fixture;
  fixture.capture();
  const auto result = fixture.run({"--all"});
  EXPECT_NE(result.status, 0);
  EXPECT_NE(result.diagnostics.find("CTF output does not support selected ETM sources"), std::string::npos);
  const auto csv = readTestTextFile(fixture.path("capture.TB.csv"));
  EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001000,,0xbf00,"), std::string::npos);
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
  const auto csv = readTestTextFile(fixture.path("Beta.TB.csv"));
  EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001000,,0xbf00,"), std::string::npos);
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
  CollectingDiagnosticSink diagnostics;
  FileDecodeJob(options, std::move(input), diagnostics).run();
  EXPECT_EQ(diagnostics.failureCount(), 0U);
  const auto csv = readTestTextFile(fixture.path("capture.TB.csv"));
  EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001000,,0xbf00,"), std::string::npos);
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
    const auto csv = readTestTextFile(fixture.path("capture.TB.csv"));
    EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001000,,0xbf00,"), std::string::npos);
    EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001002,,0xbf00,"), std::string::npos);
    EXPECT_NE(csv.find("Decode aborted; trace incomplete"), std::string::npos);
    EXPECT_EQ(csv.find(",EO_TRACE,"), std::string::npos);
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
  const auto csv = readTestTextFile(fixture.path("capture.TB.csv"));
  EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001000,,0xbf00,"), std::string::npos);
  EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001002,,0xbf00,"), std::string::npos);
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
    if (!failed && event.message.find("Instruction image gap") != std::string::npos) {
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
    fixture.elfImage("elsewhere.axf", 0x2000U, {0U, 0xbfU});
    fixture.capture("capture", EtmFileFixture::inventory("elsewhere.axf", "elf"));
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
    options.selection.types = {"overflow"};
    EtmReplayFailingDiagnosticSink diagnostics;
    EXPECT_NO_THROW(FileDecodeJob(options, std::move(input), diagnostics).run());
    EXPECT_TRUE(diagnostics.failed);
    EXPECT_GT(diagnostics.failureCount(), 0U);
    const auto lines = readTestLines(fixture.path("capture.TB.csv"));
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

TEST(CtraceUnitTests, testEtmMixedInputExcludesMalformedSourceBeforeImageOrDecoderSetup)
{
  for (const bool unknown : {false, true}) {
    EtmFileFixture fixture;
    fixture.mixed({0U, 0U, 0U, 0U, 0U, 0x80U, 0x08U, 0x20U, 1U, 0x10U, 0U, 0U, 0x95U}, unknown);
    for (const auto selection : {"--type=itm", "--stream=1"}) {
      const auto result = fixture.run({"--csv", selection});
      ASSERT_EQ(result.status, 0) << result.diagnostics;
      EXPECT_EQ(result.diagnostics.find("stream=34"), std::string::npos) << result.diagnostics;
      EXPECT_EQ(result.diagnostics.find("stream=18") != std::string::npos, unknown);
      const auto csv = readTestTextFile(fixture.path("capture.TB.csv"));
      EXPECT_NE(csv.find(",1,itm,,3,0x41,,,,"), std::string::npos) << csv;
      EXPECT_NE(csv.find(",1,itm,,3,0x42,,,,"), std::string::npos) << csv;
      EXPECT_EQ(csv.find(",34,"), std::string::npos) << csv;
      EXPECT_EQ(csv.find(",18,info,") != std::string::npos, unknown);
    }
    const auto active = fixture.run({"--csv", "--instructions=packets", "--type=etmv3", "--verbose"});
    EXPECT_NE(active.status, 0);
    EXPECT_NE(active.diagnostics.find("INCOMPLETE_EOT."), std::string::npos) << active.diagnostics;
  }
}

TEST(CtraceUnitTests, testEtmDiagnosticFiltersPreserveDecoderAndImageRequirements)
{
  EtmFileFixture fixture;
  fixture.capture("capture", "");
  for (const auto type : {"error", "overflow", "etmv3"}) {
    const auto result = fixture.run({"--csv", "--type", type, "--stream", "34"});
    EXPECT_NE(result.status, 0);
    EXPECT_NE(result.diagnostics.find("No instruction image for ETM stream 34"), std::string::npos);
    fixture.expectNoCsv();
  }
  EXPECT_NE(fixture.run({"--type", "itm", "--stream", "1"}).status, 0);
  fixture.expectNoCsv();
  EXPECT_EQ(fixture.run({"--csv", "--type", "error", "overflow", "--instructions=packets"}).status, 0);
  EXPECT_EQ(fixture.run({"--csv", "--type", "error", "overflow", "--stream", "1"}).status, 0);
  EXPECT_EQ(fixture.run({"--csv", "--type", "trigger"}).status, 0);
}

TEST(CtraceUnitTests, testEtmMixedGlobalTimestampsSelectSourcesWithoutImages)
{
  EtmFileFixture fixture;
  // I-Sync and a full ETMv3 timestamp followed by an equal partial update.
  fixture.mixed({0U, 0U, 0U, 0U, 0U, 0x80U, 0x08U, 0x20U, 1U, 0x10U, 0U, 0U,
                 0x42U, 0x80U, 0xa0U, 0x80U, 0x80U, 0x80U, 0x80U, 0U, 0x42U, 0U});
  for (const auto streams : {"1", "34", "both"}) {
    const auto result = std::string(streams) == "both" ? fixture.run({"--csv", "--type", "global_ts"})
        : fixture.run({"--csv", "--type", "global_ts", "--stream", streams});
    ASSERT_EQ(result.status, 0) << result.diagnostics;
    const auto lines = readTestLines(fixture.path("capture.TB.csv"));
    EXPECT_EQ(std::count(lines.begin(), lines.end(), "4096,1,global_ts,,,,,,,"),
              std::string(streams) == "34" ? 0 : 1);
    EXPECT_EQ(std::count(lines.begin(), lines.end(), "4096,34,global_ts,,,,,,,"),
              std::string(streams) == "1" ? 0 : 2) << readTestTextFile(fixture.path("capture.TB.csv"));
  }
}

TEST(CtraceUnitTests, testEtmHaltOnlyMapsMasksAndFiltersOneStreamlessRequestPerMatch)
{
  EtmFileFixture fixture;
  fixture.halt({0x75U, 0x74U, 0x71U});
  const auto path = fixture.path("TraceHalt.TB.csv");
  const std::string trigger = ",,trigger,,,,,,,ETMv4 stream 1 (tracehalt#0)";
  for (const auto mode : {"pc", "packets"}) {
    const auto result = fixture.run({"--csv", "--instructions", mode});
    ASSERT_EQ(result.status, 0) << result.diagnostics;
    const auto lines = readTestLines(path);
    const auto csv = readTestTextFile(path);
    EXPECT_EQ(std::count(lines.begin(), lines.end(), trigger), 2) << csv;
    if (std::string(mode) == "pc") {
      EXPECT_NE(csv.find(",1,etmv4,I_EVENT,0,,,,,\n,1,etmv4,I_EVENT,2,,,,,\n" + trigger), std::string::npos) << csv;
      EXPECT_EQ(std::count(lines.begin(), lines.end(), ",1,etmv4,I_EVENT,2,,,,,"), 2);
    } else {
      EXPECT_NE(csv.find(",1,etmv4,I_EVENT,,0x05,,,,\n" + trigger),
                std::string::npos) << csv;
      EXPECT_NE(csv.find(",1,etmv4,I_EVENT,2,0x04,,,,"), std::string::npos);
      EXPECT_NE(csv.find(",1,etmv4,I_EVENT,0,0x01,,,,"), std::string::npos);
    }
  }
  EXPECT_EQ(fixture.run({"--csv", "--type=trigger"}).status, 0);
  const auto lines = readTestLines(path);
  EXPECT_EQ(std::count(lines.begin(), lines.end(), trigger), 2);
  EXPECT_EQ(readTestTextFile(path).find(",etmv4,"), std::string::npos);
  for (const auto stream : {"1", "0"}) {
    EXPECT_EQ(fixture.run({"--csv", "--type", "trigger", "--stream", stream}).status, 0);
    EXPECT_EQ(readTestTextFile(path).find(",trigger,"), std::string::npos);
  }
}

TEST(CtraceUnitTests, testEtmTimestampPairAndLocalDeltaRemainInDifferentClockDomains)
{
  EtmFileFixture fixture;
  fixture.halt({0x03U, 0x80U, 0x20U, 0x0cU, 0x02U, 0U});
  for (const auto mode : {"pc", "packets"}) {
    const auto result = fixture.run({"--csv", "--instructions", mode});
    ASSERT_EQ(result.status, 0) << result.diagnostics;
    const auto lines = readTestLines(fixture.path("TraceHalt.TB.csv"));
    EXPECT_EQ(std::count(lines.begin(), lines.end(), "4096,1,global_ts,,,,,,,"), 2);
    const auto first = std::find_if(lines.begin(), lines.end(), [](const auto& line) {
      return line.find(",1,etmv4,I_TIMESTAMP,,0x1000,,,,") == 0U;
    });
    ASSERT_GE(lines.end() - first, 3) << readTestTextFile(fixture.path("TraceHalt.TB.csv"));
    EXPECT_EQ(first[1], "4096,1,global_ts,,,,,,,");
    if (std::string(mode) == "pc") {
      EXPECT_EQ(first[2], ",1,etmv4,CYCLE_COUNT,,0x0C,,,,");
    } else {
      EXPECT_EQ(*first, ",1,etmv4,I_TIMESTAMP,,0x1000,,,,");
      EXPECT_EQ(first[2].find(",1,etmv4,I_TIMESTAMP,"), 0U);
    }
  }
}

TEST(CtraceUnitTests, testEtmLoopbackMatchesAllApplicableSettingsWithoutDuplicatingOutput)
{
  EtmFileFixture fixture;
  fixture.halt({0x75U});
  const auto path = fixture.path("TraceHalt.ctrace-run.yml");
  const auto yaml = readTestTextFile(path) +
      "    - {ref: tracehalt#1, type: etmv4, stream: 1, packet: I_EVENT, index: 0}\n";
  writeTestFile(path, yaml);
  auto resolve = [&] {
    return TraceRunDiscovery::resolveInput(YmlTraceRunConfigReader{}.read(path.string()),
                                            {fixture.path("TraceHalt.TB.raw"), "TB"});
  };
  const auto input = resolve();
  const auto& metadata = input.metadata();
  const std::vector<std::string> refs{"tracehalt#0", "tracehalt#1"};
  EXPECT_EQ(metadata.matchingReferences("etmv4", 1U, "I_EVENT", 0U), refs);
  EXPECT_EQ(metadata.matchingReferences("etmv4", 1U, "I_EVENT"), refs);
  EXPECT_TRUE(metadata.matchingReferences("etmv4", 1U, "I_EVENT", 2U).empty());
  EXPECT_TRUE(metadata.matchingReferences("etmv4", 2U, "I_EVENT").empty());
  EXPECT_EQ(metadata.matchingReferences("trigger"), std::vector<std::string>{"tracehalt#0"});
  EXPECT_TRUE(metadata.matchingReferences("trigger", 1U).empty());
  const auto result = fixture.run({"--csv"});
  ASSERT_EQ(result.status, 0) << result.diagnostics;
  const auto lines = readTestLines(fixture.path("TraceHalt.TB.csv"));
  EXPECT_EQ(std::count(lines.begin(), lines.end(), ",,trigger,,,,,,,ETMv4 stream 1"), 1);

  writeTestFile(path, yaml +
      "    - {ref: timesync, type: etmv4, stream: 1, packet: I_TIMESTAMP}\n"
      "    - {ref: timestamps, type: etmv4, stream: 1, packet: [I_CCNT_F1, I_CCNT_F2, I_CCNT_F3]}\n");
  const auto timing = resolve();
  EXPECT_EQ(timing.metadata().matchingReferences("etmv4", 1U, "I_CCNT_F2"), std::vector<std::string>{"timestamps"});
  EXPECT_EQ(timing.metadata().matchingReferences("etmv4", 1U, "I_TIMESTAMP"), std::vector<std::string>{"timesync"});
  EXPECT_TRUE(timing.metadata().matchingReferences("etmv4", 1U, "CYCLE_COUNT").empty());
}

TEST(CtraceUnitTests, testEtmInstructionConfigurationPreventsHaltOnlyClassification)
{
  for (const bool setup : {false, true}) {
    EtmFileFixture fixture;
    fixture.halt({0x71U});
    const auto path = fixture.path("TraceHalt.ctrace-run.yml");
    auto yaml = readTestTextFile(path);
    if (setup) {
      yaml.insert(yaml.find("  ctrace-disable:"), "    - instructions:\n");
    } else {
      yaml += "    - {ref: instructions, type: etmv4, stream: 1}\n";
    }
    writeTestFile(path, yaml);
    const auto rejected = fixture.run({"--csv"});
    EXPECT_NE(rejected.status, 0);
    EXPECT_NE(rejected.diagnostics.find("No instruction image"), std::string::npos) << rejected.diagnostics;
    const auto selected = fixture.run({"--csv", "--type", "trigger"});
    EXPECT_EQ(selected.status, 0) << selected.diagnostics;
    EXPECT_NE(readTestTextFile(fixture.path("TraceHalt.TB.csv")).find(",,trigger,"), std::string::npos);
  }
}

TEST(CtraceUnitTests, testEtmNamedBufferKeepsSharedSchemaAndSyncReason)
{
  EtmFileFixture fixture;
  fixture.capture();
  const auto path = fixture.path("capture.TB_aux.raw");
  std::filesystem::rename(fixture.path("capture.TB.raw"), path);
  const auto result = fixture.run({"--csv", "--channel", "TB_aux", "--target", "capture"});
  ASSERT_EQ(result.status, 0) << result.diagnostics;
  const auto csv = readTestTextFile(fixture.path("capture.TB_aux.csv"));
  EXPECT_NE(csv.find(",34,etmv3,I_SYNC,1,"), std::string::npos);
  EXPECT_NE(csv.find(",34,etmv3,,,0x01,0x00001000,,0xbf00,"), std::string::npos);
  EXPECT_FALSE(std::filesystem::exists(fixture.path("capture.TB.csv")));
}

TEST(CtraceUnitTests, testEtmOverflowFilterKeepsSourceFailuresVisibleOnCli)
{
  EtmFileFixture fixture;
  fixture.halt({0U, 0x05U, 0x95U});
  const auto result = fixture.run({"--csv", "--type=overflow"});
  EXPECT_NE(result.status, 0) << result.diagnostics;
  EXPECT_NE(result.diagnostics.find("[error]"), std::string::npos);
  const auto csv = readTestTextFile(fixture.path("TraceHalt.TB.csv"));
  EXPECT_NE(csv.find(",1,overflow,"), std::string::npos) << csv;
  EXPECT_EQ(csv.find(",error,"), std::string::npos) << csv;
}

TEST(CtraceUnitTests, testEtmEventOnlyEmptyAndUnsynchronizedSources)
{
  EtmFileFixture fixture;
  fixture.halt({});
  const auto path = fixture.path("TraceHalt.TB.raw");
  writeTestFile(path, "");
  EXPECT_EQ(fixture.run({}).status, 0);
  const auto raw = FormattedTraceTestSupport::memoryAlignedFrames({{1U, {0x75U, 0x74U}}});
  writeTestFile(path, std::string(raw.begin(), raw.end()));
  EXPECT_NE(fixture.run({"--csv"}).status, 0);
  EXPECT_EQ(readTestTextFile(fixture.path("TraceHalt.TB.csv")).find(",trigger,"), std::string::npos);
}
