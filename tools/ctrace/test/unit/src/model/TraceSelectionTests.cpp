/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "TestSupport.h"
#include <gtest/gtest.h>
#include "TraceEvent.h"
#include "TraceRoute.h"
#include "TraceSelection.h"
#include "TraceStreamId.h"
#include "TraceRunConfig.h"

TEST(CtraceUnitTests, testTraceSelection)
{
  EXPECT_EQ(traceEventTypeName(TraceEventType::Count), "unknown");
  EXPECT_EQ(traceEventTypeName(static_cast<TraceEventType>(1000U)), "unknown");
  EXPECT_FALSE(CoreSight::isAtbTraceId(0U));
  EXPECT_TRUE(CoreSight::isAtbTraceId(1U));
  EXPECT_FALSE(CoreSight::isAtbTraceId(112U));
  EXPECT_TRUE(CoreSight::isItmStimulusPort(0U));
  EXPECT_TRUE(CoreSight::isItmStimulusPort(31U));
  EXPECT_FALSE(CoreSight::isItmStimulusPort(32U));
  EXPECT_TRUE(TraceRunSchema::isDwtDataType("unsigned"));
  EXPECT_TRUE(TraceRunSchema::isDwtDataType("signed"));
  EXPECT_TRUE(TraceRunSchema::isDwtDataType("float"));
  TraceRunReference timestampReference;
  timestampReference.ref = "timestamps";
  EXPECT_TRUE(TraceRunSchema::isTimestampReference(timestampReference));
  TraceRunReference itmReference;
  itmReference.type = "itm";
  itmReference.ref = "itm";
  EXPECT_TRUE(TraceRunSchema::isProcessorItmReference(itmReference));
  TraceEvent itm = softwarePacket(1U);
  const TraceRouteIdentity stream1{TraceRouteId{17U}, 1U};
  const TraceRouteIdentity stream111{TraceRouteId{23U}, 111U};
  const TraceRouteIdentity unformattedA{TraceRouteId{41U}, std::nullopt};
  const TraceRouteIdentity unformattedB{TraceRouteId{42U}, std::nullopt};
  itm.route = stream1;
  ASSERT_TRUE(traceEventSelectedForOutput(itm, TraceSelection{{"itm"}, {}})) << "TraceSelection ITM type mismatch";
  ASSERT_TRUE(!traceEventSelectedForOutput(itm, TraceSelection{{"dwt"}, {}}))
      << "TraceSelection should reject unrelated DWT type";
  ASSERT_TRUE(traceEventSelectedForOutput(itm, TraceSelection{{}, {1U, 2U}})) << "TraceSelection stream-set mismatch";
  ASSERT_TRUE(!traceEventSelectedForOutput(itm, TraceSelection{{}, {2U, 3U}}))
      << "TraceSelection should reject other stream";
  ASSERT_TRUE(traceEventSelectedForOutput(itm, TraceSelection{{"itm"}, {1U}}))
      << "TraceSelection combined criteria mismatch";
  ASSERT_TRUE(!traceEventSelectedForOutput(itm, TraceSelection{{"itm"}, {2U}}))
      << "TraceSelection combined stream mismatch";

  itm.route = unformattedA;
  ASSERT_TRUE(traceEventSelectedForOutput(itm, TraceSelection{{"itm"}, {}}))
      << "TraceSelection type selector must retain input without a Trace Bus ID";
  ASSERT_TRUE(!traceEventSelectedForOutput(itm, TraceSelection{{}, {1U}}))
      << "a non-zero stream selector must not match input without a Trace Bus ID";
  ASSERT_TRUE(traceEventSelectedForOutput(itm, TraceSelection{{}, {0U}}))
      << "stream selector 0 must match unformatted single-source input";
  itm.route = unformattedB;
  ASSERT_TRUE(traceEventSelectedForOutput(itm, TraceSelection{{}, {0U}}))
      << "public stream selector 0 must not depend on an internal route ordinal";
  EXPECT_NE(unformattedA.id, unformattedB.id) << "distinct no-bus routes must retain distinct internal identities";

  itm.route = stream111;
  EXPECT_TRUE(traceEventSelectedForOutput(itm, TraceSelection{{"itm", "dwt"}, {1U, 111U}}))
      << "multiple types and streams must each form a union";
  EXPECT_FALSE(traceEventSelectedForOutput(itm, TraceSelection{{"dwt", "event"}, {1U, 111U}}))
      << "type and stream unions must still form an intersection";
  EXPECT_FALSE(traceEventSelectedForOutput(itm, TraceSelection{{"itm", "dwt"}, {1U}}))
      << "the route ordinal must never substitute for the architectural Trace Bus ID";

  itm.route = unformattedB;
  std::get<SoftwareTraceEvent>(itm.payload).channel = 0;
  ASSERT_TRUE(traceEventSelectedForOutput(itm, TraceSelection{}))
      << "TraceSelection must retain software channel zero without selectors";
  ASSERT_TRUE(traceEventSelectedForOutput(itm, TraceSelection{{"itm"}, {0U}}))
      << "TraceSelection must retain software channel zero with matching selectors";
  ASSERT_FALSE(traceEventSelectedForOutput(itm, TraceSelection{{"dwt"}, {0U}}))
      << "software channel zero must obey the selected packet types";
  ASSERT_FALSE(traceEventSelectedForOutput(itm, TraceSelection{{"itm"}, {1U}}))
      << "software channel zero must obey the selected streams";

  TraceEvent softwareError = issuePacket(TraceIssueCode::DecodeError);
  ASSERT_TRUE(traceEventSelectedForOutput(softwareError, TraceSelection{}))
      << "TraceSelection must retain decoder errors";

  TraceEvent dwt{DwtDataTraceEvent{2U}};
  ASSERT_TRUE(traceEventSelectedForOutput(dwt, TraceSelection{{"dwt"}, {}})) << "TraceSelection DWT type mismatch";
  ASSERT_TRUE(traceEventSelectedForOutput(dwt, TraceSelection{{"itm", "dwt"}, {}}))
      << "TraceSelection type OR mismatch";

  TraceEvent dwtMatch{DwtMatchTraceEvent{2U}};
  ASSERT_TRUE(traceEventSelectedForOutput(dwtMatch, TraceSelection{{"dwt"}, {}}))
      << "TraceSelection DWT match type mismatch";

  TraceEvent exception{ExceptionTraceEvent{11U, ExceptionAction::Entered}};
  ASSERT_TRUE(traceEventSelectedForOutput(exception, TraceSelection{{"exception"}, {}}))
      << "TraceSelection exception type mismatch";

  TraceEvent pcSample{PcSampleTraceEvent{0x08001234U}};
  ASSERT_TRUE(traceEventSelectedForOutput(pcSample, TraceSelection{{"pcsample"}, {}}))
      << "TraceSelection PC-sample type mismatch";
  ASSERT_FALSE(traceEventSelectedForOutput(pcSample, TraceSelection{{"dwt"}, {}}))
      << "TraceSelection must keep PC samples separate from DWT data trace";
}

TEST(CtraceUnitTests, testTraceSelectionTreatsPcSampleMarkersAsSamplesNotErrors)
{
  for (const auto kind : {PcSampleKind::Sleep, PcSampleKind::TraceProhibited}) {
    TraceEvent marker{PcSampleTraceEvent{0U, kind}};
    marker.route = {TraceRouteId{5U}, 7U};
    EXPECT_TRUE(traceEventSelectedForOutput(marker, TraceSelection{}));
    EXPECT_TRUE(traceEventSelectedForOutput(marker, TraceSelection{{"pcsample"}, {7U}}));
    EXPECT_FALSE(traceEventSelectedForOutput(marker, TraceSelection{{"pcsample"}, {5U}}));
    EXPECT_FALSE(traceEventSelectedForOutput(marker, TraceSelection{{"error"}, {7U}}));
  }
}

TEST(CtraceUnitTests, testTraceSelectionKeepsEtmProtocolsSeparateFromExceptionAndItmTypes)
{
  EtmTraceEvent record;
  record.packet = "exception";
  record.exception = 16U;
  auto event = onStream(TraceEvent{record}, 34U);
  EXPECT_EQ(traceEventType(event), TraceEventType::Etmv3);
  EXPECT_TRUE(traceEventSelectedForOutput(event, TraceSelection{{"etmv3"}, {34U}}));
  EXPECT_FALSE(traceEventSelectedForOutput(event, TraceSelection{{"exception", "itm"}, {34U}}));
  EXPECT_FALSE(traceEventSelectedForOutput(event, TraceSelection{{"etmv4"}, {34U}}));
  EXPECT_FALSE(traceEventSelectedForOutput(event, TraceSelection{{"etmv3"}, {18U}}));
  std::get<EtmTraceEvent>(event.payload).core = EtmCore::CortexM7;
  EXPECT_EQ(traceEventType(event), TraceEventType::Etmv4);
  EXPECT_TRUE(traceEventSelectedForOutput(event, TraceSelection{{"etmv3", "etmv4"}, {34U}}));
  EXPECT_FALSE(parseTraceEventType("ETMv4").has_value());
}
