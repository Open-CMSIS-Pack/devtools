/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "TestSupport.h"
#include <gtest/gtest.h>
#include "TraceEvent.h"
#include "TraceMessages.h"
#include "TraceRoute.h"
#include "TraceSelection.h"
#include "csv/CsvField.h"
#include "csv/CsvRowMapper.h"
#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

TEST(CtraceUnitTests, testCsvFieldEscapesDelimitersAndPreservesContents)
{
  const std::array<std::pair<std::string_view, std::string_view>, 9> cases{{
      {"", ""},
      {"plain text", "plain text"},
      {"comma, separated", "\"comma, separated\""},
      {"\"", "\"\"\"\""},
      {"\"quoted\"", "\"\"\"quoted\"\"\""},
      {"carriage\rreturn", "\"carriage\rreturn\""},
      {"line\nbreak", "\"line\nbreak\""},
      {"both\r\nlines", "\"both\r\nlines\""},
      {"comma, \"quote\"\r\nnext", "\"comma, \"\"quote\"\"\r\nnext\""},
  }};
  for (const auto& [value, expected] : cases) {
    EXPECT_EQ(Csv::escapeField(value), expected);
  }
}

TEST(CtraceUnitTests, testCsvRowMapperAndTraceEventSchema)
{
  const std::array<std::string_view, 12> expectedTypes{{
      "itm",
      "dwt",
      "event",
      "pmu",
      "exception",
      "pcsample",
      "global_ts",
      "overflow",
      "error",
      "etmv3",
      "etmv4",
      "trigger",
  }};
  ASSERT_TRUE(kTraceEventTypeNames == expectedTypes) << "trace event type names mismatch";
  for (const auto type : kTraceEventTypeNames) {
    ASSERT_TRUE(parseTraceEventType(type).has_value()) << "declared trace event type should parse";
  }
  ASSERT_TRUE(!parseTraceEventType("timestamp").has_value()) << "undeclared trace event type should be rejected";
  EXPECT_FALSE(parseTraceEventType("info").has_value()) << "input annotations do not add a selectable event type";
  const std::vector<std::pair<TraceEvent, std::optional<TraceEventType>>> semanticTypes{
      {TraceEvent{SoftwareTraceEvent{}}, TraceEventType::Itm},
      {TraceEvent{DwtDataTraceEvent{}}, TraceEventType::Dwt},
      {TraceEvent{DwtAddressTraceEvent{0U, DwtPcTraceLocation{{4U, 0U}}}}, TraceEventType::Dwt},
      {TraceEvent{DwtMatchTraceEvent{}}, TraceEventType::Dwt},
      {TraceEvent{ExceptionTraceEvent{}}, TraceEventType::Exception},
      {TraceEvent{DwtEventTraceEvent{}}, TraceEventType::Event},
      {TraceEvent{PmuTraceEvent{}}, TraceEventType::Pmu},
      {TraceEvent{PcSampleTraceEvent{}}, TraceEventType::PcSample},
      {TraceEvent{LocalTimestampTraceEvent{}}, std::nullopt},
      {TraceEvent{GlobalTimestampTraceEvent{}}, TraceEventType::GlobalTimestamp},
      {TraceEvent{OverflowTraceEvent{}}, TraceEventType::Overflow},
      {TraceEvent{SyncTraceEvent{}}, std::nullopt},
      {TraceEvent{TraceIssueEvent{}}, TraceEventType::Error},
  };
  for (const auto& [event, expectedType] : semanticTypes) {
    ASSERT_TRUE(traceEventType(event) == expectedType) << "semantic TraceEvent type mapping mismatch";
  }

  ASSERT_TRUE(CsvRowMapper::header() == "cycles,stream,type,packet,index,value,pc,address,opcode,note")
      << "CSV schema header integration mismatch";
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{LocalTimestampTraceEvent{}}), ",,,,,,,,,")
      << "local timestamp control packets must not populate payload-specific CSV columns";
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{SyncTraceEvent{}}), ",,,,,,,,,")
      << "synchronization control packets must not populate payload-specific CSV columns";
  ASSERT_TRUE(
      (CsvRowMapper::row(TraceEvent{ExceptionTraceEvent{11U, ExceptionAction::Entered}}) == ",,exception,,11,0x1,,,,"))
      << "CSV exception value mismatch";
  ASSERT_TRUE(CsvRowMapper::row(TraceEvent{DwtDataTraceEvent{0U, 1U, 0x0aU, AccessType::Write}}) == ",,dwt,,0,0x0a,,,,")
      << "CSV must render the raw hexadecimal DWT value with the one-byte SWO width";
  ASSERT_TRUE(
      (CsvRowMapper::row(TraceEvent{DwtDataTraceEvent{0U, 2U, 0x0aU, AccessType::Write}}) == ",,dwt,,0,0x000a,,,,"))
      << "CSV must render the raw hexadecimal DWT value with the two-byte SWO width";
  ASSERT_TRUE(CsvRowMapper::row(softwarePacket(1U)) == ",,itm,,1,0x00,,,,")
      << "CSV must leave the stream field empty for unformatted input";
  EXPECT_EQ(CsvRowMapper::row(softwarePacket(1U, 1U, 0U)), ",,itm,,1,0x00,,,,");
  EXPECT_EQ(CsvRowMapper::row(softwarePacket(1U, 2U, 0U)), ",,itm,,1,0x0000,,,,");
  EXPECT_EQ(CsvRowMapper::row(softwarePacket(1U, 4U, 0U)), ",,itm,,1,0x00000000,,,,");
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{DwtDataTraceEvent{0U, 1U, 0U, AccessType::Write}}), ",,dwt,,0,0x00,,,,");
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{DwtDataTraceEvent{0U, 2U, 0U, AccessType::Write}}), ",,dwt,,0,0x0000,,,,");
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{DwtDataTraceEvent{0U, 4U, 0U, AccessType::Write}}), ",,dwt,,0,0x00000000,,,,");
  ASSERT_TRUE(CsvRowMapper::row(TraceEvent{DwtMatchTraceEvent{2U}}) == ",,dwt,,2,,,,,")
      << "CSV must expose a match only through its DWT comparator index";
  ASSERT_TRUE(CsvRowMapper::row(atCycle(TraceEvent{PcSampleTraceEvent{0x08001234U}}, 949339000U)) ==
              "949339000,,pcsample,,,,0x08001234,,,")
      << "CSV PC-sample row mismatch";
  ASSERT_TRUE(CsvRowMapper::row(atCycle(TraceEvent{PcSampleTraceEvent{0U, PcSampleKind::Sleep}}, 949339100U)) ==
              "949339100,,pcsample,,,,,,,CPU Sleeping")
      << "CSV PC-sample sleep row mismatch";
  EXPECT_EQ(CsvRowMapper::row(onStream(
                atCycle(TraceEvent{PcSampleTraceEvent{0U, PcSampleKind::TraceProhibited}}, 949339200U), 4U)),
            "949339200,4,pcsample,,,,,,,Trace prohibited");
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{PcSampleTraceEvent{0xffU}}), ",,pcsample,,,,0x000000ff,,,")
      << "a four-byte PC value must not be rendered as a status marker";
}

TEST(CtraceUnitTests, testCsvRowMapperCoversAddressAndExceptionVariants)
{
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{DwtAddressTraceEvent{2U, DwtDataAddressTraceLocation{{2U, 0xabcdU}}}}),
            ",,dwt,,2,,,0xabcd,,");
  EXPECT_EQ(
      CsvRowMapper::row(
          TraceEvent{DwtAddressTraceEvent{3U, DwtPcAndDataAddressTraceLocation{{2U, 0x1234U}, {1U, 0x56U}}}}),
      ",,dwt,,3,,0x1234,0x56,,");
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{DwtAddressTraceEvent{1U, DwtDataAddressTraceLocation{{4U, 0x20007858U}}}}),
            ",,dwt,,1,,,0x20007858,,");
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{ExceptionTraceEvent{1U, ExceptionAction::Exited}}), ",,exception,,1,0x2,,,,");
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{ExceptionTraceEvent{1U, ExceptionAction::Returned}}), ",,exception,,1,0x3,,,,");
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{ExceptionTraceEvent{1U, ExceptionAction::Unknown}}), ",,exception,,1,,,,,");
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{ExceptionTraceEvent{1U, static_cast<ExceptionAction>(99)}}),
            ",,exception,,1,0x0,,,,");
}

TEST(CtraceUnitTests, testCsvRowMapperFormatsCompactIssuesWithoutTechnicalContext)
{
  const auto issue = onStream(issuePacket(TraceIssueCode::DecodeError, "comma, quote \" and\nnewline"), 7U);
  EXPECT_EQ(CsvRowMapper::row(issue), ",7,error,,,,,,,Trace decode error");

  const auto missingSync =
      onStream(issuePacket(TraceIssueCode::OpenCsdMissingSync, "no sync, \"stream\"\r\nended"), 1U);
  EXPECT_EQ(CsvRowMapper::row(missingSync), ",1,error,,,,,,,No ITM SYNC before EOF");

  const auto recovery = onStream(TraceEvent{makeTraceIssue(
      TraceRecovery{TraceRecoveryKind::Resumed, 4294967296ULL, 8589934592ULL, 4294967296ULL})}, 7U);
  EXPECT_EQ(CsvRowMapper::row(recovery),
            ",7,error,,,,,,,ITM resynced; 4294967296 raw bytes affected");

  TraceMessage diagnostic{TraceNativeDiagnostic{
      TraceNativeCategory::BadPacketSequence, 19, std::nullopt, "native diagnostic detail", 8195U}};
  diagnostic.timestampRange = TraceTimestampRange{29249610U, 29324609U};
  diagnostic.packet = TracePacketContext{TracePacketKind::BadSequence, 2U, std::vector<std::uint8_t>{0xaaU, 0x47U}};
  auto diagnosticEvent = onStream(atCycle(TraceEvent{makeTraceIssue(std::move(diagnostic))}, 29249610U), 7U);
  diagnosticEvent.index = 8195U;
  EXPECT_EQ(CsvRowMapper::row(diagnosticEvent), "29249610,7,error,,,,,,,Invalid ITM packet sequence")
      << "CSV retains time and route columns but excludes verbose diagnostic details from the note";

  EXPECT_EQ(CsvRowMapper::row(atCycle(TraceEvent{GlobalTimestampTraceEvent{123U, false}}, 99U)), "123,,global_ts,,,,,,,");
}

TEST(CtraceUnitTests, testCsvRowMapperMapsRawTailWithoutInventingTimeOrRoute)
{
  EXPECT_EQ(CsvRowMapper::rawTailRow({16U, {0x00U, 0xabU, 0xffU}}),
            ",,error,,,,,,,Incomplete formatter frame at end of file; discarded bytes: 3");
}

TEST(CtraceUnitTests, testCsvRowMapperMapsByteSkipReasonsWithoutInventingTimeOrRoute)
{
  EXPECT_EQ(CsvRowMapper::byteSkipRow({0U, 1U}),
            ",,info,,,,,,,1 bytes skipped: no source ID");
  EXPECT_EQ(CsvRowMapper::byteSkipRow({16U, 5U, TraceByteSkipReason::NullSourceId, 0U}),
            ",0,info,,,,,,,5 bytes skipped: null source ID");
  EXPECT_EQ(CsvRowMapper::byteSkipRow({32U, 3U, TraceByteSkipReason::ReservedSourceId, 127U}),
            ",127,info,,,,,,,3 bytes skipped: reserved source ID");
  EXPECT_EQ(CsvRowMapper::byteSkipRow({48U, 2U, TraceByteSkipReason::UnconfiguredSourceId, 42U}),
            ",42,info,,,,,,,2 bytes skipped: unconfigured source ID");
  EXPECT_EQ(CsvRowMapper::byteSkipRow({64U, 8U, TraceByteSkipReason::MissingSync, 1U}),
            ",1,info,,,,,,,8 bytes skipped: no SYNC");
  EXPECT_EQ(CsvRowMapper::byteSkipRow({4294967296ULL, 8589934592ULL}),
            ",,info,,,,,,,8589934592 bytes skipped: no source ID");
}

TEST(CtraceUnitTests, testCsvRowMapperSerializesOnlyArchitecturalTraceBusId)
{
  const TraceRouteIdentity noBusRoute{TraceRouteId{97U}, std::nullopt};
  const TraceRouteIdentity formattedRoute{TraceRouteId{97U}, 7U};

  EXPECT_EQ(CsvRowMapper::row(onRoute(softwarePacket(1U, 1U, 0x2aU), noBusRoute)), ",,itm,,1,0x2a,,,,")
      << "an internal route ordinal must never appear in the CSV stream column";
  EXPECT_EQ(CsvRowMapper::row(onRoute(softwarePacket(1U, 1U, 0x2aU), formattedRoute)), ",7,itm,,1,0x2a,,,,")
      << "CSV must serialize the architectural Trace Bus ID rather than the internal route ordinal";

  TraceEvent overflow{OverflowTraceEvent{"route overflow"}};
  EXPECT_EQ(CsvRowMapper::row(onRoute(std::move(overflow), formattedRoute)),
            ",7,overflow,,,,,,,Trace overflow; timestamp discontinuity");
}

TEST(CtraceUnitTests, testCsvRowMapperHandlesInternalAndCustomOverflowEvents)
{
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{DwtEventTraceEvent{0x21U}}), ",,event,,0,0x21,,,,");
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{PmuTraceEvent{0x81U}}), ",,pmu,,3,0x81,,,,");
  TraceEvent overflow{OverflowTraceEvent{"custom overflow"}};
  EXPECT_EQ(CsvRowMapper::row(overflow), ",,overflow,,,,,,,Trace overflow; timestamp discontinuity");
}

TEST(CtraceUnitTests, testCsvRowMapperEtmInstructionsAndExceptionsOmitInternalFields)
{
  EXPECT_EQ(CsvRowMapper::header(),
            "cycles,stream,type,packet,index,value,pc,address,opcode,note");
  EtmTraceEvent instruction;
  instruction.core = EtmCore::CortexM7;
  instruction.opcode = 0x2902U;
  instruction.opcodeBytes = 2U;
  instruction.pc = 0x08009a1cU;
  instruction.value = 0xffU;
  EXPECT_EQ(CsvRowMapper::row(onStream(TraceEvent{instruction}, 18U)),
            ",18,etmv4,,,0xFF,0x08009a1c,,0x2902,");
  instruction.opcode = 0xe92d41f0U;
  instruction.opcodeBytes = 4U;
  instruction.value = 1U;
  instruction.fields = {{"internal", "ignored"}};
  EXPECT_EQ(CsvRowMapper::row(onStream(atCycle(TraceEvent{instruction}, 42U), 18U)),
            ",18,etmv4,,,0x01,0x08009a1c,,0xe92d41f0,");
  EtmTraceEvent exception;
  exception.packet = "EXCEPTION";
  exception.exception = 16U;
  exception.value = 1U;
  exception.address = 0x08100000U;
  exception.fields = {{"exception_raw", "8"}};
  EXPECT_EQ(CsvRowMapper::row(onStream(TraceEvent{exception}, 34U)),
            ",34,etmv3,EXCEPTION,,0x1,,,,");
  instruction.value = 3U;
  EXPECT_NE(CsvRowMapper::row(TraceEvent{instruction}).find(",0x03,"), std::string::npos);
  instruction.value = 0U;
  EXPECT_NE(CsvRowMapper::row(TraceEvent{instruction}).find(",0x00,"), std::string::npos);
}

TEST(CtraceUnitTests, testCsvRowMapperEtmPacketsFallbackAndUnresolvedEnd)
{
  EXPECT_EQ(CsvRowMapper::header(),
            "cycles,stream,type,packet,index,value,pc,address,opcode,note");
  EtmTraceEvent packet;
  packet.core = EtmCore::CortexM7;
  packet.packet = "I_ATOM_F1";
  packet.packetSize = 1U;
  packet.packetBytes = {0xf7U};
  packet.fields = {{"atoms", "E"}, {"packet_size", "1"}, {"packet_bytes", "f7"}};
  EXPECT_EQ(CsvRowMapper::row(onStream(TraceEvent{packet}, 18U)), ",18,etmv4,I_ATOM_F1,,,,,,");
  packet.fields.emplace_back("image_gap", "1");
  EXPECT_EQ(CsvRowMapper::row(onStream(TraceEvent{packet}, 18U)),
            ",18,etmv4,I_ATOM_F1,,,,,,Instruction image gap (packet fallback)");
  EtmTraceEvent end;
  end.packet = "EO_TRACE";
  end.fields = {{"reason", "end_of_trace"}};
  EXPECT_EQ(CsvRowMapper::row(onStream(TraceEvent{end}, 34U)), ",34,etmv3,EO_TRACE,,,,,,");
  end.fields.emplace_back("unresolved", "1");
  end.fields.emplace_back("pending_ranges", "1");
  EXPECT_EQ(CsvRowMapper::row(onStream(TraceEvent{end}, 34U)),
            ",34,etmv3,EO_TRACE,,,,,,Incomplete reconstruction at end of trace");
  EXPECT_EQ(CsvRowMapper::row(TraceEvent{EtmTraceEvent{}}), ",,etmv3,,,,,,,");
}

TEST(CtraceUnitTests, testCsvRowMapperEtmDiscontinuityAndTriggerOrigin)
{
  EtmTraceEvent sync;
  sync.packet = "NO_SYNC";
  sync.fields = {{"reason", "initial_decoder"}};
  EXPECT_EQ(CsvRowMapper::row(onStream(TraceEvent{sync}, 34U)), ",34,etmv3,NO_SYNC,,,,,,");
  sync.fields = {{"reason", "overflow"}};
  EXPECT_EQ(CsvRowMapper::row(onStream(TraceEvent{sync}, 34U)),
            ",34,etmv3,NO_SYNC,,,,,,Trace overflow; timestamp discontinuity");
  sync.fields = {{"reason", "discard"}};
  EXPECT_EQ(CsvRowMapper::row(onStream(TraceEvent{sync}, 34U)),
            ",34,etmv3,NO_SYNC,,,,,,Trace discontinuity (DISCARD)");
  sync.fields = {{"reason", "bad_packet"}};
  EXPECT_EQ(CsvRowMapper::row(onStream(TraceEvent{sync}, 34U)),
            ",34,etmv3,NO_SYNC,,,,,,Lost synchronization after an invalid packet");
  sync.fields = {{"reason", "bad_image"}};
  EXPECT_EQ(CsvRowMapper::row(onStream(TraceEvent{sync}, 34U)),
            ",34,etmv3,NO_SYNC,,,,,,Lost synchronization due to a code image mismatch");
  sync.fields = {{"reason", "decoder_reset"}};
  EXPECT_EQ(CsvRowMapper::row(onStream(TraceEvent{sync}, 34U)), ",34,etmv3,NO_SYNC,,,,,,ETM decoder reset");
  EtmTraceEvent trigger;
  trigger.trigger = true;
  trigger.fields = {{"ref", "CM4/tracehalt#0"}};
  EXPECT_EQ(CsvRowMapper::row(onStream(TraceEvent{trigger}, 34U)),
            ",,trigger,,,,,,,ETMv3 stream 34 (CM4/tracehalt#0)");
}

TEST(CtraceUnitTests, testCsvRowMapperSharesSchemaAcrossInputsAndDiagnostics)
{
  const auto itm = onStream(softwarePacket(1U, 1U, 0x41U), 3U);
  EXPECT_EQ(CsvRowMapper::row(itm), ",3,itm,,1,0x41,,,,");
  EXPECT_EQ(CsvRowMapper::byteSkipRow({0U, 1U}),
            ",,info,,,,,,,1 bytes skipped: no source ID");
  EXPECT_EQ(CsvRowMapper::rawTailRow({16U, {0x00U}}),
            ",,error,,,,,,,Incomplete formatter frame at end of file; discarded bytes: 1");
  const TraceDecodeAbort abort{16U, "decoder failure"};
  EXPECT_EQ(CsvRowMapper::decodeAbortRow(abort),
            ",,error,,,,,,,Decode aborted; trace incomplete");
}
