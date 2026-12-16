/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "CodeImageProvider.h"
#include "CtraceMain.h"
#include "DecodePipeline.h"
#include "EtmTraceDecoder.h"
#include "FormattedTraceTestSupport.h"
#include "OpenCsdErrorController.h"
#include "OpenCsdFormattedItmSession.h"
#include "OpenCsdPacketCollector.h"
#include "OpenCsdTreeSession.h"
#include "TestPath.h"
#include "TestSupport.h"
#include "common/trc_gen_elem.h"
#include "opencsd/etmv3/trc_pkt_types_etmv3.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <iomanip>
#include <initializer_list>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <utility>
#include <variant>
#include <vector>

/** @brief Exercises source recovery through the real formatter, OpenCSD, and production pipeline. */
class EtmRecoveryFixture final {
public:
  using Bytes = std::vector<std::uint8_t>;
  using Segment = FormattedTraceTestSupport::Segment;

  struct CliResult {
    int status;
    std::string output;
    std::string diagnostics;
    std::string csv;
  };

  EtmRecoveryFixture() : m_root("ctrace-etm-recovery-test") { m_root.createDirectory(); }

  static void append(Bytes& destination, const Bytes& bytes)
  {
    destination.insert(destination.end(), bytes.begin(), bytes.end());
  }

  static Bytes async(EtmCore core)
  {
    Bytes bytes(core == EtmCore::CortexM4 ? 5U : 11U, 0U);
    bytes.push_back(0x80U);
    return bytes;
  }

  static Bytes address(EtmCore core, std::uint32_t pc, bool context = true)
  {
    Bytes bytes;
    if (core == EtmCore::CortexM4) {
      bytes = {0x08U, 0x20U}; // I-Sync, instruction trace enabled.
      pc |= 1U; // Thumb state.
    } else {
      bytes = {static_cast<std::uint8_t>(context ? 0x83U : 0x9bU)};
    }
    for (unsigned shift = 0U; shift < 32U; shift += 8U) {
      // ETMv4 IS1 omits address bit zero in its first payload byte.
      bytes.push_back(static_cast<std::uint8_t>(pc >> (core == EtmCore::CortexM7 && shift == 0U ? 1U : shift)));
    }
    if (core == EtmCore::CortexM7 && context) {
      bytes.push_back(0x03U); // AArch32, EL3 secure; matches the qualified M7 fixture.
    }
    return bytes;
  }

  static Bytes execute(EtmCore core)
  {
    // M4 IGNORE resolves cancellation lookahead; M7 explicitly commits one E atom.
    return core == EtmCore::CortexM4 ? Bytes{0x84U, 0x66U} : Bytes{0xf7U, 0x2dU, 0x01U};
  }

  static Bytes trace(EtmCore core, std::uint32_t pc = 0x1000U)
  {
    auto bytes = async(core);
    if (core == EtmCore::CortexM7) {
      append(bytes, {0x01U, 0x01U, 0U}); // Trace Info, no initial speculation.
    }
    append(bytes, address(core, pc));
    append(bytes, execute(core));
    return bytes;
  }

  static std::uint8_t invalidHeader(EtmCore core)
  {
    return core == EtmCore::CortexM4 ? 0x34U : 0x08U;
  }

  static TraceRouteIdentity route(std::uint8_t id) { return {TraceRouteId(id), id}; }

  EtmDecodeSource source(EtmCore core, std::uint8_t id, bool withImage = true)
  {
    EtmDecodeSource source;
    source.route = route(id);
    source.processorName = "CPU" + std::to_string(id);
    source.decoder.core = core;
    if (core == EtmCore::CortexM4) {
      source.decoder.registers = {{"ETMIDR", 0x4114f250U}, {"ETMCCER", 0x18541800U}, {"ETMCR", 0x810U}};
    } else {
      source.decoder.registers = {{"TRCIDR0", 0x080006e1U}, {"TRCIDR1", 0x4100f401U},
        {"TRCIDR2", 4U}, {"TRCIDR8", 1U}, {"TRCIDR9", 0U}, {"TRCIDR10", 0U},
        {"TRCIDR11", 0U}, {"TRCIDR12", 0U}, {"TRCIDR13", 0U}, {"TRCCONFIGR", 1U}};
    }
    if (withImage) {
      const auto path = imageFile(core);
      auto image = std::make_shared<CodeImageProvider>();
      image->load(path, CodeImageFormat::IntelHex);
      source.image = std::move(image);
    }
    return source;
  }

  void run(std::vector<EtmDecodeSource> sources, const std::vector<Segment>& segments,
           std::size_t chunkSize, EtmOutputMode mode = EtmOutputMode::Instructions,
           EtmTraceDecoder::StorageOptions storage = {})
  {
    std::vector<TraceRouteIdentity> identities;
    std::vector<CortexMDecodeRoute> routes;
    for (const auto& source : sources) {
      identities.push_back(source.route);
      routes.push_back({source.route, 1U});
    }
    EtmTraceDecoder etm(std::move(sources), mode, output, diagnostics, std::move(storage));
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
      result = pipeline.finish();
      EXPECT_EQ(result.bytesIn, raw.size());
      etm.finish(true);
    } catch (...) {
      etm.finish(false);
      throw;
    }
  }

  std::vector<const EtmTraceEvent*> rows(const std::string& packet, std::uint8_t id) const
  {
    std::vector<const EtmTraceEvent*> rows;
    for (const auto& event : output.events()) {
      const auto* row = traceEventPayload<EtmTraceEvent>(event);
      if (row && row->packet == packet && event.route.traceBusId == id) {
        rows.push_back(row);
      }
    }
    return rows;
  }

  std::vector<const EtmTraceEvent*> instructions(std::uint8_t id) const
  {
    std::vector<const EtmTraceEvent*> result;
    for (const auto* row : rows("", id)) {
      if (row->opcode) {
        result.push_back(row);
      }
    }
    return result;
  }

  std::vector<std::uint64_t> pcs(std::uint8_t id = 6U) const
  {
    std::vector<std::uint64_t> pcs;
    for (const auto* row : instructions(id)) {
      require(row->pc.has_value(), "recovery instruction has a PC");
      pcs.push_back(*row->pc);
    }
    return pcs;
  }

  std::size_t issues(std::uint8_t id) const
  {
    return static_cast<std::size_t>(std::count_if(output.events().begin(), output.events().end(),
      [id](const auto& event) { return isTraceEvent<TraceIssueEvent>(event) && event.route.traceBusId == id; }));
  }

  std::vector<int> nativeErrors(std::uint8_t id) const
  {
    std::vector<int> codes;
    for (const auto& event : output.events()) {
      const auto* issue = traceEventPayload<TraceIssueEvent>(event);
      if (issue && event.route.traceBusId == id) {
        const auto* diagnostic = std::get_if<TraceNativeDiagnostic>(&issue->message.data);
        if (diagnostic && diagnostic->errorCode) {
          codes.push_back(*diagnostic->errorCode);
        }
      }
    }
    return codes;
  }

  /** @brief Uses the real CLI to verify that successful resynchronization does not erase failure status. */
  CliResult runCli(EtmCore core, const Bytes& bytes)
  {
    const auto image = imageFile(core);
    const bool m4 = core == EtmCore::CortexM4;
    const auto prefix = m4 ? "ETMv3_" : "ETMv4_";
    const auto control = m4 ? "ETMCR" : "TRCCONFIGR";
    const auto registers = source(core, 6U, false).decoder.registers;
    std::ostringstream config;
    config << "ctrace-run:\n"
              "  ctrace-disable:\n"
              "  ctrace-images:\n"
              "    - pname: CPU\n"
              "      file: " << image.filename().string() << "\n"
              "      type: hex\n"
              "  ctrace-caps:\n"
              "    - pname: CPU\n"
              "      core: " << (m4 ? "CM4" : "CM7") << "\n"
              "      regs:\n";
    for (const auto& entry : registers) {
      if (entry.first != control) {
        config << "        - {name: " << prefix << entry.first << ", value: " << entry.second << "}\n";
      }
    }
    config << "  ctrace-refs:\n"
              "    - ref: CPU/instructions\n"
              "      type: " << (m4 ? "etmv3" : "etmv4") << "\n"
              "      pname: CPU\n"
              "      stream: 6\n"
              "      regs:\n"
              "        - {name: " << prefix << control << ", value: " << registers.at(control) << "}\n";
    writeTestFile(m_root.path() / "capture.ctrace-run.yml", config.str());
    const auto raw = FormattedTraceTestSupport::memoryAlignedFrames({{6U, bytes}});
    writeTestFile(m_root.path() / "capture.TB.raw", std::string(raw.begin(), raw.end()));
    ConsoleCapture console;
    const auto status = CtraceMain({"ctrace", m_root.path().string(), "--csv", "--channel", "TB"});
    return {status, console.output.str(), console.diagnostics.str(),
            readTestTextFile(m_root.path() / "capture.TB.csv")};
  }

  CollectingEventSink output;
  CollectingDiagnosticSink diagnostics;
  DecodeResult result;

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

  static std::string hexRecord(std::uint16_t address, const Bytes& payload)
  {
    Bytes bytes{static_cast<std::uint8_t>(payload.size()), static_cast<std::uint8_t>(address >> 8U),
                static_cast<std::uint8_t>(address), 0U};
    append(bytes, payload);
    unsigned sum = 0U;
    for (const auto byte : bytes) {
      sum += byte;
    }
    bytes.push_back(static_cast<std::uint8_t>(0U - sum));
    std::ostringstream text;
    text << ':' << std::hex << std::setfill('0');
    for (const auto byte : bytes) {
      text << std::setw(2) << static_cast<unsigned>(byte);
    }
    return text.str() + '\n';
  }

  std::filesystem::path imageFile(EtmCore core)
  {
    const auto path = m_root.path() / (std::to_string(m_images++) + ".hex");
    const Bytes instructions = core == EtmCore::CortexM4 ? Bytes{0x00U, 0xbfU, 0x00U, 0xbfU}
                                                         : Bytes{0x70U, 0x47U, 0x70U, 0x47U};
    std::string text;
    // 0x1800 is deliberately mapped: false synchronization must not be hidden by an image hole.
    for (const auto address : {0x1000U, 0x1800U, 0x2000U, 0x3000U}) {
      text += hexRecord(static_cast<std::uint16_t>(address), instructions);
    }
    writeTestFile(path, text + ":00000001FF\n");
    return path;
  }

  TemporaryTestPath m_root;
  unsigned m_images = 0U;
};

/** @brief Checks adapter transaction boundaries while retaining a real configured OpenCSD tree. */
class EtmRecoveryAdapter final : public ITrcGenElemIn {
public:
  EtmRecoveryAdapter(EtmRecoveryFixture& fixture, std::vector<EtmDecodeSource> sources,
                     EtmOutputMode mode = EtmOutputMode::Instructions,
                     const std::vector<TraceRouteIdentity>& routes = {})
    : decoder(std::move(sources), mode, fixture.output, fixture.diagnostics),
      tree(OCSD_TRC_SRC_FRAME_FORMATTED, OCSD_DFRMTR_FRAME_MEM_ALIGN, errors, *this)
  {
    decoder.createDecoders(tree, errors, routes);
  }

  void begin()
  {
    errors.beginDataPathCall();
    decoder.beginOperation();
  }

  void marker(std::uint64_t index, std::uint8_t channel = 6U)
  {
    OcsdTraceElement element;
    element.init();
    element.setType(OCSD_GEN_TRC_ELEM_SYNC_MARKER);
    EXPECT_EQ(decoder.element(index, channel, element), OCSD_RESP_CONT);
  }

  ocsd_datapath_resp_t data(const EtmRecoveryFixture::Bytes& bytes)
  {
    const auto raw = FormattedTraceTestSupport::memoryAlignedFrames({{6U, bytes}});
    std::uint32_t consumed = 0U;
    const auto response = tree.traceDataIn(OCSD_OP_DATA, position, static_cast<std::uint32_t>(raw.size()),
                                          raw.data(), &consumed);
    EXPECT_EQ(consumed, raw.size());
    position += consumed;
    return response;
  }

  static OpenCsdErrorRecord error(ocsd_err_t code, std::uint64_t index = 20U,
                                 std::uint8_t channel = 6U, ocsd_err_severity_t severity = OCSD_ERR_SEV_ERROR)
  {
    OpenCsdErrorRecord error;
    error.severity = severity;
    error.code = code;
    error.hasIndex = true;
    error.index = index;
    error.channel = channel;
    return error;
  }

  ocsd_datapath_resp_t TraceElemIn(ocsd_trc_index_t index, std::uint8_t channel,
                                  const OcsdTraceElement& element) override
  {
    return decoder.element(index, channel, element);
  }

  OpenCsdErrorController errors;
  EtmTraceDecoder decoder;
  OpenCsdTreeSession tree;
  ocsd_trc_index_t position = 0U;
};

TEST(CtraceUnitTests, testEtmRecoveryM4RequiresAsyncAndIsyncBeforeResuming)
{
  for (const auto chunk : {16U, 32U, 65536U}) {
    SCOPED_TRACE(chunk);
    EtmRecoveryFixture fixture;
    const auto core = EtmCore::CortexM4;
    auto bytes = EtmRecoveryFixture::trace(core);
    bytes.push_back(EtmRecoveryFixture::invalidHeader(core));
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::execute(core));
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::address(core, 0x1800U)); // No A-Sync yet.
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::execute(core));
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::async(core));
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::execute(core)); // No I-Sync yet.
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::trace(core, 0x2000U));
    ASSERT_NO_THROW(fixture.run({fixture.source(core, 6U)}, {{6U, bytes}}, chunk));
    EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U, 0x2000U}));
    EXPECT_GT(fixture.issues(6U), 0U);
    ASSERT_EQ(fixture.rows("I_RESERVED", 6U).size(), 1U);
    EXPECT_EQ(fixture.rows("I_RESERVED", 6U).front()->packetBytes, (EtmRecoveryFixture::Bytes{0x34U}));
  }
}

TEST(CtraceUnitTests, testEtmRecoveryM4MalformedBranchCannotConfirmPendingInstruction)
{
  const auto core = EtmCore::CortexM4;
  const EtmRecoveryFixture::Bytes malformed{0x81U, 0x80U, 0x80U, 0x80U, 0U};
  for (const auto chunk : {16U, 32U, 65536U}) {
    SCOPED_TRACE(chunk);
    EtmRecoveryFixture fixture;
    auto bytes = EtmRecoveryFixture::trace(core);
    bytes.push_back(0x84U); // The instruction at 0x1002 is still subject to cancellation.
    EtmRecoveryFixture::append(bytes, malformed); // Unknown ISA: not valid cancellation lookahead.
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::trace(core, 0x2000U));
    ASSERT_NO_THROW(fixture.run({fixture.source(core, 6U)}, {{6U, bytes}}, chunk));
    EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U, 0x2000U}));
    const auto errors = fixture.nativeErrors(6U);
    EXPECT_NE(std::find(errors.begin(), errors.end(), OCSD_ERR_BAD_PACKET_SEQ), errors.end());
    const auto invalid = fixture.rows("BAD_SEQUENCE", 6U);
    ASSERT_EQ(invalid.size(), 1U);
    EXPECT_EQ(invalid.front()->packetBytes, malformed);
    EXPECT_FALSE(invalid.front()->address.has_value());
    EXPECT_FALSE(invalid.front()->pc.has_value());
    EXPECT_EQ(invalid.front()->fields,
      (std::vector<std::pair<std::string, std::string>>{{"record", "status"}, {"reason", "BAD_SEQUENCE"},
        {"packet.err_type", std::to_string(static_cast<unsigned>(ETM3_PKT_BRANCH_ADDRESS))}}));
  }
}

TEST(CtraceUnitTests, testEtmRecoveryM4DisabledDataPacketIsCorruptionRatherThanUnsupportedDecoder)
{
  const auto core = EtmCore::CortexM4;
  for (const auto header : EtmRecoveryFixture::Bytes{0x02U, 0x50U}) {
    for (const auto chunk : {16U, 32U, 65536U}) {
      SCOPED_TRACE(header);
      SCOPED_TRACE(chunk);
      EtmRecoveryFixture fixture;
      auto bytes = EtmRecoveryFixture::trace(core);
      bytes.push_back(0x84U); // An invalid data header must not confirm this pending instruction.
      bytes.push_back(header);
      EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::trace(core, 0x2000U));
      ASSERT_NO_THROW(fixture.run({fixture.source(core, 6U)}, {{6U, bytes}}, chunk));
      EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U, 0x2000U}));
      const auto errors = fixture.nativeErrors(6U);
      EXPECT_NE(std::find(errors.begin(), errors.end(), OCSD_ERR_INVALID_PCKT_HDR), errors.end());
      EXPECT_EQ(std::find(errors.begin(), errors.end(), OCSD_ERR_HW_CFG_UNSUPP), errors.end());
      const auto invalid = fixture.rows("BAD_TRACEMODE", 6U);
      ASSERT_EQ(invalid.size(), 1U);
      EXPECT_EQ(invalid.front()->packetBytes, (EtmRecoveryFixture::Bytes{header}));
    }
  }
}

TEST(CtraceUnitTests, testEtmRecoveryM7RequiresFreshTraceInfoAddressAndContext)
{
  for (const auto chunk : {16U, 32U, 65536U}) {
    SCOPED_TRACE(chunk);
    EtmRecoveryFixture fixture;
    const auto core = EtmCore::CortexM7;
    auto bytes = EtmRecoveryFixture::trace(core);
    bytes.push_back(EtmRecoveryFixture::invalidHeader(core));
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::address(core, 0x1800U)); // No A-Sync/Trace Info.
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::execute(core));
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::async(core));
    EtmRecoveryFixture::append(bytes, {0x01U, 0x01U, 0U});
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::execute(core)); // No address or context.
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::address(core, 0x1800U, false));
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::execute(core)); // Address alone is insufficient.
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::trace(core, 0x2000U));
    ASSERT_NO_THROW(fixture.run({fixture.source(core, 6U)}, {{6U, bytes}}, chunk));
    EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U, 0x2000U}));
    EXPECT_GT(fixture.issues(6U), 0U);
    ASSERT_EQ(fixture.rows("I_RESERVED", 6U).size(), 1U);
    EXPECT_EQ(fixture.rows("I_RESERVED", 6U).front()->packetBytes, (EtmRecoveryFixture::Bytes{0x08U}));
  }
}

TEST(CtraceUnitTests, testEtmRecoveryCanRecoverRepeatedlyWithoutDuplicatingInstructions)
{
  for (const auto core : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    for (const auto chunk : {16U, 65536U}) {
      SCOPED_TRACE(static_cast<unsigned>(core));
      SCOPED_TRACE(chunk);
      EtmRecoveryFixture fixture;
      auto bytes = EtmRecoveryFixture::trace(core);
      for (const auto address : {0x2000U, 0x3000U}) {
        bytes.push_back(EtmRecoveryFixture::invalidHeader(core));
        EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::trace(core, address));
      }
      // Force transaction and retained records through real spool files, including recovery boundaries.
      ASSERT_NO_THROW(fixture.run({fixture.source(core, 6U)}, {{6U, bytes}}, chunk,
                                  EtmOutputMode::Instructions, {0U, {}}));
      EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U, 0x2000U, 0x3000U}));
      EXPECT_EQ(fixture.rows("I_RESERVED", 6U).size(), 2U);
      EXPECT_GE(fixture.issues(6U), 2U);
    }
  }
}

TEST(CtraceUnitTests, testEtmRecoveryDoesNotResetHealthyOtherProtocolSource)
{
  for (const auto damagedCore : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    for (const auto chunk : {16U, 32U, 65536U}) {
      SCOPED_TRACE(static_cast<unsigned>(damagedCore));
      SCOPED_TRACE(chunk);
      EtmRecoveryFixture fixture;
      const auto healthyCore = damagedCore == EtmCore::CortexM4 ? EtmCore::CortexM7 : EtmCore::CortexM4;
      auto damaged = EtmRecoveryFixture::trace(damagedCore);
      damaged.push_back(EtmRecoveryFixture::invalidHeader(damagedCore));
      EtmRecoveryFixture::Bytes continuation;
      if (healthyCore == EtmCore::CortexM7) {
        // BX LR needs a new address, but this is neither A-Sync nor Trace Info.
        continuation = EtmRecoveryFixture::address(healthyCore, 0x1002U);
      }
      EtmRecoveryFixture::append(continuation, EtmRecoveryFixture::execute(healthyCore));
      ASSERT_NO_THROW(fixture.run({fixture.source(damagedCore, 6U), fixture.source(healthyCore, 7U)},
          {{7U, EtmRecoveryFixture::trace(healthyCore)}, {6U, damaged}, {7U, continuation},
           {6U, EtmRecoveryFixture::trace(damagedCore, 0x2000U)}}, chunk));
      EXPECT_EQ(fixture.pcs(6U), (std::vector<std::uint64_t>{0x1000U, 0x2000U}));
      EXPECT_EQ(fixture.pcs(7U), (std::vector<std::uint64_t>{0x1000U, 0x1002U}));
      EXPECT_GT(fixture.issues(6U), 0U);
      EXPECT_EQ(fixture.issues(7U), 0U);
      EXPECT_TRUE(fixture.rows("I_RESERVED", 7U).empty());
      const auto healthyInstructions = fixture.instructions(7U);
      ASSERT_EQ(healthyInstructions.size(), 2U);
      EXPECT_EQ(healthyInstructions.back()->opcode, healthyCore == EtmCore::CortexM4 ? 0xbf00U : 0x4770U);
    }
  }
}

TEST(CtraceUnitTests, testEtmRecoveryDropsUnconfirmedInstructionsAtCorruption)
{
  for (const auto core : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    EtmRecoveryFixture fixture;
    auto bytes = EtmRecoveryFixture::trace(core);
    if (core == EtmCore::CortexM7) {
      EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::address(core, 0x1002U));
    }
    bytes.push_back(core == EtmCore::CortexM4 ? 0x84U : 0xf7U); // No lookahead/commit for 0x1002.
    bytes.push_back(EtmRecoveryFixture::invalidHeader(core));
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::trace(core, 0x2000U));
    ASSERT_NO_THROW(fixture.run({fixture.source(core, 6U)}, {{6U, bytes}}, 65536U));
    EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U, 0x2000U}));
    EXPECT_GT(fixture.issues(6U), 0U);
  }
}

TEST(CtraceUnitTests, testEtmRecoveryKeepsPacketOnlySourcesIndependentOfImages)
{
  for (const auto core : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    EtmRecoveryFixture fixture;
    auto bytes = EtmRecoveryFixture::trace(core);
    bytes.push_back(EtmRecoveryFixture::invalidHeader(core));
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::trace(core, 0x2000U));
    ASSERT_NO_THROW(fixture.run({fixture.source(core, 6U, false)}, {{6U, bytes}}, 16U, EtmOutputMode::Packets));
    EXPECT_EQ(fixture.rows(core == EtmCore::CortexM4 ? "P_HDR" : "I_ATOM_F1", 6U).size(), 2U);
    EXPECT_EQ(fixture.rows("I_RESERVED", 6U).size(), 1U);
    EXPECT_GT(fixture.issues(6U), 0U);
    EXPECT_TRUE(fixture.pcs().empty());
    EXPECT_TRUE(fixture.diagnostics.events().empty());
  }
}

TEST(CtraceUnitTests, testEtmRecoveryM7SilentBadSequenceGetsStructuredDiagnosticAndResynchronizes)
{
  for (const auto chunk : {16U, 65536U}) {
    SCOPED_TRACE(chunk);
    EtmRecoveryFixture fixture;
    const auto core = EtmCore::CortexM7;
    auto bytes = EtmRecoveryFixture::trace(core);
    // The unknown extension produces BAD_SEQUENCE without LogError in the native packet processor.
    EtmRecoveryFixture::append(bytes, {0x00U, 0x06U});
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::trace(core, 0x2000U));
    ASSERT_NO_THROW(fixture.run({fixture.source(core, 6U, false)}, {{6U, bytes}}, chunk,
                                EtmOutputMode::Packets));
    const auto malformed = fixture.rows("I_BAD_SEQUENCE", 6U);
    ASSERT_EQ(malformed.size(), 1U);
    EXPECT_EQ(malformed.front()->packetBytes, (EtmRecoveryFixture::Bytes{0x00U, 0x06U}));
    EXPECT_EQ(fixture.rows("I_ATOM_F1", 6U).size(), 2U);
    const auto errors = fixture.nativeErrors(6U);
    EXPECT_EQ(errors, (std::vector<int>{OCSD_ERR_BAD_DECODE_PKT}));
    EXPECT_TRUE(fixture.pcs().empty());
  }
}

TEST(CtraceUnitTests, testEtmRecoveryM7CommitOverrunRetainsConfirmedPrefixAndResumes)
{
  for (const auto chunk : {16U, 32U, 65536U}) {
    SCOPED_TRACE(chunk);
    EtmRecoveryFixture fixture;
    const auto core = EtmCore::CortexM7;
    auto bytes = EtmRecoveryFixture::trace(core);
    // The first E atom is already committed. A second COMMIT has no P0 element to consume.
    EtmRecoveryFixture::append(bytes, {0x2dU, 0x01U});
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::trace(core, 0x2000U));
    ASSERT_NO_THROW(fixture.run({fixture.source(core, 6U)}, {{6U, bytes}}, chunk));
    EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U, 0x2000U}));
    const auto errors = fixture.nativeErrors(6U);
    EXPECT_NE(std::find(errors.begin(), errors.end(), OCSD_ERR_COMMIT_PKT_OVERRUN), errors.end());
  }
}

TEST(CtraceUnitTests, testEtmRecoveryM7ReturnStackUnderflowDoesNotInventAnAddress)
{
  for (const auto chunk : {16U, 32U, 65536U}) {
    SCOPED_TRACE(chunk);
    EtmRecoveryFixture fixture;
    const auto core = EtmCore::CortexM7;
    auto source = fixture.source(core, 6U);
    source.decoder.registers["TRCCONFIGR"] |= 0x1000U; // Return stack enabled, IDR0 already advertises it.
    auto bytes = EtmRecoveryFixture::trace(core);
    // BX LR has no matching preceding BL. A following E atom with no address forces an empty pop.
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::execute(core));
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::trace(core, 0x2000U));
    ASSERT_NO_THROW(fixture.run({std::move(source)}, {{6U, bytes}}, chunk));
    EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U, 0x2000U}));
    const auto errors = fixture.nativeErrors(6U);
    EXPECT_NE(std::find(errors.begin(), errors.end(), OCSD_ERR_RET_STACK_OVERFLOW), errors.end());
  }
}

TEST(CtraceUnitTests, testEtmRecoveryDoesNotHideIncompletePacketAtEof)
{
  for (const auto core : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    EtmRecoveryFixture fixture;
    auto bytes = EtmRecoveryFixture::trace(core);
    bytes.push_back(EtmRecoveryFixture::invalidHeader(core));
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::trace(core, 0x2000U));
    bytes.push_back(0x95U); // Incomplete branch address (M4) / short address (M7).
    ASSERT_NO_THROW(fixture.run({fixture.source(core, 6U)}, {{6U, bytes}}, 16U));
    EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U, 0x2000U}));
    const auto incomplete = fixture.rows(core == EtmCore::CortexM4 ? "INCOMPLETE_EOT." : "I_INCOMPLETE_EOT", 6U);
    ASSERT_EQ(incomplete.size(), 1U);
    EXPECT_EQ(incomplete.front()->packetBytes, (EtmRecoveryFixture::Bytes{0x95U}));
    EXPECT_GE(fixture.issues(6U), 2U);
  }
}

TEST(CtraceUnitTests, testEtmRecoveryIncompletePacketAtEofDoesNotPreventHealthySourceFinalization)
{
  for (const auto damagedCore : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    for (const auto chunk : {16U, 65536U}) {
      SCOPED_TRACE(static_cast<unsigned>(damagedCore));
      SCOPED_TRACE(chunk);
      EtmRecoveryFixture fixture;
      const auto healthyCore = damagedCore == EtmCore::CortexM4 ? EtmCore::CortexM7 : EtmCore::CortexM4;
      auto damaged = EtmRecoveryFixture::trace(damagedCore);
      damaged.push_back(0x95U);
      ASSERT_NO_THROW(fixture.run({fixture.source(damagedCore, 6U), fixture.source(healthyCore, 7U)},
          {{6U, damaged}, {7U, EtmRecoveryFixture::trace(healthyCore, 0x2000U)}}, chunk));
      EXPECT_EQ(fixture.pcs(6U), (std::vector<std::uint64_t>{0x1000U}));
      EXPECT_EQ(fixture.pcs(7U), (std::vector<std::uint64_t>{0x2000U}));
      ASSERT_EQ(fixture.rows(damagedCore == EtmCore::CortexM4 ? "INCOMPLETE_EOT." : "I_INCOMPLETE_EOT", 6U).size(), 1U);
      EXPECT_EQ(fixture.rows(damagedCore == EtmCore::CortexM4 ? "INCOMPLETE_EOT." : "I_INCOMPLETE_EOT", 6U).front()->packetBytes,
                (EtmRecoveryFixture::Bytes{0x95U}));
      EXPECT_GT(fixture.issues(6U), 0U);
      EXPECT_TRUE(fixture.rows(healthyCore == EtmCore::CortexM4 ? "INCOMPLETE_EOT." : "I_INCOMPLETE_EOT", 7U).empty());
      EXPECT_EQ(fixture.rows("EO_TRACE", 7U).size(), 1U);
      EXPECT_EQ(fixture.issues(7U), 0U);
    }
  }
}

TEST(CtraceUnitTests, testEtmRecoveryIncompletePacketAtEofStillFailsCli)
{
  for (const auto core : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    SCOPED_TRACE(static_cast<unsigned>(core));
    EtmRecoveryFixture fixture;
    auto bytes = EtmRecoveryFixture::trace(core);
    bytes.push_back(0x95U);
    const auto result = fixture.runCli(core, bytes);
    EXPECT_EQ(result.status, 1) << result.diagnostics;
    EXPECT_TRUE(result.output.empty());
    EXPECT_FALSE(result.diagnostics.empty());
    const auto status = core == EtmCore::CortexM4 ? ",INCOMPLETE_EOT.," : ",I_INCOMPLETE_EOT,";
    EXPECT_NE(result.csv.find(status), std::string::npos) << result.csv;
    const auto type = core == EtmCore::CortexM4 ? "etmv3" : "etmv4";
    const auto opcode = core == EtmCore::CortexM4 ? "0xbf00" : "0x4770";
    EXPECT_NE(result.csv.find(std::string(",6,") + type + ",,," +
        (core == EtmCore::CortexM4 ? "0x01" : "0x03") + ",0x00001000,," + opcode + ","),
              std::string::npos) << result.csv;
  }
}

TEST(CtraceUnitTests, testEtmRecoveryWithoutLaterSyncRetainsPrefixAndReportsUnresolvedSource)
{
  for (const auto core : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    EtmRecoveryFixture fixture;
    auto bytes = EtmRecoveryFixture::trace(core);
    bytes.push_back(EtmRecoveryFixture::invalidHeader(core));
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::execute(core));
    ASSERT_NO_THROW(fixture.run({fixture.source(core, 6U)}, {{6U, bytes}}, 16U));
    EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U}));
    EXPECT_GE(fixture.issues(6U), 2U);
    EXPECT_TRUE(fixture.rows(core == EtmCore::CortexM4 ? "INCOMPLETE_EOT." : "I_INCOMPLETE_EOT", 6U).empty());
  }
}

TEST(CtraceUnitTests, testEtmRecoveryCliReturnsFailureAfterSuccessfulResynchronization)
{
  for (const auto core : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    EtmRecoveryFixture fixture;
    auto bytes = EtmRecoveryFixture::trace(core);
    bytes.push_back(EtmRecoveryFixture::invalidHeader(core));
    EtmRecoveryFixture::append(bytes, EtmRecoveryFixture::trace(core, 0x2000U));
    const auto result = fixture.runCli(core, bytes);
    EXPECT_EQ(result.status, 1) << result.diagnostics;
    EXPECT_TRUE(result.output.empty());
    EXPECT_FALSE(result.diagnostics.empty());
    const auto type = core == EtmCore::CortexM4 ? "etmv3" : "etmv4";
    const auto opcode = core == EtmCore::CortexM4 ? "0xbf00" : "0x4770";
    for (const auto* pc : {"0x00001000", "0x00002000"}) {
      EXPECT_NE(result.csv.find(std::string(",6,") + type + ",,," +
          (core == EtmCore::CortexM4 ? "0x01" : "0x03") + "," + pc + ",," + opcode + ","),
                std::string::npos) << result.csv;
    }
    EXPECT_NE(result.csv.find(",I_RESERVED,"), std::string::npos);
  }
}

TEST(CtraceUnitTests, testEtmRecoveryFatalNativeCodesCannotBeMaskedByRecoverableError)
{
  for (const auto code : {OCSD_ERR_FAIL, OCSD_ERR_MEM, OCSD_ERR_NOT_INIT, OCSD_ERR_INVALID_PARAM_VAL,
                          OCSD_ERR_PKT_INTERP_FAIL, OCSD_ERR_UNSUPPORTED_ISA, OCSD_ERR_HW_CFG_UNSUPP,
                          OCSD_ERR_UNSUPP_DECODE_PKT, OCSD_ERR_MEM_ACC_BAD_LEN, OCSD_ERR_INVALID_OPCODE,
                          OCSD_ERR_BAD_DECODE_IMAGE}) {
    SCOPED_TRACE(static_cast<int>(code));
    EtmRecoveryFixture fixture;
    EtmRecoveryAdapter adapter(fixture, {fixture.source(EtmCore::CortexM7, 6U),
                                         fixture.source(EtmCore::CortexM4, 7U)});
    adapter.begin();
    adapter.marker(1U);
    ASSERT_EQ(adapter.decoder.completeOperation(OCSD_RESP_CONT), OCSD_RESP_CONT);
    adapter.begin();
    adapter.marker(10U);
    adapter.marker(30U, 7U);
    const auto fatal = EtmRecoveryAdapter::error(code);
    EXPECT_FALSE(adapter.decoder.isRecoverableError(fatal));
    adapter.errors.recordError(fatal);
    adapter.errors.recordError(EtmRecoveryAdapter::error(OCSD_ERR_BAD_PACKET_SEQ, 40U, 7U));
    EXPECT_EQ(adapter.decoder.completeOperation(OCSD_RESP_CONT), OCSD_RESP_FATAL_INVALID_DATA);
    adapter.decoder.finish(false);
    ASSERT_EQ(fixture.output.events().size(), 1U);
    EXPECT_EQ(fixture.output.events().front().index, 1U); // Entire current transaction is unsafe.
  }
}

TEST(CtraceUnitTests, testEtmRecoveryUnqualifiedWarningDominatesRecoverableErrorInEitherOrder)
{
  for (const bool warningFirst : {false, true}) {
    SCOPED_TRACE(warningFirst);
    EtmRecoveryFixture fixture;
    EtmRecoveryAdapter adapter(fixture, {fixture.source(EtmCore::CortexM7, 6U)});
    adapter.begin();
    adapter.marker(10U);
    const auto warning = EtmRecoveryAdapter::error(OCSD_ERR_UNSUPPORTED_ISA, 20U, 6U, OCSD_ERR_SEV_WARN);
    const auto corrupt = EtmRecoveryAdapter::error(OCSD_ERR_INVALID_PCKT_HDR, 30U);
    adapter.errors.recordError(warningFirst ? warning : corrupt);
    adapter.errors.recordError(warningFirst ? corrupt : warning);
    EXPECT_EQ(adapter.decoder.completeOperation(OCSD_RESP_CONT), OCSD_RESP_FATAL_INVALID_DATA);
    adapter.decoder.finish(false);
    EXPECT_TRUE(fixture.output.events().empty());
  }
}

TEST(CtraceUnitTests, testEtmRecoveryImageGapWarningDoesNotTurnPacketRecoveryIntoGlobalFailure)
{
  EtmRecoveryFixture fixture;
  EtmRecoveryAdapter adapter(fixture, {fixture.source(EtmCore::CortexM7, 6U),
                                       fixture.source(EtmCore::CortexM4, 7U)});
  adapter.begin();
  adapter.marker(10U);
  adapter.marker(30U, 7U);
  adapter.errors.recordError(EtmRecoveryAdapter::error(OCSD_ERR_MEM_NACC, 15U, 6U, OCSD_ERR_SEV_WARN));
  adapter.errors.recordError(EtmRecoveryAdapter::error(OCSD_ERR_INVALID_PCKT_HDR, 20U));
  EXPECT_EQ(adapter.decoder.completeOperation(OCSD_RESP_CONT), OCSD_RESP_FATAL_INVALID_DATA);
  adapter.decoder.finish(false);
  ASSERT_EQ(fixture.output.events().size(), 2U);
  EXPECT_EQ(fixture.output.events()[0].index, 10U);
  EXPECT_EQ(fixture.output.events()[1].index, 30U);
  EXPECT_EQ(fixture.output.events()[1].route.traceBusId, 7U);
}

TEST(CtraceUnitTests, testEtmRecoveryErrorResponseWithoutDiagnosticCannotBeRecovered)
{
  for (const auto response : {OCSD_RESP_ERR_CONT, OCSD_RESP_ERR_WAIT, OCSD_RESP_FATAL_INVALID_DATA}) {
    SCOPED_TRACE(static_cast<int>(response));
    EtmRecoveryFixture fixture;
    EtmRecoveryAdapter adapter(fixture, {fixture.source(EtmCore::CortexM4, 6U)});
    adapter.begin();
    adapter.marker(1U);
    ASSERT_EQ(adapter.decoder.completeOperation(OCSD_RESP_CONT), OCSD_RESP_CONT);
    adapter.begin();
    adapter.marker(10U);
    EXPECT_EQ(adapter.decoder.completeOperation(response), OCSD_RESP_FATAL_INVALID_DATA);
    adapter.decoder.finish(false);
    ASSERT_EQ(fixture.output.events().size(), 1U);
    EXPECT_EQ(fixture.output.events().front().index, 1U);
  }
}

TEST(CtraceUnitTests, testEtmRecoveryUnattributedStreamErrorsDiscardCurrentGenericOutput)
{
  for (const auto code : {OCSD_ERR_BAD_PACKET_SEQ, OCSD_ERR_INVALID_PCKT_HDR}) {
    for (const bool withUnknownChannel : {false, true}) {
      for (const bool endOfTrace : {false, true}) {
        SCOPED_TRACE(static_cast<unsigned>(code));
        SCOPED_TRACE(withUnknownChannel);
        SCOPED_TRACE(endOfTrace);
        EtmRecoveryFixture fixture;
        EtmRecoveryAdapter adapter(fixture, {fixture.source(EtmCore::CortexM4, 6U)},
            EtmOutputMode::Instructions, {EtmRecoveryFixture::route(6U), EtmRecoveryFixture::route(7U)});
        adapter.begin();
        adapter.marker(1U);
        ASSERT_EQ(adapter.decoder.completeOperation(OCSD_RESP_CONT), OCSD_RESP_CONT);
        adapter.begin();
        adapter.marker(10U);
        auto error = EtmRecoveryAdapter::error(code, 20U, 9U);
        if (!withUnknownChannel) {
          error.channel.reset();
        }
        adapter.errors.recordError(error);
        EXPECT_EQ(adapter.decoder.completeOperation(OCSD_RESP_CONT, endOfTrace), OCSD_RESP_FATAL_INVALID_DATA);
        adapter.decoder.finish(false);
        ASSERT_EQ(fixture.output.events().size(), 1U);
        EXPECT_EQ(fixture.output.events().front().index, 1U);
      }
    }
  }
}

TEST(CtraceUnitTests, testEtmRecoveryKnownItmErrorsRetainHealthyEtmGenericOutput)
{
  for (const auto code : {OCSD_ERR_BAD_PACKET_SEQ, OCSD_ERR_INVALID_PCKT_HDR}) {
    SCOPED_TRACE(static_cast<unsigned>(code));
    EtmRecoveryFixture fixture;
    // The formatted session supplies all configured routes, including its separately created ITM decoder.
    EtmRecoveryAdapter adapter(fixture, {fixture.source(EtmCore::CortexM4, 6U)},
        EtmOutputMode::Instructions, {EtmRecoveryFixture::route(6U), EtmRecoveryFixture::route(7U)});
    adapter.begin();
    adapter.marker(1U);
    ASSERT_EQ(adapter.decoder.completeOperation(OCSD_RESP_CONT), OCSD_RESP_CONT);
    adapter.begin();
    adapter.marker(10U);
    adapter.errors.recordError(EtmRecoveryAdapter::error(code, 20U, 7U));
    // The pump handles the ITM error; this adapter must retain the independent, confirmed ETM callbacks.
    EXPECT_EQ(adapter.decoder.completeOperation(OCSD_RESP_CONT), OCSD_RESP_CONT);
    adapter.decoder.finish(false);
    ASSERT_EQ(fixture.output.events().size(), 2U);
    EXPECT_EQ(fixture.output.events()[0].index, 1U);
    EXPECT_EQ(fixture.output.events()[1].index, 10U);
  }
}

TEST(CtraceUnitTests, testEtmRecoverySharedFatalSystemResponsePreservesItsClassAndDropsCurrentBatch)
{
  EtmRecoveryFixture fixture;
  EtmRecoveryAdapter adapter(fixture, {fixture.source(EtmCore::CortexM4, 6U),
                                       fixture.source(EtmCore::CortexM7, 7U)});
  adapter.begin();
  adapter.marker(1U);
  adapter.marker(2U, 7U);
  ASSERT_EQ(adapter.decoder.completeOperation(OCSD_RESP_CONT), OCSD_RESP_CONT);
  adapter.begin();
  adapter.marker(10U);
  adapter.marker(30U, 7U);
  adapter.errors.recordError(EtmRecoveryAdapter::error(OCSD_ERR_BAD_PACKET_SEQ, 20U));
  EXPECT_EQ(adapter.decoder.completeOperation(OCSD_RESP_FATAL_SYS_ERR), OCSD_RESP_FATAL_SYS_ERR);
  adapter.decoder.finish(false);
  ASSERT_EQ(fixture.output.events().size(), 2U);
  EXPECT_EQ(fixture.output.events()[0].index, 1U);
  EXPECT_EQ(fixture.output.events()[1].index, 2U);
}

TEST(CtraceUnitTests, testEtmRecoveryIncompleteEotCannotBeMaskedByAnotherSourcesRecoverableError)
{
  for (const auto core : {EtmCore::CortexM4, EtmCore::CortexM7}) {
    SCOPED_TRACE(static_cast<unsigned>(core));
    EtmRecoveryFixture fixture;
    EtmRecoveryAdapter adapter(fixture, {fixture.source(core, 6U, false),
                                         fixture.source(core, 7U, false)}, EtmOutputMode::Packets);
    adapter.begin();
    auto bytes = EtmRecoveryFixture::trace(core);
    bytes.push_back(0x95U);
    const auto raw = FormattedTraceTestSupport::memoryAlignedFrames({{6U, bytes}});
    std::uint32_t consumed = 0U;
    const auto input = adapter.tree.traceDataIn(OCSD_OP_DATA, 0U, static_cast<std::uint32_t>(raw.size()),
                                               raw.data(), &consumed);
    ASSERT_EQ(consumed, raw.size());
    ASSERT_EQ(adapter.decoder.completeOperation(input), OCSD_RESP_CONT);
    adapter.begin();
    adapter.errors.recordError(EtmRecoveryAdapter::error(OCSD_ERR_INVALID_PCKT_HDR, 100U, 7U));
    const auto eot = adapter.tree.traceDataIn(OCSD_OP_EOT, 0U, 0U, nullptr, nullptr);
    EXPECT_EQ(adapter.decoder.completeOperation(eot, true), OCSD_RESP_FATAL_INVALID_DATA);
    const auto errors = adapter.errors.decide(OCSD_RESP_FATAL_INVALID_DATA).errors;
    EXPECT_TRUE(std::any_of(errors.begin(), errors.end(), [](const auto& error) {
      return error.code == OCSD_ERR_DATA_DECODE_FATAL && error.channel == 6U;
    }));
    EXPECT_FALSE(adapter.decoder.isRecoverableError(
        EtmRecoveryAdapter::error(OCSD_ERR_INVALID_PCKT_HDR, 100U, 7U)));
    adapter.decoder.finish(false);
    const auto incomplete = fixture.rows(core == EtmCore::CortexM4 ? "INCOMPLETE_EOT." : "I_INCOMPLETE_EOT", 6U);
    ASSERT_EQ(incomplete.size(), 1U);
    EXPECT_EQ(incomplete.front()->packetBytes, (EtmRecoveryFixture::Bytes{0x95U}));
  }
}

TEST(CtraceUnitTests, testEtmRecoveryRejectsUnqualifiedSourcesAndDecoderInvariantErrors)
{
  EtmRecoveryFixture fixture;
  EtmTraceDecoder decoder({fixture.source(EtmCore::CortexM4, 6U),
                            fixture.source(EtmCore::CortexM7, 7U, false)},
                           EtmOutputMode::Instructions, fixture.output, fixture.diagnostics);
  auto error = EtmRecoveryAdapter::error(OCSD_ERR_INVALID_PCKT_HDR);
  EXPECT_TRUE(decoder.isRecoverableError(error));
  error.hasIndex = false;
  EXPECT_FALSE(decoder.isRecoverableError(error));
  error.hasIndex = true;
  error.channel.reset();
  EXPECT_FALSE(decoder.isRecoverableError(error));
  error.channel = 9U;
  EXPECT_FALSE(decoder.isRecoverableError(error));
  for (const std::uint8_t channel : {6U, 7U}) {
    error.channel = channel;
    for (const auto code : {OCSD_ERR_BAD_DECODE_PKT, OCSD_ERR_COMMIT_PKT_OVERRUN,
                            OCSD_ERR_RET_STACK_OVERFLOW, OCSD_ERR_I_RANGE_LIMIT_OVERRUN}) {
      error.code = code;
      EXPECT_FALSE(decoder.isRecoverableError(error));
    }
    error.code = OCSD_ERR_BAD_PACKET_SEQ;
    error.message = "Address missing in Q packet.";
    EXPECT_FALSE(decoder.isRecoverableError(error));
  }
}

TEST(CtraceUnitTests, testEtmRecoveryQualifiesSpeculationOnlyForFullM7Decoder)
{
  EtmRecoveryFixture fixture;
  for (const auto mode : {EtmOutputMode::Instructions, EtmOutputMode::Packets}) {
    auto source = fixture.source(EtmCore::CortexM7, 6U);
    auto enabled = source;
    enabled.route = EtmRecoveryFixture::route(7U);
    enabled.decoder.registers["TRCCONFIGR"] |= 0x1000U;
    EtmTraceDecoder decoder({std::move(source), std::move(enabled)}, mode, fixture.output, fixture.diagnostics);
    const bool full = mode == EtmOutputMode::Instructions;
    EXPECT_EQ(decoder.isRecoverableError(EtmRecoveryAdapter::error(OCSD_ERR_COMMIT_PKT_OVERRUN)), full);
    EXPECT_FALSE(decoder.isRecoverableError(EtmRecoveryAdapter::error(OCSD_ERR_RET_STACK_OVERFLOW)));
    EXPECT_EQ(decoder.isRecoverableError(EtmRecoveryAdapter::error(OCSD_ERR_RET_STACK_OVERFLOW, 20U, 7U)), full);
  }
}

TEST(CtraceUnitTests, testEtmRecoveryQualifiesRangeLimitOnlyForFullM7DecoderWithQDisabled)
{
  EtmRecoveryFixture fixture;
  const std::vector<std::optional<std::uint32_t>> controls{std::nullopt, 1U, 0x2001U, 0x4001U, 0x6001U};
  for (const auto mode : {EtmOutputMode::Instructions, EtmOutputMode::Packets}) {
    for (const auto& control : controls) {
      SCOPED_TRACE(static_cast<unsigned>(mode));
      SCOPED_TRACE(control.value_or(0U));
      auto source = fixture.source(EtmCore::CortexM7, 6U);
      if (control) {
        source.decoder.registers["TRCCONFIGR"] = *control;
      } else {
        source.decoder.registers.erase("TRCCONFIGR");
      }
      EtmTraceDecoder decoder({std::move(source)}, mode, fixture.output, fixture.diagnostics);
      EXPECT_EQ(decoder.isRecoverableError(EtmRecoveryAdapter::error(OCSD_ERR_I_RANGE_LIMIT_OVERRUN)),
                mode == EtmOutputMode::Instructions && control == 1U);
    }
  }
}

TEST(CtraceUnitTests, testEtmRecoveryRejectsGenericInstructionBeforeFreshContext)
{
  EtmRecoveryFixture fixture;
  const auto core = EtmCore::CortexM7;
  EtmRecoveryAdapter adapter(fixture, {fixture.source(core, 6U)});
  adapter.begin();
  ASSERT_EQ(adapter.decoder.completeOperation(adapter.data(EtmRecoveryFixture::trace(core))), OCSD_RESP_CONT);

  adapter.begin();
  adapter.decoder.resetRoute(6U, adapter.position);
  ASSERT_EQ(adapter.decoder.completeOperation(adapter.tree.resetDecoder(6U, adapter.position)), OCSD_RESP_CONT);
  adapter.begin();
  auto partialSync = EtmRecoveryFixture::async(core);
  EtmRecoveryFixture::append(partialSync, {0x01U, 0x01U, 0U});
  EtmRecoveryFixture::append(partialSync, EtmRecoveryFixture::address(core, 0x1800U, false));
  const auto response = adapter.data(partialSync);
  // The real stream has fresh A-Sync, Trace Info and address, but no context.
  // An unexpected generic callback must not bypass that independent synchronization gate.
  OcsdTraceElement range;
  range.init();
  range.elem_type = OCSD_GEN_TRC_ELEM_INSTR_RANGE;
  range.isa = ocsd_isa_thumb2;
  range.st_addr = 0x1800U;
  range.en_addr = 0x1802U;
  range.num_instr_range = 1U;
  range.last_instr_sz = 2U;
  range.last_instr_exec = 1U;
  EXPECT_EQ(adapter.decoder.element(adapter.position, 6U, range), OCSD_RESP_CONT);
  ASSERT_EQ(adapter.decoder.completeOperation(response), OCSD_RESP_CONT);

  adapter.begin();
  ASSERT_EQ(adapter.decoder.completeOperation(adapter.data(EtmRecoveryFixture::trace(core, 0x2000U))),
            OCSD_RESP_CONT);
  adapter.decoder.finish(true);
  EXPECT_EQ(fixture.pcs(), (std::vector<std::uint64_t>{0x1000U, 0x2000U}));
}
