/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "TestSupport.h"
#include <gtest/gtest.h>
#include "CliOptions.h"
#include "CliParser.h"
#include <cstdint>
#include <exception>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/** @brief Parses a compact command-line argument list. */
static CliOptions parse(std::initializer_list<const char*> arguments)
{
  return CliParser::parse(std::vector<std::string>(arguments.begin(), arguments.end()));
}

/** @brief Parses and validates a compact command-line argument list. */
static CliOptions parseAndValidate(std::initializer_list<const char*> arguments)
{
  auto options = parse(arguments);
  CliParser::validate(options);
  return options;
}

/** @brief Tests whether CLI validation reports expected text. */
static bool validationErrorContains(std::initializer_list<const char*> arguments, std::string_view expected)
{
  return throwsWithMessage(
      [&arguments] { (void)parseAndValidate(arguments); },
      expected);
}

/** @brief Tests whether parsing the supplied command line fails. */
static bool parseFails(std::initializer_list<const char*> arguments)
{
  return throwsException<std::exception>([&arguments] { (void)parse(arguments); });
}

/** @brief Requires a command line to select the expected output format. */
static void expectOutputFormat(std::initializer_list<const char*> arguments, OutputFormat expected)
{
  EXPECT_EQ(parseAndValidate(arguments).outputFormat, expected);
}

TEST(CtraceUnitTests, testCliParserOutputOptions)
{
  const auto all = parseAndValidate(
      {"ctrace", ".trace", "--all", "--target", "Board.Debug", "--type", "dwt", "itm", "--stream", "1", "2"});
  ASSERT_TRUE(all.traceDir == std::optional<std::string>(".trace")) << "CliParser trace directory mismatch";
  ASSERT_TRUE(all.targetName == std::optional<std::string>("Board.Debug")) << "CliParser target mismatch";
  ASSERT_TRUE(all.outputFormat == OutputFormat::All) << "CliParser all output mismatch";
  ASSERT_TRUE(all.selection.types == std::vector<std::string>({"dwt", "itm"})) << "CliParser type filter mismatch";
  ASSERT_TRUE(all.selection.streams == std::vector<std::uint8_t>({1U, 2U})) << "CliParser stream filter mismatch";

  const auto knownTypes = parseAndValidate({"ctrace", ".trace", "--type", "event", "pmu", "pcsample"});
  ASSERT_TRUE(knownTypes.selection.types == std::vector<std::string>({"event", "pmu", "pcsample"}))
      << "CliParser known packet-type filter mismatch";

  expectOutputFormat({"ctrace", ".trace"}, OutputFormat::None);
  expectOutputFormat({"ctrace", ".trace", "--csv"}, OutputFormat::Csv);
  expectOutputFormat({"ctrace", ".trace", "--ctf"}, OutputFormat::Ctf);
  expectOutputFormat({"ctrace", ".trace", "-a"}, OutputFormat::All);
  expectOutputFormat({"ctrace", ".trace", "--csv", "--ctf"}, OutputFormat::All);

  const auto version = parseAndValidate({"ctrace", "-V"});
  ASSERT_TRUE(version.version) << "CliParser short version alias mismatch";

  const auto help = parseAndValidate({"ctrace", "--help"});
  ASSERT_TRUE(help.help) << "CliParser help option mismatch";
  const auto shortHelp = parseAndValidate({"ctrace", "-h"});
  ASSERT_TRUE(shortHelp.help) << "CliParser short help alias mismatch";
  const auto helpText = CliParser::helpString();
  ASSERT_TRUE(helpText.find("--help") == std::string::npos) << "CliParser help text must hide --help";
  for (const auto expected : {
           "Generate only CSV output",
           "Generate only CTF / Trace Compass XML output",
           "Generate CSV and CTF / XML output",
           "Filter output for specific packet types (default: all)",
           "Filter output for specific streams (default: all)",
           "Specify a trace solution-set (default: all)",
           "Select an input channel (repeatable; default: all)",
           "Print version",
           "Show detailed diagnostics and processing information",
       }) {
    ASSERT_TRUE(helpText.find(expected) != std::string::npos) << "CliParser help text differs from the specification";
  }

  const auto trailingTraceDirectory =
      parseAndValidate({"ctrace", "--type", "dwt", "itm", "--stream", "1", "2", "--all", "--", ".trace"});
  ASSERT_TRUE(trailingTraceDirectory.traceDir == std::optional<std::string>(".trace"))
      << "CliParser must accept a delimited trace directory after selector options";
  ASSERT_TRUE(trailingTraceDirectory.selection.types == std::vector<std::string>({"dwt", "itm"}) &&
              trailingTraceDirectory.selection.streams == std::vector<std::uint8_t>({1U, 2U}))
      << "CliParser trailing trace directory must preserve selector values";
}

TEST(CtraceUnitTests, testCliParserRepeatsExactInputChannelsIndependentlyOfOutputFilters)
{
  EXPECT_TRUE(parseAndValidate({"ctrace", ".trace"}).channels.empty());

  const auto selected = parseAndValidate(
      {"ctrace", ".trace", "--target", "Board.Debug", "--type", "dwt", "itm", "-c", "SWO", "--stream", "1", "2",
       "--channel=TB", "-c", "TB_ETB-0", "--channel", "TB_buffer_1", "-c", "SWO", "--all"});
  EXPECT_EQ(selected.channels, (std::vector<std::string>{"SWO", "TB", "TB_ETB-0", "TB_buffer_1", "SWO"}));
  EXPECT_EQ(selected.traceDir, std::optional<std::string>(".trace"));
  EXPECT_EQ(selected.targetName, std::optional<std::string>("Board.Debug"));
  EXPECT_EQ(selected.outputFormat, OutputFormat::All);
  EXPECT_EQ(selected.selection.types, (std::vector<std::string>{"dwt", "itm"}));
  EXPECT_EQ(selected.selection.streams, (std::vector<std::uint8_t>{1U, 2U}));

  const auto trailingTraceDirectory =
      parseAndValidate({"ctrace", "--channel", "TB_ETB_0", ".trace", "-c", "SWO"});
  EXPECT_EQ(trailingTraceDirectory.traceDir, std::optional<std::string>(".trace"));
  EXPECT_EQ(trailingTraceDirectory.channels, (std::vector<std::string>{"TB_ETB_0", "SWO"}));

  const auto delimitedTraceDirectory = parseAndValidate({"ctrace", "-c", "SWO", "--", ".trace"});
  EXPECT_EQ(delimitedTraceDirectory.traceDir, std::optional<std::string>(".trace"));
  EXPECT_EQ(delimitedTraceDirectory.channels, (std::vector<std::string>{"SWO"}));
  EXPECT_NE(CliParser::helpString().find("--channel"), std::string::npos);
}

TEST(CtraceUnitTests, testCliParserRejectsUnsupportedOrMalformedInputChannels)
{
  for (const auto* channel : {"ER", "swo", "SwO", "tb", "TB_", "TBish", "TB_bad.name", "TB_bad name",
                             "TB_\xC3\x84", "TB_../other", "TB_bad/name", "TB_bad\\name", "TB_*", "SWO,TB",
                             "TB_ETB_0,", " SWO", "SWO "}) {
    SCOPED_TRACE(channel);
    EXPECT_TRUE(validationErrorContains({"ctrace", ".trace", "--channel", channel}, "Invalid --channel value:"));
  }
  EXPECT_TRUE(validationErrorContains({"ctrace", ".trace", "-c", "ER", "-c", "SWO"},
                                     "Invalid --channel value: ER"));
  EXPECT_TRUE(validationErrorContains({"ctrace", ".trace", "--channel=SWO,TB", "-c", "SWO"},
                                     "Invalid --channel value: SWO,TB"));
}

TEST(CtraceUnitTests, testCliParserRequiresOneValuePerInputChannelOption)
{
  EXPECT_TRUE(parseFails({"ctrace", ".trace", "--channel"}));
  EXPECT_TRUE(parseFails({"ctrace", ".trace", "-c"}));
  EXPECT_TRUE(validationErrorContains({"ctrace", ".trace", "--channel="}, "Missing value for --channel"));
  EXPECT_TRUE(validationErrorContains({"ctrace", ".trace", "-c", ""}, "Missing value for --channel"));
  EXPECT_TRUE(validationErrorContains({"ctrace", ".trace", "--channel", "--csv"}, "Missing value for --channel"));
  EXPECT_TRUE(validationErrorContains({"ctrace", ".trace", "-c", "--"}, "Missing value for --channel"));
  EXPECT_TRUE(validationErrorContains({"ctrace", ".trace", "-c", "SWO", "TB"},
                                     "Unexpected positional argument: TB"));
}

TEST(CtraceUnitTests, testCliParserInputChannelsPreserveHelpAndVersionValidation)
{
  const auto help = parseAndValidate({"ctrace", "--help", "--channel", "ER"});
  EXPECT_TRUE(help.help);
  EXPECT_EQ(help.channels, (std::vector<std::string>{"ER"}));
  EXPECT_TRUE(parseFails({"ctrace", "--help", "--channel="}));

  const auto version = parseAndValidate({"ctrace", "--version", "-c", "SWO"});
  EXPECT_TRUE(version.version);
  EXPECT_EQ(version.channels, (std::vector<std::string>{"SWO"}));
  EXPECT_TRUE(validationErrorContains({"ctrace", "--version", "--channel", "ER"},
                                     "Invalid --channel value: ER"));
}

TEST(CtraceUnitTests, testCliParserVerboseDoesNotChangeVersionOrOutputSelection)
{
  EXPECT_FALSE(parseAndValidate({"ctrace", ".trace"}).verbose);
  EXPECT_FALSE(parseAndValidate({"ctrace", ".trace", "--verbose=false"}).verbose);
  EXPECT_TRUE(parseAndValidate({"ctrace", ".trace", "--verbose=true"}).verbose);
  const auto verbose = parseAndValidate({"ctrace", ".trace", "--verbose", "--csv"});
  EXPECT_TRUE(verbose.verbose);
  EXPECT_FALSE(verbose.version);
  EXPECT_EQ(verbose.outputFormat, OutputFormat::Csv);
  const auto shortVerbose = parseAndValidate({"ctrace", ".trace", "-v"});
  EXPECT_TRUE(shortVerbose.verbose);
  EXPECT_FALSE(shortVerbose.version);
  const auto version = parseAndValidate({"ctrace", "-V"});
  EXPECT_TRUE(version.version);
  EXPECT_FALSE(version.verbose);
  const auto both = parseAndValidate({"ctrace", "-v", "-V"});
  EXPECT_TRUE(both.verbose);
  EXPECT_TRUE(both.version);
  const auto filtered = parseAndValidate({"ctrace", ".trace", "--type", "itm", "--verbose", "--stream", "7"});
  EXPECT_TRUE(filtered.verbose);
  EXPECT_EQ(filtered.selection.types, std::vector<std::string>{"itm"});
  EXPECT_EQ(filtered.selection.streams, std::vector<std::uint8_t>{7U});
  EXPECT_NE(CliParser::helpString().find("--verbose"), std::string::npos);
}

TEST(CtraceUnitTests, testCliParserRejectsInvalidSelections)
{
  ASSERT_TRUE(validationErrorContains({"ctrace", "-V", "--type", "DWT"}, "Invalid --type value: DWT"))
      << "--version must not bypass packet type validation";

  ASSERT_TRUE(validationErrorContains({"ctrace"}, "Specify <trace-dir>"))
      << "CliParser should require a trace directory";

  ASSERT_TRUE(validationErrorContains({"ctrace", ".trace", "--type", "invalid"}, "Invalid --type value"))
      << "CliParser should reject invalid packet types";
  ASSERT_TRUE(validationErrorContains({"ctrace", ".trace", "--type", "dwt", "invalid", "--all"},
                                      "Invalid --type value: invalid"))
      << "CliParser should reject an invalid selector after a valid selector";

  ASSERT_TRUE(validationErrorContains({"ctrace", ".trace", "--type", "DWT"}, "Invalid --type value: DWT"))
      << "CliParser should enforce case-sensitive packet type names";

  ASSERT_TRUE(parseFails({"ctrace", ".trace", "--type=dwt,event"}))
      << "CliParser should accept only the specified space-separated selectors";
}

TEST(CtraceUnitTests, testCliParserStreamRangeAndUnknownOptions)
{
  const auto traceBusZero = parse({"ctrace", ".trace", "--stream", "0"});
  ASSERT_TRUE(traceBusZero.selection.streams == std::vector<std::uint8_t>({0U}))
      << "CliParser must accept Trace Bus ID 0 for unformatted input";

  for (const auto* stream : {"112", "255"}) {
    ASSERT_TRUE(validationErrorContains({"ctrace", ".trace", "--stream", stream}, "CoreSight Trace Bus ID"))
        << std::string("CliParser accepted invalid Trace Bus ID ") + stream;
  }

  ASSERT_TRUE(parseFails({"ctrace", ".trace", "--unknown"})) << "CliParser should reject unknown options";
  ASSERT_TRUE(parseFails({"ctrace", ".trace", "--stream", "invalid"}))
      << "CliParser should reject non-numeric stream IDs";
  ASSERT_TRUE(parseFails({"ctrace", ".trace", "--stream", "1x"}))
      << "CliParser should reject trailing stream ID characters";
  ASSERT_TRUE(parseFails({"ctrace", ".trace", "--stream", "999999999999999999999"}))
      << "CliParser should reject overflowing stream IDs";
  ASSERT_TRUE(parseFails({"ctrace", ".trace", "--type="})) << "CliParser should reject an empty inline selector";
  ASSERT_TRUE(parseFails({"ctrace", ".trace", "--type"})) << "CliParser should require at least one selector value";
  ASSERT_TRUE(parseFails({"ctrace", ".trace", "unexpected"})) << "CliParser should reject a second positional argument";
}

TEST(CtraceUnitTests, testCliParserEtmModesAndSelectors)
{
  const auto defaults = parseAndValidate({"ctrace", ".trace"});
  EXPECT_EQ(defaults.etmOutput, EtmOutputMode::Instructions);
  EXPECT_FALSE(defaults.etmOutputSpecified);
  EXPECT_FALSE(defaults.crc.has_value());
  const auto instructions = parseAndValidate({"ctrace", ".trace", "--csv", "--etm-output", "instructions"});
  EXPECT_EQ(instructions.etmOutput, EtmOutputMode::Instructions);
  EXPECT_TRUE(instructions.etmOutputSpecified);
  const auto packets = parseAndValidate({"ctrace", ".trace", "--all", "--etm-output=packets", "--type", "etmv3", "etmv4"});
  EXPECT_EQ(packets.etmOutput, EtmOutputMode::Packets);
  EXPECT_EQ(packets.selection.types, (std::vector<std::string>{"etmv3", "etmv4"}));
  EXPECT_TRUE(validationErrorContains({"ctrace", ".trace", "--etm-output", "instructions"}, "requires --csv or --all"));
  EXPECT_TRUE(validationErrorContains({"ctrace", ".trace", "--ctf", "--etm-output", "packets"}, "requires --csv or --all"));
  for (const auto* mode : {"decoded", "Instructions", "", "invalid"}) {
    EXPECT_TRUE(validationErrorContains({"ctrace", ".trace", "--csv", "--etm-output", mode}, "unsupported ETM output mode"));
  }
  EXPECT_TRUE(parseFails({"ctrace", ".trace", "--csv", "--etm-output"}));
  EXPECT_NE(CliParser::helpString().find("--etm-output"), std::string::npos);
}

TEST(CtraceUnitTests, testCliParserOptionalCrcPreservesZeroAndComplete32BitValues)
{
  EXPECT_EQ(parseAndValidate({"ctrace", ".trace", "--crc", "00000000"}).crc, std::optional<std::uint32_t>(0U));
  EXPECT_EQ(parseAndValidate({"ctrace", ".trace", "--crc=ffffffff"}).crc, std::optional<std::uint32_t>(0xffffffffU));
  EXPECT_EQ(parseAndValidate({"ctrace", ".trace", "--crc", "0xCBF43926"}).crc, std::optional<std::uint32_t>(0xcbf43926U));
  EXPECT_EQ(parseAndValidate({"ctrace", ".trace", "--csv", "--crc", "0Xcbf43926"}).crc,
            std::optional<std::uint32_t>(0xcbf43926U));
  for (const auto* crc : {"", "0", "1234567", "123456789", "0x1234567", "0x123456789", "abcdefgh", "-0000001", "+0000001", " 00000000"}) {
    EXPECT_TRUE(validationErrorContains({"ctrace", ".trace", "--crc", crc}, "exactly eight hexadecimal digits"));
  }
  EXPECT_TRUE(parseFails({"ctrace", ".trace", "--crc"}));
  EXPECT_TRUE(validationErrorContains({"ctrace", ".trace", "--csv", "--crc", "00000000", "--etm-output", "packets"},
                                     "--crc cannot be used with --etm-output packets"));
  EXPECT_NE(CliParser::helpString().find("--crc"), std::string::npos);
}
