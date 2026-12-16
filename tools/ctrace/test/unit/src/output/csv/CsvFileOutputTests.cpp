/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "TestPath.h"
#include "TestPlatform.h"
#include "TestSupport.h"
#include <gtest/gtest.h>
#include "TraceEvent.h"
#include "TraceSelection.h"
#include "csv/CsvFileOutput.h"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <ostream>
#include <streambuf>
#include <stdexcept>
#include <string>
#include <system_error>

/** @brief Selects which operation fails in a synthetic CSV stream. */
enum class CsvStreamFailure {
  Write,
  Flush,
};

/** @brief Implements write and flush failures for CSV lifecycle tests. */
class FailingCsvStreamBuffer final : public std::streambuf {
public:
  /** @brief Creates a buffer that fails at the selected operation. */
  explicit FailingCsvStreamBuffer(CsvStreamFailure failure)
    : m_failure(failure)
  {
  }

protected:
  /** @brief Accepts or rejects one output character. */
  int_type overflow(int_type character) override
  {
    return m_failure == CsvStreamFailure::Write ? traits_type::eof() : character;
  }

  /** @brief Accepts or rejects a stream flush. */
  int sync() override
  {
    return m_failure == CsvStreamFailure::Flush ? -1 : 0;
  }

private:
  CsvStreamFailure m_failure;
};

/** @brief Provides a CSV stream around a synthetic failing stream buffer. */
class FailingCsvStream final : public CsvFileOutput::Stream {
public:
  /** @brief Creates a stream that fails at the selected operation. */
  explicit FailingCsvStream(CsvStreamFailure failure)
    : m_buffer(failure),
      m_stream(&m_buffer)
  {
  }

  /** @brief Returns the synthetic output stream. */
  std::ostream& output() override
  {
    return m_stream;
  }

  /** @brief Flushes the synthetic output stream. */
  void close() override
  {
    m_stream.flush();
  }

private:
  FailingCsvStreamBuffer m_buffer;
  std::ostream m_stream;
};

TEST(CtraceUnitTests, testCsvFileOutputCriteria)
{
  const TemporaryTestPath outputPath("ctrace-filtered-output.csv");
  CsvFileOutput output(outputPath.path(), TraceSelection{{"itm"}, {1U, 2U}});
  output.start();

  const auto accepted = onStream(softwarePacket(1U, 1U, 0x41U), 2U);
  output.writeEvent(accepted);

  for (const auto stream : {3U, 0U}) {
    auto excluded = accepted;
    excluded = onStream(std::move(excluded), static_cast<std::uint8_t>(stream));
    output.writeEvent(excluded);
  }

  auto channelZero = accepted;
  std::get<SoftwareTraceEvent>(channelZero.payload).channel = 0U;
  output.writeEvent(channelZero);

  output.writeEvent(onRoute(issuePacket(TraceIssueCode::DecodeError), accepted.route));
  output.stop();

  ASSERT_TRUE(
      (readTestTextFile(outputPath.path()) ==
       "cycles,stream,type,index,value,pc,address,note\n,2,itm,1,0x41,,,\n,2,itm,0,0x41,,,\n"))
      << "CsvFileOutput criteria mismatch";

  const TemporaryTestPath errorOutputPath("ctrace-filtered-errors.csv");
  CsvFileOutput errorOutput(errorOutputPath.path(), TraceSelection{{"error"}, {}});
  errorOutput.start();
  errorOutput.writeEvent(issuePacket(TraceIssueCode::DecodeError, "decoder warning", TraceIssueSeverity::Warning));
  errorOutput.stop();
  ASSERT_TRUE(readTestTextFile(errorOutputPath.path()).find(",,error,,,,,Trace decode error\n") != std::string::npos)
      << "the error selector must include warning-severity decoder issue packets";
}

TEST(CtraceUnitTests, testCsvFileOutputRetainsAllByteSkipReasonsOutsideSelection)
{
  const TemporaryTestPath temporaryPath("ctrace-csv-byte-skip-test.csv");
  CsvFileOutput output(temporaryPath.path(), TraceSelection{{"itm"}, {7U}});
  output.writeByteSkip({0U, 9U});
  EXPECT_FALSE(std::filesystem::exists(temporaryPath.path()));
  output.start();
  output.writeByteSkip({16U, 5U});
  output.writeByteSkip({32U, 6U, TraceByteSkipReason::NullSourceId, 0U});
  output.writeByteSkip({48U, 7U, TraceByteSkipReason::ReservedSourceId, 127U});
  output.writeByteSkip({64U, 8U, TraceByteSkipReason::UnconfiguredSourceId, 42U});
  output.writeByteSkip({80U, 9U, TraceByteSkipReason::MissingSync, 1U});
  output.writeEvent(onStream(softwarePacket(1U, 1U, 'A'), 7U));
  output.writeEvent(onStream(softwarePacket(1U, 1U, 'B'), 1U));
  output.stop();
  output.writeByteSkip({96U, 2U});

  const auto lines = readTestLines(temporaryPath.path());
  ASSERT_EQ(lines.size(), 7U);
  EXPECT_EQ(lines[1], ",,info,,,,,5 bytes skipped: no source ID");
  EXPECT_EQ(lines[2], ",0,info,,,,,6 bytes skipped: null source ID");
  EXPECT_EQ(lines[3], ",127,info,,,,,7 bytes skipped: reserved source ID");
  EXPECT_EQ(lines[4], ",42,info,,,,,8 bytes skipped: unconfigured source ID");
  EXPECT_EQ(lines[5], ",1,info,,,,,9 bytes skipped: no SYNC");
  EXPECT_EQ(lines[6], ",7,itm,1,0x41,,,");
}

TEST(CtraceUnitTests, testCsvFileOutputRetainsRawTailOutsideSelection)
{
  const TemporaryTestPath temporaryPath("ctrace-csv-raw-tail-test.csv");
  CsvFileOutput output(temporaryPath.path(), TraceSelection{{"itm"}, {7U}});
  output.writeRawTail({0U, {0xffU}});
  EXPECT_FALSE(std::filesystem::exists(temporaryPath.path()));
  output.start();
  output.writeEvent(onStream(softwarePacket(1U, 1U, 'A'), 7U));
  output.writeEvent(onStream(softwarePacket(1U, 1U, 'B'), 1U));
  output.writeRawTail({16U, {0x00U, 0xabU, 0xffU}});
  output.stop();
  output.writeRawTail({32U, {0xffU}});

  const auto lines = readTestLines(temporaryPath.path());
  ASSERT_EQ(lines.size(), 3U);
  EXPECT_EQ(lines[1], ",7,itm,1,0x41,,,");
  EXPECT_EQ(lines[2], ",,error,,,,,Incomplete formatter frame at end of file; discarded bytes: 3");
}

TEST(CtraceUnitTests, testCsvFileOutputMatchesSpecification)
{
  const TemporaryTestPath temporaryPath("ctrace-csv-test.csv");
  const auto& csvPath = temporaryPath.path();

  CsvFileOutput output(csvPath);
  output.start();

  output.writeEvent(atCycle(TraceEvent{DwtDataTraceEvent{
                                2U,
                                4U,
                                0xfffffdf9U,
                                AccessType::Read,
                                DwtAddressFragment{2U, 0xfdf9U},
                                DwtAddressFragment{4U, 0x08001234U},
                            }},
                            949338400U));
  output.writeEvent(atCycle(TraceEvent{ExceptionTraceEvent{11U, ExceptionAction::Entered}}, 950364820U));
  output.writeEvent(atCycle(TraceEvent{PcSampleTraceEvent{0x08000100U}}, 950364900U));
  output.writeEvent(atCycle(TraceEvent{PcSampleTraceEvent{0U, PcSampleKind::Sleep}}, 950365000U));
  output.writeEvent(atCycle(TraceEvent{PcSampleTraceEvent{0U, PcSampleKind::TraceProhibited}}, 950365100U));

  output.stop();

  const auto lines = readTestLines(csvPath);

  ASSERT_TRUE(lines.size() == 6U) << "CSV specification row count mismatch";
  ASSERT_TRUE(lines[0] == "cycles,stream,type,index,value,pc,address,note") << "CSV specification header mismatch";
  ASSERT_TRUE(lines[1] == "949338400,,dwt,2,0xfffffdf9,0x08001234,0xfdf9,") << "CSV DWT row schema mismatch";
  ASSERT_TRUE(lines[2] == "950364820,,exception,11,0x1,,,") << "CSV exception state schema mismatch";
  ASSERT_TRUE(lines[3] == "950364900,,pcsample,,,0x08000100,,") << "CSV PC-sample row schema mismatch";
  EXPECT_EQ(lines[4], "950365000,,pcsample,,,,,CPU Sleeping");
  EXPECT_EQ(lines[5], "950365100,,pcsample,,,,,Trace prohibited");
}

TEST(CtraceUnitTests, testCsvFileOutputPreservesInterleavedRouteOrderAndOnlyWritesArchitecturalIds)
{
  const TemporaryTestPath temporaryPath("ctrace-csv-routes-test.csv");
  CsvFileOutput output(temporaryPath.path());
  const TraceRouteIdentity firstRoute{TraceRouteId{90U}, 7U};
  const TraceRouteIdentity secondRoute{TraceRouteId{4U}, 2U};
  const TraceRouteIdentity unformattedRoute{TraceRouteId{17U}, std::nullopt};

  output.start();
  output.writeEvent(onRoute(softwarePacket(1U, 1U, 'A'), firstRoute));
  output.writeEvent(onRoute(softwarePacket(2U, 1U, 'B'), secondRoute));
  output.writeEvent(onRoute(softwarePacket(3U, 1U, 'C'), firstRoute));
  output.writeEvent(onRoute(softwarePacket(4U, 1U, 'D'), unformattedRoute));
  output.stop();

  const auto lines = readTestLines(temporaryPath.path());
  ASSERT_EQ(lines.size(), 5U);
  EXPECT_EQ(lines[0], "cycles,stream,type,index,value,pc,address,note");
  EXPECT_EQ(lines[1], ",7,itm,1,0x41,,,");
  EXPECT_EQ(lines[2], ",2,itm,2,0x42,,,");
  EXPECT_EQ(lines[3], ",7,itm,3,0x43,,,");
  EXPECT_EQ(lines[4], ",,itm,4,0x44,,,");
}

TEST(CtraceUnitTests, testCsvFileOutputWritesTraceIssues)
{
  const TemporaryTestPath temporaryPath("ctrace-csv-issue-test.csv");
  const auto& csvPath = temporaryPath.path();

  CsvFileOutput output(csvPath);
  output.start();
  output.writeEvent(overflowPacket(1234));

  output.writeEvent(atCycle(issuePacket(TraceIssueCode::DataLoss, "trace data lost before resynchronization"), 1235U));
  output.stop();

  const auto lines = readTestLines(csvPath);

  ASSERT_TRUE(lines.size() == 3U) << "CSV issue row count mismatch";
  ASSERT_TRUE(lines[0] == "cycles,stream,type,index,value,pc,address,note") << "CSV issue header mismatch";
  ASSERT_TRUE(
      (lines[1] == "1234,,overflow,,,,,Trace overflow; timestamp discontinuity"))
      << "CSV overflow issue row mismatch";
  ASSERT_TRUE(lines[2] == "1235,,error,,,,,ITM data loss")
      << "CSV data-loss issue row mismatch";
}

TEST(CtraceUnitTests, testCsvFileOutputWritesDirectly)
{
  const TemporaryTestPath temporaryPath("ctrace-csv-direct-test");
  const auto& testRoot = temporaryPath.path();
  const auto csvPath = testRoot / std::filesystem::u8path(u8"Gr\u00f6\u00dfe.csv");
  writeTestFile(csvPath, "old-output\n");

  CsvFileOutput output(csvPath);
  output.start();
  ASSERT_TRUE(std::filesystem::is_regular_file(csvPath))
      << "CSV start must replace the existing target with the direct output file";
  TraceEvent packet = softwarePacket(1U, 1U, 'A');
  output.writeEvent(packet);
  output.abort();
  ASSERT_TRUE(!std::filesystem::exists(csvPath)) << "CSV abort must remove the incomplete direct output";

  writeTestFile(csvPath, "stale-output\n");
  output.start();
  output.writeEvent(packet);
  output.stop();
  const auto contents = readTestTextFile(csvPath);
  ASSERT_TRUE(contents.find("cycles,stream,type") == 0 && contents.find("stale-output") == std::string::npos)
      << "completed CSV output must directly replace the previous file";
  std::filesystem::remove(csvPath);

  std::filesystem::create_directory(csvPath);
  const auto rejectedDirectory = throwsException([&] {
    CsvFileOutput directoryOutput(csvPath);
    directoryOutput.start();
  });
  ASSERT_TRUE(rejectedDirectory && std::filesystem::is_directory(csvPath))
      << "CSV output must not delete a directory occupying its target path";
  std::filesystem::remove_all(testRoot);

  std::filesystem::create_directories(testRoot / "working");
  std::filesystem::create_directories(testRoot / "captures");
  const auto parentRelativePath = testRoot / "working" / ".." / "captures" / "output.csv";
  CsvFileOutput parentRelativeOutput(parentRelativePath);
  parentRelativeOutput.start();
  parentRelativeOutput.writeEvent(packet);
  parentRelativeOutput.stop();
  ASSERT_TRUE(std::filesystem::is_regular_file(testRoot / "captures" / "output.csv"))
      << "CSV output must accept a legitimate parent-relative trace path";
}

TEST(CtraceUnitTests, testCsvFileOutputReportsIdentityAndIgnoresClosedWrites)
{
  const TemporaryTestPath temporaryPath("ctrace-csv-identity-test.csv");
  CsvFileOutput output(temporaryPath.path(), TraceSelection{{"itm"}, {1U}});
  EXPECT_EQ(output.backendName(), "csv");
  EXPECT_EQ(output.targetPath(), temporaryPath.path().string());

  output.writeEvent(softwarePacket(1U));
  EXPECT_FALSE(std::filesystem::exists(temporaryPath.path()));
  output.start();
  output.writeEvent(softwarePacket(2U));
  output.stop();
  EXPECT_EQ(readTestLines(temporaryPath.path()).size(), 1U);
  output.stop();
  output.abort();
}

TEST(CtraceUnitTests, testCsvFileOutputRejectsUnsafeAndInvalidParents)
{
  for (const auto& path : {std::filesystem::path{}, std::filesystem::path("."), std::filesystem::path("..")}) {
    CsvFileOutput output(path);
    EXPECT_THROW(output.start(), std::invalid_argument);
  }

  const TemporaryTestPath regularParent("ctrace-csv-regular-parent-test");
  writeTestFile(regularParent.path(), "not a directory");
  CsvFileOutput childOfFile(regularParent.path() / "output.csv");
  EXPECT_THROW(childOfFile.start(), std::runtime_error);

  const TemporaryTestPath longNameRoot("ctrace-csv-long-name-test");
  longNameRoot.createDirectory();
  CsvFileOutput overlyLongName(longNameRoot.path() / std::string(1024U, 'x'));
  EXPECT_THROW(overlyLongName.start(), std::runtime_error);
}

TEST(CtraceUnitTests, testCsvFileOutputSupportsParentlessPath)
{
  const auto path = std::filesystem::path("ctrace-parentless-output-test.csv");
  std::error_code ignored;
  std::filesystem::remove(path, ignored);
  CsvFileOutput output(path);
  output.start();
  output.writeEvent(softwarePacket(1U));
  output.stop();
  EXPECT_TRUE(std::filesystem::is_regular_file(path));
  std::filesystem::remove(path, ignored);
}

TEST(CtraceUnitTests, testCsvFileOutputReportsInjectedStreamFailures)
{
  const TemporaryTestPath temporaryPath("ctrace-csv-stream-failure-test.csv");

  const auto factory = [](CsvStreamFailure failure) {
    return [failure](const std::filesystem::path&) { return std::make_unique<FailingCsvStream>(failure); };
  };

  CsvFileOutput writeFailure(temporaryPath.path(), {}, factory(CsvStreamFailure::Write));
  EXPECT_THROW(writeFailure.start(), std::runtime_error);

  CsvFileOutput flushFailure(temporaryPath.path(), {}, factory(CsvStreamFailure::Flush));
  flushFailure.start();
  EXPECT_THROW(flushFailure.stop(), std::runtime_error);

  CsvFileOutput openFailure(temporaryPath.path(), {},
                            [](const std::filesystem::path&) { return std::unique_ptr<CsvFileOutput::Stream>{}; });
  EXPECT_THROW(openFailure.start(), std::runtime_error);

  EXPECT_THROW((void)CsvFileOutput(temporaryPath.path(), {}, CsvFileOutput::StreamFactory{}), std::invalid_argument);
}

TEST(CtraceUnitTests, testCsvFileOutputReportsPseudoFilesystemOpenFailure)
{
  if (!TestPlatform::supports(TestPlatformCapability::LinuxSpecialFiles)) {
    GTEST_SKIP();
  }
  CsvFileOutput output(TestPlatform::creationFailurePath("ctrace-coverage-output.csv"));
  EXPECT_THROW(output.start(), std::runtime_error);
}

TEST(CtraceUnitTests, testCsvFileOutputReportsPermissionFailures)
{
  if (!TestPlatform::supports(TestPlatformCapability::PosixPermissions)) {
    GTEST_SKIP();
  }
  const TemporaryTestPath temporaryPath("ctrace-csv-permission-failure-test");
  const auto& root = temporaryPath.createDirectory();
  const auto outputPath = root / "output.csv";

  {
    CsvFileOutput output(outputPath);
    output.start();
    std::filesystem::permissions(root, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec);
  }
  std::filesystem::permissions(root, std::filesystem::perms::owner_all);
  EXPECT_TRUE(std::filesystem::is_regular_file(outputPath));

  std::filesystem::remove(outputPath);
  std::filesystem::permissions(root, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec);
  CsvFileOutput createFailure(root / "missing" / "output.csv");
  EXPECT_THROW(createFailure.start(), std::runtime_error);
  std::filesystem::permissions(root, std::filesystem::perms::owner_all);
}

TEST(CtraceUnitTests, testCsvFileOutputRetainsFilteredPrefixAndGlobalDecodeAbortOnce)
{
  for (const bool selectErrors : {false, true}) {
    const TemporaryTestPath outputPath("ctrace-partial-output.csv");
    const TraceDecodeAbort failure{0x100000001ULL, "bad \"header\", trace stopped"};
    CsvFileOutput output(outputPath.path(), TraceSelection{{selectErrors ? "error" : "itm"}, {7U}});
    output.stop(&failure);
    EXPECT_FALSE(std::filesystem::exists(outputPath.path()));
    output.start();
    output.writeEvent(onStream(softwarePacket(1U, 1U, 'A'), 7U));
    output.writeEvent(onStream(issuePacket(TraceIssueCode::DecodeError, "selected stream error"), 7U));
    output.writeEvent(onStream(issuePacket(TraceIssueCode::DecodeError, "excluded stream error"), 8U));
    output.stop(&failure);
    output.stop(&failure);
    output.abort();

    const auto lines = readTestLines(outputPath.path());
    ASSERT_EQ(lines.size(), 3U);
    EXPECT_EQ(lines[1], selectErrors ? ",7,error,,,,,Trace decode error" : ",7,itm,1,0x41,,,");
    EXPECT_EQ(lines[2], ",,error,,,,,Decode aborted; trace incomplete");
  }
}

TEST(CtraceUnitTests, testCsvFileOutputReportsFailureWritingOrClosingDecodeAbort)
{
  const TraceDecodeAbort failure{16U, "fatal decoder error"};
  for (const bool failWrite : {false, true}) {
    const TemporaryTestPath outputPath("ctrace-partial-output-failure.csv");
    FailingCsvStream* stream = nullptr;
    CsvFileOutput output(outputPath.path(), {}, [&](const std::filesystem::path&) {
      auto result = std::make_unique<FailingCsvStream>(CsvStreamFailure::Flush);
      stream = result.get();
      return result;
    });
    output.start();
    if (failWrite) {
      stream->output().setstate(std::ios::badbit);
    }
    EXPECT_THROW(output.stop(&failure), std::runtime_error);
    EXPECT_FALSE(std::filesystem::exists(outputPath.path()));
    EXPECT_NO_THROW(output.stop(&failure));
  }
}

TEST(CtraceUnitTests, testCsvFileOutputKeepsConfiguredEtmSchemaWhenFilteredAndOnAbort)
{
  for (const auto mode : {EtmOutputMode::Instructions, EtmOutputMode::Packets}) {
    const TemporaryTestPath outputPath("ctrace-etm-filtered-partial.csv");
    CsvFileOutput output(outputPath.path(), TraceSelection{{"itm"}, {3U}}, mode);
    output.start();
    EtmTraceEvent record;
    record.packet = "p_hdr";
    record.packetSize = 1U;
    record.packetBytes = {0x88U};
    output.writeEvent(onStream(TraceEvent{record}, 34U));
    output.writeEvent(onStream(softwarePacket(1U, 1U, 0x41U), 3U));
    const TraceDecodeAbort failure{16U, "fatal decoder error"};
    output.stop(&failure);
    output.stop(&failure);
    const auto lines = readTestLines(outputPath.path());
    ASSERT_EQ(lines.size(), 3U);
    if (mode == EtmOutputMode::Instructions) {
      EXPECT_EQ(lines[0], "cycles,stream,type,packet,index,value,pc,address,execution,note");
      EXPECT_EQ(lines[1], ",3,itm,,1,0x41,,,,");
      EXPECT_EQ(lines[2], ",,error,,,,,,,Decode aborted; trace incomplete");
    } else {
      EXPECT_EQ(lines[0], "cycles,stream,type,packet,index,value,pc,address,packet_size,packet_bytes,note");
      EXPECT_EQ(lines[1], ",3,itm,,1,0x41,,,,,");
      EXPECT_EQ(lines[2], ",,error,,,,,,,,Decode aborted; trace incomplete");
    }
  }
}
