/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "CodeImageProvider.h"
#include "DecodePipeline.h"
#include "EtmTraceDecoder.h"
#include "FormattedTraceTestSupport.h"
#include "OpenCsdErrorController.h"
#include "OpenCsdFormattedItmSession.h"
#include "OpenCsdPacketCollector.h"
#include "OpenCsdTreeSession.h"
#include "common/ocsd_dcd_tree.h"
#include "common/ocsd_error_logger.h"
#include "mem_acc/trc_mem_acc_mapper.h"
#include "TestPath.h"
#include "TestSupport.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <initializer_list>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

/** @brief Accepts callbacks, or returns WAIT to model a blocked ITM consumer. */
class EtmAdapterCallbacks final : public ITrcGenElemIn, public OpenCsdFormattedItmPacketSink {
public:
  ocsd_datapath_resp_t TraceElemIn(ocsd_trc_index_t, std::uint8_t, const OcsdTraceElement&) override
  {
    return response;
  }
  void rawPacketForRoute(const TraceRouteIdentity&, ocsd_datapath_op_t, ocsd_trc_index_t,
                         const ItmTrcPacket*, std::uint32_t, const std::uint8_t*) override {}
  ocsd_datapath_resp_t response = OCSD_RESP_CONT;
};

/** @brief Uses real owned spool files while injecting only their reported close result. */
class EtmCloseFailingSpool final : public EtmRecordStore::Stream {
public:
  EtmCloseFailingSpool(bool& failClose, unsigned& closes)
    : m_failClose(failClose), m_closes(closes), m_file(std::tmpfile())
  {
    require(m_file != nullptr, "create adapter test spool");
  }
  ~EtmCloseFailingSpool() override { if (m_file != nullptr) { std::fclose(m_file); } }
  bool write(const void* bytes, std::size_t size) override { return std::fwrite(bytes, 1U, size, m_file) == size; }
  bool flush() override { return std::fflush(m_file) == 0; }
  bool rewind() override { return std::fseek(m_file, 0L, SEEK_SET) == 0; }
  bool read(void* bytes, std::size_t size) override { return std::fread(bytes, 1U, size, m_file) == size; }
  bool close() override
  {
    ++m_closes;
    const auto result = std::fclose(std::exchange(m_file, nullptr));
    return result == 0 && !m_failClose;
  }
private:
  bool& m_failClose;
  unsigned& m_closes;
  std::FILE* m_file;
};

/** @brief Rejects one source while retaining evidence that replay continues for other sources. */
class EtmSelectiveFailureSink final : public TraceEventSink {
public:
  void append(const TraceEvent& event) override
  {
    if (event.route.traceBusId == 6U) {
      throw std::runtime_error("injected source output failure");
    }
    output.append(event);
  }
  CollectingEventSink output;
};

/** @brief Observes cleanup diagnostics before simulating a failing diagnostic writer. */
class EtmFailingDiagnosticSink final : public DiagnosticSink {
public:
  std::vector<Event> events;
protected:
  void write(const Event& event) override
  {
    events.push_back(event);
    throw std::runtime_error("injected diagnostic writer failure");
  }
};

/** @brief Exercises the production formatted pipeline with real protocol packets and image files. */
class EtmTraceFixture {
public:
  using Bytes = std::vector<std::uint8_t>;
  using Segment = FormattedTraceTestSupport::Segment;

  EtmTraceFixture() : m_root("ctrace-etm-adapter-test") { m_root.createDirectory(); }

  std::shared_ptr<const CodeImageProvider> image(const Bytes& bytes, std::uint16_t address = 0x1000U)
  {
    return image(std::vector<std::pair<std::uint16_t, Bytes>>{{address, bytes}});
  }

  std::shared_ptr<const CodeImageProvider> image(const std::vector<std::pair<std::uint16_t, Bytes>>& regions)
  {
    const auto path = m_root.path() / (std::to_string(m_imageCount++) + ".hex");
    std::ofstream stream(path, std::ios::binary);
    for (const auto& region : regions) {
      stream << hexRecord(0U, region.first, region.second);
    }
    stream << hexRecord(1U, 0U, {});
    stream.close();
    require(static_cast<bool>(stream), "write adapter code image");
    auto provider = std::make_shared<CodeImageProvider>();
    provider->load(path, CodeImageFormat::IntelHex);
    return provider;
  }

  static TraceRouteIdentity route(std::uint8_t id)
  {
    return {TraceRouteId(id), id};
  }

  static EtmDecodeSource source(EtmCore core, std::uint8_t id,
                                std::shared_ptr<const CodeImageProvider> image = {})
  {
    EtmDecodeSource source;
    source.route = route(id);
    source.processorName = "CPU" + std::to_string(id);
    source.decoder.core = core;
    source.image = std::move(image);
    if (core == EtmCore::CortexM4) {
      source.decoder.registers = {{"ETMIDR", 0x4114f250U}, {"ETMCCER", 0x18541800U}, {"ETMCR", 0x810U}};
    } else {
      source.decoder.registers = {{"TRCIDR0", 0x080006e1U}, {"TRCIDR1", 0x4100f401U},
        {"TRCIDR2", 4U}, {"TRCIDR8", 1U}, {"TRCIDR9", 0U}, {"TRCIDR10", 0U},
        {"TRCIDR11", 0U}, {"TRCIDR12", 0U}, {"TRCIDR13", 0U}, {"TRCCONFIGR", 1U}};
    }
    return source;
  }

  static Bytes m4(std::initializer_list<std::uint8_t> suffix, std::uint32_t address = 0x1000U)
  {
    // A-Sync; I-Sync starts Thumb execution at 0x1000.
    Bytes bytes{0U, 0U, 0U, 0U, 0U, 0x80U, 0x08U, 0x20U, 0x01U, 0x10U, 0U, 0U};
    bytes[8U] = static_cast<std::uint8_t>((address & 0xffU) | 1U);
    bytes[9U] = static_cast<std::uint8_t>((address >> 8U) & 0xffU);
    bytes[10U] = static_cast<std::uint8_t>((address >> 16U) & 0xffU);
    bytes[11U] = static_cast<std::uint8_t>(address >> 24U);
    bytes.insert(bytes.end(), suffix);
    return bytes;
  }

  static Bytes m7(std::initializer_list<std::uint8_t> suffix)
  {
    // A-Sync; Trace Info; Thumb address/context at 0x1000, EL3 secure.
    Bytes bytes{0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0x80U,
                0x01U, 0x01U, 0U, 0x83U, 0U, 0x10U, 0U, 0U, 0x03U};
    bytes.insert(bytes.end(), suffix);
    return bytes;
  }

  void run(std::vector<EtmDecodeSource> sources, EtmOutputMode mode, const std::vector<Segment>& segments,
           std::size_t chunkSize = 65536U, std::optional<std::uint8_t> itmId = std::nullopt,
           bool normalEnd = true)
  {
    std::vector<TraceRouteIdentity> identities;
    std::vector<CortexMDecodeRoute> routes;
    for (const auto& source : sources) {
      identities.push_back(source.route);
      routes.push_back({source.route, 1U});
    }
    if (itmId) {
      identities.push_back(route(*itmId));
      routes.push_back({route(*itmId), 1U});
    }
    EtmTraceDecoder etm(std::move(sources), mode, output, diagnostics);
    const OpenCsdItmSessionFactory factory = [&etm, identities]
      (OpenCsdPacketCollector& collector, OpenCsdErrorController& errors) {
        return std::make_unique<OpenCsdFormattedItmSession>(identities, collector, errors, collector,
            OpenCsdUnsupportedTraceIdSink{}, OpenCsdSkippedBytesSink{}, &etm);
      };
    DecodePipeline pipeline(routes, OpenCsdItmInputMode::CoreSightFormatted, output, factory);
    const auto raw = FormattedTraceTestSupport::memoryAlignedFrames(segments);
    try {
      for (std::size_t offset = 0U; offset < raw.size();) {
        const auto size = std::min(chunkSize, raw.size() - offset);
        pipeline.push({raw.data() + offset, size});
        offset += size;
      }
      if (normalEnd) {
        result = pipeline.finish();
        EXPECT_EQ(result.bytesIn, raw.size());
      }
      etm.finish(normalEnd);
      const auto count = output.events().size();
      etm.finish(normalEnd);
      EXPECT_EQ(output.events().size(), count); // Finishing a retained store twice never duplicates rows.
    } catch (...) {
      etm.finish(false);
      throw;
    }
  }

  std::vector<const EtmTraceEvent*> etm(std::optional<std::string> packet = std::nullopt,
                                       std::optional<std::uint8_t> id = std::nullopt) const
  {
    std::vector<const EtmTraceEvent*> rows;
    for (const auto& event : output.events()) {
      const auto* record = traceEventPayload<EtmTraceEvent>(event);
      if (record && (!packet || record->packet == *packet) && (!id || event.route.traceBusId == id)) {
        rows.push_back(record);
      }
    }
    return rows;
  }

  std::vector<const EtmTraceEvent*> instructions(std::optional<std::uint8_t> id = std::nullopt) const
  {
    std::vector<const EtmTraceEvent*> rows;
    for (const auto* record : etm(std::nullopt, id)) {
      if (record->opcode) {
        EXPECT_TRUE(record->packet.empty());
        rows.push_back(record);
      }
    }
    return rows;
  }

  std::vector<std::uint64_t> pcs(std::optional<std::uint8_t> id = std::nullopt) const
  {
    std::vector<std::uint64_t> values;
    for (const auto* record : instructions(id)) {
      require(record->pc.has_value(), "instruction row has a PC");
      values.push_back(*record->pc);
    }
    return values;
  }

  std::size_t issues(std::optional<std::uint8_t> id = std::nullopt) const
  {
    return static_cast<std::size_t>(std::count_if(output.events().begin(), output.events().end(),
      [id](const auto& event) {
        return isTraceEvent<TraceIssueEvent>(event) && (!id || event.route.traceBusId == id);
      }));
  }

  static bool field(const EtmTraceEvent& event, const std::string& name, const std::string& value)
  {
    return std::find(event.fields.begin(), event.fields.end(), std::make_pair(name, value)) != event.fields.end();
  }

  std::string summary() const
  {
    std::ostringstream text;
    for (const auto& event : output.events()) {
      text << "stream=" << static_cast<unsigned>(event.route.traceBusId.value_or(0U)) << ' ';
      if (const auto* record = traceEventPayload<EtmTraceEvent>(event)) {
        text << record->packet;
        for (const auto& entry : record->fields) {
          text << ' ' << entry.first << '=' << entry.second;
        }
      } else if (const auto* issue = traceEventPayload<TraceIssueEvent>(event)) {
        text << formatTraceMessage(issue->message, TraceMessageStyle::Detailed);
      }
      text << '\n';
    }
    for (const auto& event : diagnostics.events()) {
      text << event.message << '\n';
    }
    return text.str();
  }

  CollectingEventSink output;
  CollectingDiagnosticSink diagnostics;
  DecodeResult result;

private:
  static std::string hexRecord(std::uint8_t type, std::uint16_t address, const Bytes& data)
  {
    Bytes bytes{static_cast<std::uint8_t>(data.size()), static_cast<std::uint8_t>(address >> 8U),
                static_cast<std::uint8_t>(address & 0xffU), type};
    bytes.insert(bytes.end(), data.begin(), data.end());
    unsigned sum = 0U;
    for (const auto byte : bytes) {
      sum += byte;
    }
    bytes.push_back(static_cast<std::uint8_t>((0U - sum) & 0xffU));
    std::ostringstream text;
    text << ':' << std::hex << std::setfill('0');
    for (const auto byte : bytes) {
      text << std::setw(2) << static_cast<unsigned>(byte);
    }
    return text.str() + '\n';
  }

  TemporaryTestPath m_root;
  unsigned m_imageCount = 0U;
};

TEST(CtraceUnitTests, testEtmTracePacketModeNeedsNoImageForEitherProtocol)
{
  for (const auto core : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    EtmTraceFixture fixture;
    const auto bytes = core == EtmCore::CortexM4 ? EtmTraceFixture::m4({0x88U, 0x66U})
      : EtmTraceFixture::m7({0xf7U, 0x2dU, 0x01U});
    fixture.run({EtmTraceFixture::source(core, 6U)}, EtmOutputMode::Packets, {{6U, bytes}});
    const auto atoms = fixture.etm(core == EtmCore::CortexM4 ? "P_HDR" : "I_ATOM_F1");
    ASSERT_EQ(atoms.size(), 1U);
    EXPECT_EQ(atoms.front()->packetBytes, core == EtmCore::CortexM4 ? EtmTraceFixture::Bytes{0x88U}
                                                                 : EtmTraceFixture::Bytes{0xf7U});
    EXPECT_EQ(atoms.front()->packetSize, 1U);
    EXPECT_FALSE(atoms.front()->pc);
    EXPECT_FALSE(atoms.front()->opcode);
    EXPECT_TRUE(fixture.pcs().empty());
    EXPECT_EQ(fixture.issues(), 0U);
    EXPECT_TRUE(fixture.diagnostics.events().empty());
  }
}

TEST(CtraceUnitTests, testEtmTraceEventOnlyNeedsNoImageInPcMode)
{
  EtmTraceFixture fixture;
  auto source = EtmTraceFixture::source(EtmCore::CortexM4, 6U);
  source.eventOnly = true;
  source.haltRefs = {"tracehalt#0"};
  fixture.run({source}, EtmOutputMode::Instructions, {{6U, {0U, 0U, 0U, 0U, 0U, 0x80U, 0x0cU}}});
  EXPECT_EQ(fixture.etm("TRIGGER").size(), 1U) << fixture.summary();
  EXPECT_EQ(fixture.etm("").size(), 1U);
  EXPECT_TRUE(fixture.pcs().empty());
  EXPECT_EQ(fixture.issues(), 0U);
  EXPECT_TRUE(fixture.diagnostics.events().empty());
}

TEST(CtraceUnitTests, testEtmTraceAbsentSourcesDoNotReportMissingSynchronization)
{
  EtmTraceFixture fixture;
  fixture.run({EtmTraceFixture::source(EtmCore::CortexM4, 6U),
                EtmTraceFixture::source(EtmCore::CortexM7, 7U)}, EtmOutputMode::Packets, {});
  EXPECT_TRUE(fixture.output.events().empty());
  EXPECT_TRUE(fixture.diagnostics.events().empty());
}

TEST(CtraceUnitTests, testEtmTraceUnsynchronizedPayloadFailsOnlyItsObservedSource)
{
  EtmTraceFixture fixture;
  fixture.run({EtmTraceFixture::source(EtmCore::CortexM4, 6U),
                EtmTraceFixture::source(EtmCore::CortexM7, 7U)}, EtmOutputMode::Packets,
               {{6U, {0x55U, 0x55U, 0x55U}}});
  EXPECT_EQ(fixture.issues(6U), 1U);
  EXPECT_EQ(fixture.issues(7U), 0U);
  EXPECT_TRUE(fixture.etm(std::nullopt, 7U).empty());
  EXPECT_TRUE(fixture.pcs().empty());
}

TEST(CtraceUnitTests, testEtmTraceM4TerminalPendingRangeIsWithheld)
{
  for (const auto chunk : {16U, 65536U}) {
    SCOPED_TRACE(chunk);
    EtmTraceFixture fixture;
    const auto image = fixture.image({0x00U, 0xbfU, 0x00U, 0xbfU});
    fixture.run({EtmTraceFixture::source(EtmCore::CortexM4, 6U, image)}, EtmOutputMode::Instructions,
                 {{6U, EtmTraceFixture::m4({0x88U})}}, chunk);
    EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U}));
    const auto terminal = fixture.etm("EO_TRACE");
    ASSERT_EQ(terminal.size(), 1U);
    EXPECT_TRUE(EtmTraceFixture::field(*terminal.front(), "unresolved", "1"));
    EXPECT_TRUE(EtmTraceFixture::field(*terminal.front(), "pending_ranges", "1"));
    EXPECT_EQ(fixture.issues(), 0U);
  }
}

TEST(CtraceUnitTests, testEtmTraceM4ContinuationConfirmsBothPackedAtoms)
{
  EtmTraceFixture fixture;
  const auto image = fixture.image({0x00U, 0xbfU, 0x00U, 0xbfU});
  fixture.run({EtmTraceFixture::source(EtmCore::CortexM4, 6U, image)}, EtmOutputMode::Instructions,
               {{6U, EtmTraceFixture::m4({0x88U, 0x66U})}});
  EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U, 0x1002U}));
  const auto terminal = fixture.etm("EO_TRACE");
  ASSERT_EQ(terminal.size(), 1U);
  EXPECT_FALSE(EtmTraceFixture::field(*terminal.front(), "unresolved", "1"));
  EXPECT_EQ(fixture.issues(), 0U);
}

TEST(CtraceUnitTests, testEtmTraceM4CancellationRetainsOnlyConfirmedPrefixAndCancelPacket)
{
  EtmTraceFixture fixture;
  const auto image = fixture.image({0x00U, 0xbfU, 0x00U, 0xbfU});
  fixture.run({EtmTraceFixture::source(EtmCore::CortexM4, 6U, image)}, EtmOutputMode::Instructions,
               {{6U, EtmTraceFixture::m4({0x88U, 0x95U, 0x49U, 0x3eU})}});
  EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U}));
  const auto canceled = fixture.etm("BRANCH_ADDRESS");
  ASSERT_EQ(canceled.size(), 1U);
  EXPECT_TRUE(EtmTraceFixture::field(*canceled.front(), "cancel_previous", "1"));
  EXPECT_EQ(canceled.front()->packetBytes, (EtmTraceFixture::Bytes{0x95U, 0x49U, 0x3eU}));
  EXPECT_EQ(fixture.etm("EXCEPTION").size(), 1U);
  EXPECT_EQ(fixture.issues(), 0U);
}

TEST(CtraceUnitTests, testEtmTraceM7ExplicitCommitProducesExactImageEndInstruction)
{
  EtmTraceFixture fixture;
  const auto image = fixture.image({0x70U, 0x47U}); // BX LR, exactly one Thumb16 instruction.
  fixture.run({EtmTraceFixture::source(EtmCore::CortexM7, 7U, image)}, EtmOutputMode::Instructions,
               {{7U, EtmTraceFixture::m7({0xf7U, 0x2dU, 0x01U})}});
  EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U}));
  const auto instructions = fixture.instructions();
  ASSERT_EQ(instructions.size(), 1U);
  EXPECT_EQ(instructions.front()->opcode, 0x4770U);
  EXPECT_EQ(instructions.front()->value, 3U);
  EXPECT_EQ(fixture.issues(), 0U);
}

TEST(CtraceUnitTests, testEtmTraceM7TerminalDiscardDoesNotInventPendingInstruction)
{
  EtmTraceFixture fixture;
  const auto image = fixture.image({0x70U, 0x47U});
  fixture.run({EtmTraceFixture::source(EtmCore::CortexM7, 7U, image)}, EtmOutputMode::Instructions,
               {{7U, EtmTraceFixture::m7({0xf7U, 0x00U, 0x03U})}});
  SCOPED_TRACE(fixture.summary());
  EXPECT_TRUE(fixture.pcs().empty());
  EXPECT_EQ(fixture.issues(), 0U);
  EXPECT_TRUE(std::any_of(fixture.diagnostics.events().begin(), fixture.diagnostics.events().end(),
    [](const auto& event) { return event.severity == DiagnosticSink::Severity::Info; }));
}

TEST(CtraceUnitTests, testEtmTraceAbortDoesNotFlushM4PendingTail)
{
  EtmTraceFixture fixture;
  const auto image = fixture.image({0x00U, 0xbfU, 0x00U, 0xbfU});
  fixture.run({EtmTraceFixture::source(EtmCore::CortexM4, 6U, image)}, EtmOutputMode::Instructions,
               {{6U, EtmTraceFixture::m4({0x88U})}}, 65536U, std::nullopt, false);
  EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U}));
  EXPECT_TRUE(fixture.etm("EO_TRACE").empty());
  EXPECT_EQ(fixture.issues(), 0U);
}

TEST(CtraceUnitTests, testEtmTraceMixedItmAndEtmSourcesUseProcessorLocalImages)
{
  EtmTraceFixture fixture;
  const auto m4Image = fixture.image({0x00U, 0xbfU});
  const auto m7Image = fixture.image({0x70U, 0x47U});
  auto itm = FormattedTraceTestSupport::itmHardwareSync();
  const auto payload = FormattedTraceTestSupport::itmSoftwarePacket(3U, 0x5aU);
  itm.insert(itm.end(), payload.begin(), payload.end());
  fixture.run({EtmTraceFixture::source(EtmCore::CortexM4, 6U, m4Image),
                EtmTraceFixture::source(EtmCore::CortexM7, 7U, m7Image)}, EtmOutputMode::Instructions,
               {{6U, EtmTraceFixture::m4({0x84U, 0x66U})}, {8U, itm},
                {7U, EtmTraceFixture::m7({0xf7U, 0x2dU, 0x01U})}}, 16U, 8U);
  EXPECT_EQ(fixture.pcs(6U), (std::vector<std::uint64_t>{0x1000U}));
  EXPECT_EQ(fixture.pcs(7U), (std::vector<std::uint64_t>{0x1000U}));
  const auto m4 = fixture.instructions(6U);
  const auto m7 = fixture.instructions(7U);
  ASSERT_EQ(m4.size(), 1U);
  ASSERT_EQ(m7.size(), 1U);
  EXPECT_EQ(m4.front()->opcode, 0xbf00U);
  EXPECT_EQ(m7.front()->opcode, 0x4770U);
  unsigned softwareRows = 0U;
  for (const auto& event : fixture.output.events()) {
    if (const auto* software = traceEventPayload<SoftwareTraceEvent>(event)) {
      ++softwareRows;
      EXPECT_EQ(event.route, EtmTraceFixture::route(8U));
      EXPECT_EQ(software->channel, 3U);
      EXPECT_EQ(software->value, 0x5aU);
    }
  }
  EXPECT_EQ(softwareRows, 1U);
  EXPECT_EQ(fixture.issues(), 0U);
}

TEST(CtraceUnitTests, testEtmTraceM4ImageGapPreservesPrefixAndResumesAtKnownCode)
{
  for (const auto chunk : {16U, 65536U}) {
    SCOPED_TRACE(chunk);
    EtmTraceFixture fixture;
    const auto image = fixture.image(std::vector<std::pair<std::uint16_t, EtmTraceFixture::Bytes>>{
      {0x1000U, {0x00U, 0xbfU}}, {0x2000U, {0x08U, 0x46U}}});
    auto bytes = EtmTraceFixture::m4({0x88U}); // First instruction known; second atom reaches an image hole.
    const auto resumed = EtmTraceFixture::m4({0x84U, 0x66U}, 0x2000U);
    bytes.insert(bytes.end(), resumed.begin(), resumed.end());
    fixture.run({EtmTraceFixture::source(EtmCore::CortexM4, 6U, image)}, EtmOutputMode::Instructions,
                 {{6U, bytes}}, chunk);
    SCOPED_TRACE(fixture.summary());
    EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U, 0x2000U}));
    const auto gap = fixture.etm("ADDR_NACC");
    ASSERT_EQ(gap.size(), 1U);
    EXPECT_EQ(gap.front()->address, 0x1002U);
    const auto fallback = fixture.etm("P_HDR");
    ASSERT_EQ(fallback.size(), 1U);
    EXPECT_EQ(fallback.front()->packetBytes, (EtmTraceFixture::Bytes{0x88U}));
    EXPECT_TRUE(EtmTraceFixture::field(*fallback.front(), "image_gap", "1"));
    const auto records = fixture.etm();
    EXPECT_EQ(std::count_if(records.begin(), records.end(), [](const auto* row) {
      return EtmTraceFixture::field(*row, "image_gap", "1");
    }), 1);
    bool emittedPrefix = false;
    std::optional<std::uint64_t> prefixOrigin;
    for (const auto& event : fixture.output.events()) {
      const auto* record = traceEventPayload<EtmTraceEvent>(event);
      if (record && record->opcode && record->pc == 0x1000U) {
        emittedPrefix = true;
        prefixOrigin = event.index;
      }
      if (record == fallback.front()) {
        EXPECT_TRUE(emittedPrefix);
        EXPECT_EQ(prefixOrigin, event.index);
      }
    }
    EXPECT_EQ(fixture.issues(), 0U);
    const auto warnings = std::count_if(fixture.diagnostics.events().begin(), fixture.diagnostics.events().end(),
      [](const auto& event) { return event.severity == DiagnosticSink::Severity::Warning; });
    EXPECT_EQ(warnings, 1);
  }
}

TEST(CtraceUnitTests, testEtmTraceM7TraceInfoAloneDoesNotEstablishFullDecodeSynchronization)
{
  EtmTraceFixture fixture;
  auto bytes = EtmTraceFixture::m7({});
  bytes.resize(15U); // Complete A-Sync + Trace Info, with no address or context.
  fixture.run({EtmTraceFixture::source(EtmCore::CortexM7, 7U, fixture.image({0x70U, 0x47U}))},
               EtmOutputMode::Instructions, {{7U, bytes}});
  EXPECT_EQ(fixture.issues(), 1U);
  EXPECT_TRUE(fixture.pcs().empty());
}

TEST(CtraceUnitTests, testEtmTraceM7DiscardAfterCommitPreservesConfirmedPrefix)
{
  EtmTraceFixture fixture;
  const auto image = fixture.image({0x70U, 0x47U});
  fixture.run({EtmTraceFixture::source(EtmCore::CortexM7, 7U, image)}, EtmOutputMode::Instructions,
               {{7U, EtmTraceFixture::m7({0xf7U, 0x2dU, 0x01U, 0x00U, 0x03U})}});
  SCOPED_TRACE(fixture.summary());
  EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U}));
  EXPECT_EQ(fixture.issues(), 0U);
}

TEST(CtraceUnitTests, testEtmTraceInvalidPacketPreservesEarlierConfirmedRanges)
{
  for (const auto chunk : {16U, 65536U}) {
    SCOPED_TRACE(chunk);
    EtmTraceFixture fixture;
    const auto image = fixture.image({0x00U, 0xbfU});
    EXPECT_NO_THROW(fixture.run({EtmTraceFixture::source(EtmCore::CortexM4, 6U, image)},
      EtmOutputMode::Instructions, {{6U, EtmTraceFixture::m4({0x84U, 0x66U, 0x34U})}}, chunk));
    SCOPED_TRACE(fixture.summary());
    EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U}));
    EXPECT_FALSE(fixture.etm("I_RESERVED").empty());
    EXPECT_GT(fixture.issues(), 0U);
    EXPECT_NE(fixture.summary().find("did not regain complete synchronization"), std::string::npos);
  }
}

TEST(CtraceUnitTests, testEtmTraceAbsentFullDecoderSourcesDoNotReportMissingSynchronization)
{
  EtmTraceFixture fixture;
  fixture.run({EtmTraceFixture::source(EtmCore::CortexM4, 6U, fixture.image({0x00U, 0xbfU})),
                EtmTraceFixture::source(EtmCore::CortexM7, 7U, fixture.image({0x70U, 0x47U}))},
               EtmOutputMode::Instructions, {});
  EXPECT_EQ(fixture.issues(), 0U);
  EXPECT_TRUE(fixture.pcs().empty());
  EXPECT_TRUE(fixture.diagnostics.events().empty());
}

TEST(CtraceUnitTests, testEtmTraceTruncatedPacketRetainsStatusBytesAndConfirmedPrefix)
{
  for (const auto core : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    SCOPED_TRACE(static_cast<unsigned>(core));
    EtmTraceFixture fixture;
    const auto image = fixture.image(core == EtmCore::CortexM4 ? EtmTraceFixture::Bytes{0x00U, 0xbfU}
                                                            : EtmTraceFixture::Bytes{0x70U, 0x47U});
    const auto bytes = core == EtmCore::CortexM4 ? EtmTraceFixture::m4({0x84U, 0x66U, 0x95U})
      : EtmTraceFixture::m7({0xf7U, 0x2dU, 0x01U, 0x95U});
    EXPECT_NO_THROW(fixture.run({EtmTraceFixture::source(core, 6U, image)},
      EtmOutputMode::Instructions, {{6U, bytes}}));
    SCOPED_TRACE(fixture.summary());
    EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U}));
    const auto incomplete = fixture.etm(core == EtmCore::CortexM4 ? "INCOMPLETE_EOT." : "I_INCOMPLETE_EOT");
    ASSERT_EQ(incomplete.size(), 1U);
    EXPECT_EQ(incomplete.front()->packetBytes, (EtmTraceFixture::Bytes{0x95U}));
    EXPECT_TRUE(EtmTraceFixture::field(*incomplete.front(), "record", "status"));
    EXPECT_GT(fixture.issues(), 0U);
  }
}

TEST(CtraceUnitTests, testEtmTraceIncompleteEndStillFinalizesBufferedItmEvents)
{
  for (const auto core : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    for (const auto chunk : {16U, 65536U}) {
      SCOPED_TRACE(static_cast<unsigned>(core));
      SCOPED_TRACE(chunk);
      EtmTraceFixture fixture;
      const auto image = fixture.image(core == EtmCore::CortexM4 ? EtmTraceFixture::Bytes{0x00U, 0xbfU}
                                                              : EtmTraceFixture::Bytes{0x70U, 0x47U});
      EtmTraceDecoder etm({EtmTraceFixture::source(core, 6U, image)}, EtmOutputMode::Instructions,
                           fixture.output, fixture.diagnostics);
      const std::vector<TraceRouteIdentity> identities{EtmTraceFixture::route(6U), EtmTraceFixture::route(8U)};
      const OpenCsdItmSessionFactory factory = [&etm, &identities]
        (OpenCsdPacketCollector& collector, OpenCsdErrorController& errors) {
          return std::make_unique<OpenCsdFormattedItmSession>(identities, collector, errors, collector,
              OpenCsdUnsupportedTraceIdSink{}, OpenCsdSkippedBytesSink{}, &etm);
        };
      DecodePipeline pipeline({{identities[0], 1U}, {identities[1], 1U}},
                               OpenCsdItmInputMode::CoreSightFormatted, fixture.output, factory);
      const auto bytes = core == EtmCore::CortexM4 ? EtmTraceFixture::m4({0x84U, 0x66U, 0x95U})
                                                 : EtmTraceFixture::m7({0xf7U, 0x2dU, 0x01U, 0x95U});
      auto itm = FormattedTraceTestSupport::itmHardwareSync();
      const auto payload = FormattedTraceTestSupport::itmSoftwarePacket(3U, 0x5aU);
      itm.insert(itm.end(), payload.begin(), payload.end());
      const auto raw = FormattedTraceTestSupport::memoryAlignedFrames({{6U, bytes}, {8U, itm}});
      for (std::size_t offset = 0U; offset < raw.size();) {
        const auto size = std::min<std::size_t>(chunk, raw.size() - offset);
        pipeline.push({raw.data() + offset, size});
        offset += size;
      }
      // No timestamp followed this software packet: only normal pipeline completion can publish it.
      EXPECT_TRUE(std::none_of(fixture.output.events().begin(), fixture.output.events().end(), [](const auto& event) {
        return isTraceEvent<SoftwareTraceEvent>(event);
      }));
      EXPECT_NO_THROW(fixture.result = pipeline.finish());
      etm.finish(true);
      SCOPED_TRACE(fixture.summary());
      EXPECT_EQ(fixture.result.bytesIn, raw.size());
      EXPECT_EQ(fixture.pcs(6U), (std::vector<std::uint64_t>{0x1000U}));
      EXPECT_EQ(fixture.etm(core == EtmCore::CortexM4 ? "INCOMPLETE_EOT." : "I_INCOMPLETE_EOT", 6U).size(), 1U);
      EXPECT_TRUE(fixture.etm("EO_TRACE", 6U).empty());
      EXPECT_GT(fixture.issues(6U), 0U);
      EXPECT_EQ(fixture.issues(8U), 0U);
      unsigned softwareRows = 0U;
      for (const auto& event : fixture.output.events()) {
        if (const auto* software = traceEventPayload<SoftwareTraceEvent>(event)) {
          ++softwareRows;
          EXPECT_EQ(event.route.traceBusId, 8U);
          EXPECT_EQ(software->channel, 3U);
          EXPECT_EQ(software->value, 0x5aU);
        }
        if (const auto* issue = traceEventPayload<TraceIssueEvent>(event)) {
          EXPECT_NE(issue->code, TraceIssueCode::DataLoss);
          EXPECT_EQ(issue->severity, TraceIssueSeverity::Error);
        }
      }
      EXPECT_EQ(softwareRows, 1U);
    }
  }
}

TEST(CtraceUnitTests, testEtmTraceSourceEndIsolationRequiresExactEvidenceAndSafeResponse)
{
  struct CompletionCase {
    ocsd_datapath_resp_t response;
    bool endOfTrace;
    bool isolated;
  };
  const std::vector<CompletionCase> cases{
    {OCSD_RESP_CONT, true, true}, {OCSD_RESP_WARN_CONT, true, true},
    {OCSD_RESP_ERR_CONT, true, true}, {OCSD_RESP_FATAL_INVALID_DATA, true, true},
    {OCSD_RESP_WAIT, true, false}, {OCSD_RESP_WARN_WAIT, true, false},
    {OCSD_RESP_ERR_WAIT, true, false}, {OCSD_RESP_FATAL_NOT_INIT, true, false},
    {OCSD_RESP_FATAL_INVALID_OP, true, false}, {OCSD_RESP_FATAL_INVALID_PARAM, true, false},
    {OCSD_RESP_FATAL_SYS_ERR, true, false}, {OCSD_RESP_CONT, false, false}};
  for (const auto& test : cases) {
    SCOPED_TRACE(static_cast<unsigned>(test.response));
    SCOPED_TRACE(test.endOfTrace);
    EtmTraceFixture fixture;
    EtmAdapterCallbacks callbacks;
    OpenCsdErrorController errors;
    EtmTraceDecoder decoder({EtmTraceFixture::source(EtmCore::CortexM4, 6U)},
                            EtmOutputMode::Packets, fixture.output, fixture.diagnostics);
    OpenCsdTreeSession tree(OCSD_TRC_SRC_FRAME_FORMATTED, OCSD_DFRMTR_FRAME_MEM_ALIGN, errors, callbacks);
    decoder.createDecoders(tree, errors);
    const auto raw = FormattedTraceTestSupport::memoryAlignedFrames({{6U, EtmTraceFixture::m4({0x95U})}});
    errors.beginDataPathCall();
    decoder.beginOperation();
    std::uint32_t processed = 0U;
    const auto response = tree.traceDataIn(OCSD_OP_DATA, 0U, static_cast<std::uint32_t>(raw.size()),
                                           raw.data(), &processed);
    ASSERT_EQ(processed, raw.size());
    ASSERT_EQ(decoder.completeOperation(response), OCSD_RESP_CONT);

    errors.beginDataPathCall();
    decoder.beginOperation();
    ASSERT_FALSE(OCSD_DATA_RESP_IS_FATAL(tree.traceDataIn(OCSD_OP_EOT, 0U, 0U, nullptr, nullptr)));
    const auto completion = decoder.completeOperation(test.response, test.endOfTrace);
    const auto reported = errors.decide(completion).errors;
    ASSERT_EQ(reported.size(), 1U);
    const auto& terminal = reported.front();
    ASSERT_EQ(terminal.code, OCSD_ERR_DATA_DECODE_FATAL);
    EXPECT_EQ(decoder.isSourceEndError(terminal), test.isolated);
    if (test.isolated) {
      auto unrelated = terminal;
      unrelated.channel = 7U;
      EXPECT_FALSE(decoder.isSourceEndError(unrelated));
      unrelated.channel.reset();
      EXPECT_FALSE(decoder.isSourceEndError(unrelated));
      unrelated = terminal;
      unrelated.hasIndex = false;
      EXPECT_FALSE(decoder.isSourceEndError(unrelated));
      unrelated = terminal;
      ++unrelated.index;
      EXPECT_FALSE(decoder.isSourceEndError(unrelated));
      unrelated = terminal;
      unrelated.code = OCSD_ERR_BAD_DECODE_PKT;
      EXPECT_FALSE(decoder.isSourceEndError(unrelated));
      unrelated = terminal;
      unrelated.message += " from another operation";
      EXPECT_FALSE(decoder.isSourceEndError(unrelated));
      decoder.beginOperation();
      EXPECT_FALSE(decoder.isSourceEndError(terminal));
    }
    decoder.finish(test.isolated);
  }
}

TEST(CtraceUnitTests, testEtmTraceSourceFailurePreservesOtherSourcesConfirmedPrefix)
{
  for (const auto chunk : {16U, 65536U}) {
    SCOPED_TRACE(chunk);
    EtmTraceFixture fixture;
    const auto m4Image = fixture.image({0x00U, 0xbfU});
    const auto m7Image = fixture.image({0x70U, 0x47U});
    EXPECT_NO_THROW(fixture.run({EtmTraceFixture::source(EtmCore::CortexM4, 6U, m4Image),
                               EtmTraceFixture::source(EtmCore::CortexM7, 7U, m7Image)},
      EtmOutputMode::Instructions, {{7U, EtmTraceFixture::m7({0xf7U, 0x2dU, 0x01U})},
        {6U, EtmTraceFixture::m4({0x84U, 0x66U, 0x34U})}}, chunk));
    SCOPED_TRACE(fixture.summary());
    EXPECT_EQ(fixture.pcs(6U), (std::vector<std::uint64_t>{0x1000U}));
    EXPECT_EQ(fixture.pcs(7U), (std::vector<std::uint64_t>{0x1000U}));
    EXPECT_FALSE(fixture.etm("I_RESERVED", 6U).empty());
    EXPECT_TRUE(fixture.etm("I_RESERVED", 7U).empty());
  }
}

TEST(CtraceUnitTests, testEtmTraceItmRecoveryPreservesContinuingEtmState)
{
  EtmTraceFixture fixture;
  auto itm = FormattedTraceTestSupport::itmHardwareSync();
  itm.push_back(0x04U); // Reserved ITM header.
  const auto sync = FormattedTraceTestSupport::itmHardwareSync();
  itm.insert(itm.end(), sync.begin(), sync.end());
  const auto software = FormattedTraceTestSupport::itmSoftwarePacket(1U, 'R');
  itm.insert(itm.end(), software.begin(), software.end());
  const auto image = fixture.image({0x00U, 0xbfU, 0x00U, 0xbfU});
  ASSERT_NO_THROW(fixture.run({EtmTraceFixture::source(EtmCore::CortexM4, 6U, image)},
      EtmOutputMode::Instructions, {{6U, EtmTraceFixture::m4({0x84U, 0x66U})},
        {7U, itm}, {6U, {0x84U, 0x66U}}}, 16U, 7U));
  EXPECT_EQ(fixture.pcs(6U), (std::vector<std::uint64_t>{0x1000U, 0x1002U}));
  EXPECT_EQ(fixture.issues(6U), 0U);
  EXPECT_GT(fixture.issues(7U), 0U);
}

TEST(CtraceUnitTests, testEtmTraceRejectsMissingDuplicateAndUnknownSources)
{
  EtmTraceFixture fixture;
  auto source = EtmTraceFixture::source(EtmCore::CortexM4, 6U);
  EXPECT_THROW((EtmTraceDecoder({source, source}, EtmOutputMode::Packets,
                                fixture.output, fixture.diagnostics)), std::invalid_argument);
  source.route.traceBusId.reset();
  EXPECT_THROW((EtmTraceDecoder({source}, EtmOutputMode::Packets,
                                fixture.output, fixture.diagnostics)), std::invalid_argument);
  EtmTraceDecoder decoder({}, EtmOutputMode::Packets, fixture.output, fixture.diagnostics);
  EXPECT_THROW(decoder.receivedData(6U, 0U, 1U), std::invalid_argument);
}

TEST(CtraceUnitTests, testEtmTraceRejectsForeignLoggerAndSupportsSourceLocalRecovery)
{
  EtmTraceFixture fixture;
  EtmAdapterCallbacks callbacks;
  EtmTraceDecoder decoder({EtmTraceFixture::source(EtmCore::CortexM4, 6U, fixture.image({0U, 0xbfU}))},
                          EtmOutputMode::Instructions, fixture.output, fixture.diagnostics);
  ocsdDefaultErrorLogger foreignLogger;
  EXPECT_THROW((OpenCsdFormattedItmSession({EtmTraceFixture::route(6U)}, callbacks, foreignLogger,
      callbacks, {}, {}, &decoder)), std::invalid_argument);
  OpenCsdErrorController errors;
  OpenCsdFormattedItmSession session({EtmTraceFixture::route(6U), EtmTraceFixture::route(7U)},
                                     callbacks, errors, callbacks, {}, {}, &decoder);
  EXPECT_TRUE(session.supportsRouteRecovery(6U));
  EXPECT_TRUE(session.supportsRouteRecovery(7U));
  EXPECT_TRUE(session.ownsRouteRecovery(6U));
  EXPECT_FALSE(session.ownsRouteRecovery(7U));
  EXPECT_EQ(session.resetRoute(7U, 0U), OCSD_RESP_CONT);
  auto raw = FormattedTraceTestSupport::memoryAlignedFrames({{6U, EtmTraceFixture::m4({0x66U})}});
  std::uint32_t processed = 0U;
  EXPECT_EQ(session.pushData(0U, static_cast<std::uint32_t>(raw.size()), raw.data(), processed), OCSD_RESP_CONT);
  EXPECT_EQ(processed, raw.size());
  EXPECT_EQ(session.flush(), OCSD_RESP_CONT);
  EXPECT_EQ(session.endOfTrace(), OCSD_RESP_CONT);
  decoder.finish(true);
  EXPECT_EQ(fixture.issues(), 0U);
}

TEST(CtraceUnitTests, testEtmTraceShortFeedFromBlockedItmConsumerIsInputFatal)
{
  EtmTraceFixture fixture;
  EtmAdapterCallbacks callbacks;
  callbacks.response = OCSD_RESP_WAIT;
  EtmTraceDecoder decoder({EtmTraceFixture::source(EtmCore::CortexM4, 6U, fixture.image({0U, 0xbfU}))},
                          EtmOutputMode::Instructions, fixture.output, fixture.diagnostics);
  OpenCsdErrorController errors;
  OpenCsdFormattedItmSession session({EtmTraceFixture::route(6U), EtmTraceFixture::route(7U)},
                                     callbacks, errors, callbacks, {}, {}, &decoder);
  auto itm = FormattedTraceTestSupport::itmHardwareSync();
  for (unsigned index = 0U; index < 32U; ++index) {
    const auto packet = FormattedTraceTestSupport::itmSoftwarePacket(3U, index);
    itm.insert(itm.end(), packet.begin(), packet.end());
  }
  auto raw = FormattedTraceTestSupport::memoryAlignedFrames({{7U, itm}});
  std::uint32_t processed = 0U;
  EXPECT_EQ(session.pushData(0U, static_cast<std::uint32_t>(raw.size()), raw.data(), processed),
            OCSD_RESP_FATAL_SYS_ERR);
  EXPECT_GT(processed, 0U);
  EXPECT_LT(processed, raw.size());
  decoder.finish(false);
  EXPECT_TRUE(fixture.output.events().empty());
}

TEST(CtraceUnitTests, testEtmTracePacketCallbackSpoolFailuresReturnThroughSessionBoundary)
{
  for (const auto core : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    SCOPED_TRACE(static_cast<unsigned>(core));
    EtmTraceFixture fixture;
    EtmAdapterCallbacks callbacks;
    EtmTraceDecoder::StorageOptions storage{0U, [] { return std::unique_ptr<EtmRecordStore::Stream>{}; }};
    EtmTraceDecoder decoder({EtmTraceFixture::source(core, 6U)}, EtmOutputMode::Packets,
                            fixture.output, fixture.diagnostics, storage);
    OpenCsdErrorController errors;
    OpenCsdFormattedItmSession session({EtmTraceFixture::route(6U)}, callbacks, errors,
                                       callbacks, {}, {}, &decoder);
    const auto payload = core == EtmCore::CortexM4 ? EtmTraceFixture::m4({0x88U, 0x66U})
                                                 : EtmTraceFixture::m7({0xf7U});
    auto raw = FormattedTraceTestSupport::memoryAlignedFrames({{6U, payload}});
    std::uint32_t processed = 0U;
    EXPECT_TRUE(throwsWithMessage([&] {
      session.pushData(0U, static_cast<std::uint32_t>(raw.size()), raw.data(), processed);
    }, "Unable to create instruction-trace spool"));
    EXPECT_NO_THROW(decoder.finish(false));
    EXPECT_TRUE(fixture.output.events().empty());
  }
}

TEST(CtraceUnitTests, testEtmTraceMemoryAccessorNeverBorrowsAnotherSourcesImage)
{
  EtmTraceFixture fixture;
  EtmAdapterCallbacks callbacks;
  OpenCsdErrorController errors;
  DecodeTree* rawTree = nullptr;
  const OpenCsdTreeSession::TreeLifecycle lifecycle{
    [&](ocsd_dcd_tree_src_t type, std::uint32_t flags) {
      rawTree = DecodeTree::CreateDecodeTree(type, flags);
      return rawTree;
    }, [](DecodeTree* tree) { DecodeTree::DestroyDecodeTree(tree); }};
  EtmTraceDecoder decoder({EtmTraceFixture::source(EtmCore::CortexM4, 6U, fixture.image({0x00U, 0xbfU})),
                            EtmTraceFixture::source(EtmCore::CortexM7, 7U)},
                           EtmOutputMode::Instructions, fixture.output, fixture.diagnostics);
  OpenCsdTreeSession tree(OCSD_TRC_SRC_FRAME_FORMATTED, OCSD_DFRMTR_FRAME_MEM_ALIGN,
                          errors, callbacks, lifecycle);
  decoder.createDecoders(tree, errors);
  ASSERT_NE(rawTree, nullptr);
  ASSERT_NE(rawTree->getMemAccMapper(), nullptr);
  for (const std::uint8_t id : {6U, 7U, 8U}) {
    std::uint8_t bytes[4]{0xccU, 0xccU, 0xccU, 0xccU};
    std::uint32_t count = 4U;
    EXPECT_EQ(rawTree->getMemAccMapper()->ReadTargetMemory(0x1000U, id, OCSD_MEM_SPACE_ANY, &count, bytes), OCSD_OK);
    EXPECT_EQ(count, id == 6U ? 2U : 0U);
    EXPECT_EQ(bytes[0], id == 6U ? 0x00U : 0xccU);
    EXPECT_EQ(bytes[2], 0xccU);
  }
}

TEST(CtraceUnitTests, testEtmTraceRejectsReorderedElementsAfterConfirmedPrefix)
{
  EtmTraceFixture fixture;
  EtmAdapterCallbacks callbacks;
  OpenCsdErrorController errors;
  EtmTraceDecoder decoder({EtmTraceFixture::source(EtmCore::CortexM4, 6U, fixture.image({0U, 0xbfU}))},
                          EtmOutputMode::Instructions, fixture.output, fixture.diagnostics);
  OpenCsdFormattedItmSession session({EtmTraceFixture::route(6U)}, callbacks, errors, callbacks, {}, {}, &decoder);
  decoder.beginOperation();
  OcsdTraceElement element;
  element.init();
  element.elem_type = OCSD_GEN_TRC_ELEM_TRACE_ON;
  decoder.element(20U, 6U, element);
  decoder.element(10U, 6U, element);
  EXPECT_EQ(decoder.completeOperation(OCSD_RESP_CONT), OCSD_RESP_CONT);
  EXPECT_TRUE(throwsWithMessage([&] { decoder.finish(true); }, "order"));
  ASSERT_EQ(fixture.output.events().size(), 1U);
  EXPECT_EQ(fixture.output.events().front().index, 20U);
  EXPECT_NO_THROW(decoder.finish(false));
}

TEST(CtraceUnitTests, testEtmTraceUnavailableRangeDoesNotFabricateInstructions)
{
  EtmTraceFixture fixture;
  EtmAdapterCallbacks callbacks;
  OpenCsdErrorController errors;
  EtmTraceDecoder decoder({EtmTraceFixture::source(EtmCore::CortexM4, 6U, fixture.image({0x00U, 0xbfU}))},
                          EtmOutputMode::Instructions, fixture.output, fixture.diagnostics);
  OpenCsdFormattedItmSession session({EtmTraceFixture::route(6U)}, callbacks, errors, callbacks, {}, {}, &decoder);
  decoder.beginOperation();
  OcsdTraceElement element;
  element.init();
  element.elem_type = OCSD_GEN_TRC_ELEM_INSTR_RANGE;
  element.isa = ocsd_isa_thumb2;
  element.st_addr = 0x2000U;
  element.en_addr = 0x2002U;
  element.num_instr_range = 1U;
  element.last_instr_sz = 2U;
  decoder.element(20U, 6U, element);
  EXPECT_EQ(decoder.completeOperation(OCSD_RESP_CONT), OCSD_RESP_CONT);
  decoder.finish(true);
  EXPECT_TRUE(fixture.pcs().empty());
}

TEST(CtraceUnitTests, testEtmTraceReplayFailureDoesNotSuppressAnotherSourceOrCleanupError)
{
  for (const int scenario : {0, 1, 2}) {
    const bool failOutput = scenario != 0;
    EtmTraceFixture fixture;
    EtmAdapterCallbacks callbacks;
    OpenCsdErrorController errors;
    EtmSelectiveFailureSink rejecting;
    EtmFailingDiagnosticSink failingDiagnostics;
    auto& diagnostics = scenario == 2 ? static_cast<DiagnosticSink&>(failingDiagnostics)
                                     : static_cast<DiagnosticSink&>(fixture.diagnostics);
    auto& output = failOutput ? static_cast<TraceEventSink&>(rejecting) : static_cast<TraceEventSink&>(fixture.output);
    bool failClose = false;
    unsigned closes = 0U;
    EtmTraceDecoder::StorageOptions storage{0U, [&] { return std::make_unique<EtmCloseFailingSpool>(failClose, closes); }};
    EtmTraceDecoder decoder({EtmTraceFixture::source(EtmCore::CortexM4, 6U, fixture.image({0U, 0xbfU})),
                              EtmTraceFixture::source(EtmCore::CortexM7, 7U, fixture.image({0x70U, 0x47U}))},
                             EtmOutputMode::Instructions, output, diagnostics, storage);
    OpenCsdFormattedItmSession session({EtmTraceFixture::route(6U), EtmTraceFixture::route(7U)},
                                       callbacks, errors, callbacks, {}, {}, &decoder);
    decoder.beginOperation();
    OcsdTraceElement element;
    element.init();
    element.elem_type = OCSD_GEN_TRC_ELEM_TRACE_ON;
    decoder.element(20U, 6U, element);
    decoder.element(30U, 7U, element);
    EXPECT_EQ(decoder.completeOperation(OCSD_RESP_CONT), OCSD_RESP_CONT);
    EXPECT_EQ(closes, 2U);
    failClose = true;
    EXPECT_TRUE(throwsWithMessage([&] { decoder.finish(true); },
      failOutput ? "injected source output failure" : "Unable to close instruction-trace spool"));
    const auto& events = failOutput ? rejecting.output.events() : fixture.output.events();
    EXPECT_EQ(events.size(), failOutput ? 1U : 2U);
    ASSERT_FALSE(events.empty());
    EXPECT_EQ(events.back().route.traceBusId, 7U);
    EXPECT_EQ(closes, 4U);
    const auto& cleanup = scenario == 2 ? failingDiagnostics.events : fixture.diagnostics.events();
    ASSERT_EQ(cleanup.size(), failOutput ? 2U : 1U);
    for (const auto& diagnostic : cleanup) {
      EXPECT_EQ(diagnostic.severity, DiagnosticSink::Severity::Error);
      EXPECT_EQ(diagnostic.message, "Unable to close instruction-trace spool");
    }
    EXPECT_NE(std::find(cleanup.back().context.begin(), cleanup.back().context.end(),
                       std::make_pair(std::string("stream"), std::string("7"))), cleanup.back().context.end());
    EXPECT_NO_THROW(decoder.finish(false));
  }
}

TEST(CtraceUnitTests, testEtmTraceInitialUnsynchronizedBytesAreNonfailingAfterSynchronization)
{
  EtmTraceFixture fixture;
  auto bytes = EtmTraceFixture::m4({0x88U, 0x66U});
  bytes.insert(bytes.begin(), {0x55U, 0x55U});
  fixture.run({EtmTraceFixture::source(EtmCore::CortexM4, 6U)}, EtmOutputMode::Packets, {{6U, bytes}});
  EXPECT_EQ(fixture.issues(), 0U);
  ASSERT_EQ(fixture.diagnostics.events().size(), 1U);
  EXPECT_EQ(fixture.diagnostics.singleEvent().severity, DiagnosticSink::Severity::Info);
  EXPECT_EQ(fixture.diagnostics.singleEvent().impact, DiagnosticSink::Impact::NonFailing);
}

TEST(CtraceUnitTests, testEtmFullDecoderUsesPacketEventsAndTimestampExactlyOnce)
{
  for (const auto chunk : {16U, 65536U}) {
    EtmTraceFixture fixture;
    auto source = EtmTraceFixture::source(EtmCore::CortexM7, 7U, fixture.image({0x70U, 0x47U}));
    source.haltRefs = {"tracehalt#0"};
    fixture.run({source}, EtmOutputMode::Instructions,
                {{7U, EtmTraceFixture::m7({0x75U, 0x03U, 0x80U, 0x20U, 0x0cU, 0xf7U, 0x2dU, 1U})}}, chunk);
    SCOPED_TRACE(fixture.summary());
    EXPECT_EQ(fixture.etm("I_EVENT").size(), 2U);
    EXPECT_TRUE(fixture.etm("EVENT").empty());
    EXPECT_EQ(fixture.etm("I_TIMESTAMP").size(), 1U);
    EXPECT_TRUE(fixture.etm("TIMESTAMP").empty());
    EXPECT_EQ(fixture.etm("CYCLE_COUNT").size(), 1U);
    const auto& events = fixture.output.events();
    EXPECT_EQ(std::count_if(events.begin(), events.end(), [](const auto& event) {
      return isTraceEvent<GlobalTimestampTraceEvent>(event);
    }), 1);
    EXPECT_EQ(std::count_if(events.begin(), events.end(), [](const auto& event) {
      const auto* row = traceEventPayload<EtmTraceEvent>(event);
      return row && row->trigger;
    }), 1);
  }
}

TEST(CtraceUnitTests, testEtmAttachedAndStandaloneCyclesFollowTheirAssociatedOutput)
{
  EtmTraceFixture fixture;
  EtmAdapterCallbacks callbacks;
  OpenCsdErrorController errors;
  EtmTraceDecoder decoder({EtmTraceFixture::source(EtmCore::CortexM4, 6U, fixture.image({0U, 0xbfU}))},
                          EtmOutputMode::Instructions, fixture.output, fixture.diagnostics);
  OpenCsdFormattedItmSession session({EtmTraceFixture::route(6U)}, callbacks, errors, callbacks, {}, {}, &decoder);
  decoder.beginOperation();
  OcsdTraceElement element;
  element.init();
  element.elem_type = OCSD_GEN_TRC_ELEM_INSTR_RANGE;
  element.isa = ocsd_isa_thumb2;
  element.st_addr = 0x1000U;
  element.en_addr = 0x1002U;
  element.num_instr_range = 1U;
  element.last_instr_sz = 2U;
  element.last_instr_exec = 1U;
  element.setCycleCount(12U);
  decoder.element(10U, 6U, element);
  element.init();
  element.elem_type = OCSD_GEN_TRC_ELEM_CYCLE_COUNT;
  element.setCycleCount(7U);
  decoder.element(11U, 6U, element);
  ASSERT_EQ(decoder.completeOperation(OCSD_RESP_CONT), OCSD_RESP_CONT);
  decoder.finish(true);
  const auto rows = fixture.etm();
  ASSERT_EQ(rows.size(), 3U);
  EXPECT_TRUE(rows[0]->packet.empty());
  EXPECT_EQ(rows[0]->pc, 0x1000U);
  EXPECT_EQ(rows[0]->opcode, 0xbf00U);
  EXPECT_EQ(rows[1]->packet, "CYCLE_COUNT");
  EXPECT_EQ(rows[1]->value, 12U);
  EXPECT_EQ(rows[2]->packet, "CYCLE_COUNT");
  EXPECT_EQ(rows[2]->value, 7U);
  for (const auto& event : fixture.output.events()) {
    EXPECT_FALSE(event.tcyc);
  }
}

TEST(CtraceUnitTests, testEtmTraceOnSelectorReplacesTheGenericNotification)
{
  EtmTraceFixture fixture;
  auto source = EtmTraceFixture::source(EtmCore::CortexM7, 7U, fixture.image({0x70U, 0x47U}));
  auto bytes = EtmTraceFixture::m7({0xf7U, 0x2dU, 1U});
  bytes.insert(bytes.begin() + 15, 0x04U);
  fixture.run({source}, EtmOutputMode::Instructions, {{7U, bytes}});
  SCOPED_TRACE(fixture.summary());
  EXPECT_EQ(fixture.etm("I_TRACE_ON").size(), 1U);
  EXPECT_TRUE(fixture.etm("TRACE_ON").empty());
  EXPECT_EQ(fixture.pcs().size(), 1U);
}

TEST(CtraceUnitTests, testEtmUnassignedTriggerAndEventOnlyRecovery)
{
  for (const auto chunk : {16U, 65536U}) {
    EtmTraceFixture fixture;
    auto source = EtmTraceFixture::source(EtmCore::CortexM4, 6U);
    source.eventOnly = true;
    const EtmTraceFixture::Bytes bytes{0U, 0U, 0U, 0U, 0U, 0x80U, 0x0cU, 0x34U,
                                       0U, 0U, 0U, 0U, 0U, 0x80U, 0x0cU};
    fixture.run({source}, EtmOutputMode::Instructions, {{6U, bytes}}, chunk);
    SCOPED_TRACE(fixture.summary());
    EXPECT_EQ(fixture.etm("TRIGGER").size(), 2U);
    EXPECT_TRUE(fixture.etm("").empty());
    EXPECT_EQ(fixture.etm("I_RESERVED").size(), 1U);
    EXPECT_GT(fixture.issues(), 0U);
  }
}
