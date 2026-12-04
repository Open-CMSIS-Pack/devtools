/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include <gtest/gtest.h>

#include "opencsd/etmv3/trc_cmp_cfg_etmv3.h"
#include "opencsd/etmv3/trc_pkt_elem_etmv3.h"
#include "opencsd/etmv3/trc_pkt_proc_etmv3.h"
#include "opencsd/etmv4/trc_pkt_proc_etmv4i.h"

#include <cstdint>
#include <stdexcept>
#include <utility>
#include <vector>

/** @brief Observes bad packets before the processor stops at their exact consumed-byte boundary. */
template <class Processor, class Packet, class Config>
class OpenCsdPacketStopProbe final : public IPktRawDataMon<Packet>, public IPktDataIn<Packet> {
public:
  explicit OpenCsdPacketStopProbe(const Config& config, bool halt = true, bool noForward = false)
  {
    const auto flags = (halt ? OCSD_OPFLG_PKTPROC_ERR_BAD_PKTS : 0U) |
                       (noForward ? OCSD_OPFLG_PKTPROC_NOFWD_BAD_PKTS : 0U);
    require(m_processor.setComponentOpMode(flags) == OCSD_OK);
    require(m_processor.setProtocolConfig(&config) == OCSD_OK);
    require(m_processor.getRawPacketMonAttachPt()->attach(this) == OCSD_OK);
    require(m_processor.getPacketOutAttachPt()->attach(this) == OCSD_OK);
  }

  std::pair<ocsd_datapath_resp_t, std::uint32_t> feed(const std::vector<std::uint8_t>& bytes,
                                                   ocsd_trc_index_t index = 0U)
  {
    std::uint32_t consumed = 0U;
    const auto response = m_processor.TraceDataIn(OCSD_OP_DATA, index,
        static_cast<std::uint32_t>(bytes.size()), bytes.data(), &consumed);
    return {response, consumed};
  }

  void reset()
  {
    require(m_processor.TraceDataIn(OCSD_OP_RESET, 0U, 0U, nullptr, nullptr) == OCSD_RESP_CONT);
    packets.clear();
    packetBytes.clear();
    forwardedPackets.clear();
    sinkResponse = OCSD_RESP_CONT;
  }

  ocsd_datapath_resp_t end()
  {
    return m_processor.TraceDataIn(OCSD_OP_EOT, 0U, 0U, nullptr, nullptr);
  }

  void RawPacketDataMon(ocsd_datapath_op_t operation, ocsd_trc_index_t, const Packet* packet,
                        std::uint32_t size, const std::uint8_t* bytes) override
  {
    if (operation == OCSD_OP_DATA) {
      packets.push_back(*packet);
      packetBytes.emplace_back(bytes, bytes + size);
    }
  }

  ocsd_datapath_resp_t PacketDataIn(ocsd_datapath_op_t operation, ocsd_trc_index_t,
                                  const Packet* packet) override
  {
    if (operation == OCSD_OP_DATA) {
      require(!packets.empty()); // The monitor must run before the downstream packet consumer.
      forwardedPackets.push_back(*packet);
      return sinkResponse;
    }
    return OCSD_RESP_CONT;
  }

  ocsd_datapath_resp_t sinkResponse = OCSD_RESP_CONT;
  std::vector<Packet> packets;
  std::vector<std::vector<std::uint8_t>> packetBytes;
  std::vector<Packet> forwardedPackets;

private:
  static void require(bool condition)
  {
    if (!condition) {
      throw std::runtime_error("OpenCSD packet-stop test setup or callback ordering failed");
    }
  }

  Processor m_processor;
};

class OpenCsdPacketStopCases {
public:
  using V3 = OpenCsdPacketStopProbe<TrcPktProcEtmV3, EtmV3TrcPacket, EtmV3Config>;
  using V4 = OpenCsdPacketStopProbe<TrcPktProcEtmV4I, EtmV4ITrcPacket, EtmV4Config>;

  static EtmV3Config v3Config()
  {
    ocsd_etmv3_cfg config{};
    config.arch_ver = ARCH_V7;
    config.core_prof = profile_CortexM;
    config.reg_idr = 0x4114f250U;
    config.reg_ctrl = 0x810U;
    config.reg_ccer = 0x18541800U;
    config.reg_trc_id = 6U;
    return EtmV3Config(&config);
  }

  static EtmV4Config v4Config()
  {
    ocsd_etmv4_cfg config{};
    config.arch_ver = ARCH_V7;
    config.core_prof = profile_CortexM;
    config.reg_idr0 = 0x080006e1U;
    config.reg_idr1 = 0x4100f401U;
    config.reg_idr2 = 4U;
    config.reg_idr8 = 1U;
    config.reg_configr = 1U;
    config.reg_traceidr = 0x12U;
    return EtmV4Config(&config);
  }

  static std::vector<std::uint8_t> sync(bool v4)
  {
    std::vector<std::uint8_t> bytes(v4 ? 11U : 5U, 0U);
    bytes.push_back(0x80U);
    return bytes;
  }

  template <class Probe>
  static void stopsBeforeFollowingSync(Probe& probe, bool v4, const std::vector<std::uint8_t>& bad,
                                      ocsd_datapath_resp_t downstream = OCSD_RESP_CONT)
  {
    const auto prefix = sync(v4);
    ASSERT_EQ(probe.feed(prefix).second, prefix.size());
    probe.packets.clear();
    probe.packetBytes.clear();
    probe.sinkResponse = downstream;
    auto bytes = bad;
    bytes.insert(bytes.end(), prefix.begin(), prefix.end());
    const auto result = probe.feed(bytes, prefix.size());
    EXPECT_EQ(result.first, OCSD_DATA_RESP_IS_CONT(downstream) ? OCSD_RESP_FATAL_INVALID_DATA : downstream);
    EXPECT_EQ(result.second, bad.size());
    ASSERT_EQ(probe.packetBytes.size(), 1U);
    EXPECT_EQ(probe.packetBytes.front(), bad);

    // Reset and feed precisely the unconsumed suffix: no leading sync bytes may have been lost.
    probe.reset();
    const std::vector<std::uint8_t> remaining(bytes.begin() + result.second, bytes.end());
    const auto recovered = probe.feed(remaining, prefix.size() + result.second);
    EXPECT_EQ(recovered.first, OCSD_RESP_CONT);
    EXPECT_EQ(recovered.second, prefix.size());
    ASSERT_EQ(probe.packetBytes.size(), 1U);
    EXPECT_EQ(probe.packetBytes.front(), prefix);
  }
};

TEST(CtraceUnitTests, testOpenCsdEtmv3StopFlagPreservesImmediateRecoverySync)
{
  OpenCsdPacketStopCases::V3 probe(OpenCsdPacketStopCases::v3Config());
  OpenCsdPacketStopCases::stopsBeforeFollowingSync(probe, false, {0x34U});
}

TEST(CtraceUnitTests, testOpenCsdEtmv3StopFlagIncludesMalformedBranch)
{
  OpenCsdPacketStopCases::V3 probe(OpenCsdPacketStopCases::v3Config());
  // A five-byte branch with an unknown ISA encoding must stop before the next packet.
  OpenCsdPacketStopCases::stopsBeforeFollowingSync(probe, false, {0x81U, 0x80U, 0x80U, 0x80U, 0U});
}

TEST(CtraceUnitTests, testOpenCsdEtmv4StopFlagPreservesImmediateRecoverySync)
{
  for (const auto& bad : {std::vector<std::uint8_t>{0x08U}, std::vector<std::uint8_t>{0U, 1U}}) {
    OpenCsdPacketStopCases::V4 probe(OpenCsdPacketStopCases::v4Config());
    OpenCsdPacketStopCases::stopsBeforeFollowingSync(probe, true, bad);
  }
}

TEST(CtraceUnitTests, testOpenCsdEtmStopFlagPreservesDownstreamWaitAndFatalResponses)
{
  for (const auto response : {OCSD_RESP_WARN_CONT, OCSD_RESP_ERR_CONT, OCSD_RESP_WAIT,
                             OCSD_RESP_WARN_WAIT, OCSD_RESP_ERR_WAIT, OCSD_RESP_FATAL_NOT_INIT,
                             OCSD_RESP_FATAL_INVALID_DATA, OCSD_RESP_FATAL_SYS_ERR}) {
    SCOPED_TRACE(response);
    OpenCsdPacketStopCases::V3 v3(OpenCsdPacketStopCases::v3Config());
    OpenCsdPacketStopCases::stopsBeforeFollowingSync(v3, false, {0x34U}, response);
    OpenCsdPacketStopCases::V4 v4(OpenCsdPacketStopCases::v4Config());
    OpenCsdPacketStopCases::stopsBeforeFollowingSync(v4, true, {0x08U}, response);
  }
}

TEST(CtraceUnitTests, testOpenCsdEtmDefaultPacketPolicyStillContinuesAfterBadPacket)
{
  const auto sync3 = OpenCsdPacketStopCases::sync(false);
  const auto sync4 = OpenCsdPacketStopCases::sync(true);
  OpenCsdPacketStopCases::V3 v3(OpenCsdPacketStopCases::v3Config(), false);
  OpenCsdPacketStopCases::V4 v4(OpenCsdPacketStopCases::v4Config(), false);
  ASSERT_EQ(v3.feed(sync3).first, OCSD_RESP_CONT);
  ASSERT_EQ(v4.feed(sync4).first, OCSD_RESP_CONT);
  auto bytes3 = std::vector<std::uint8_t>{0x34U};
  bytes3.insert(bytes3.end(), sync3.begin(), sync3.end());
  auto bytes4 = std::vector<std::uint8_t>{0x08U};
  bytes4.insert(bytes4.end(), sync4.begin(), sync4.end());
  EXPECT_EQ(v3.feed(bytes3), (std::make_pair(OCSD_RESP_CONT, static_cast<std::uint32_t>(bytes3.size()))));
  EXPECT_EQ(v4.feed(bytes4), (std::make_pair(OCSD_RESP_CONT, static_cast<std::uint32_t>(bytes4.size()))));
}

TEST(CtraceUnitTests, testOpenCsdEtmv3MalformedBranchPreservesErrorTypeAndRawBytes)
{
  const auto sync = OpenCsdPacketStopCases::sync(false);
  const std::vector<std::uint8_t> malformed{0x81U, 0x80U, 0x80U, 0x80U, 0U};
  for (const bool halt : {false, true}) {
    SCOPED_TRACE(halt);
    OpenCsdPacketStopCases::V3 probe(OpenCsdPacketStopCases::v3Config(), halt);
    ASSERT_EQ(probe.feed(sync).first, OCSD_RESP_CONT);
    auto bytes = malformed;
    bytes.insert(bytes.end(), sync.begin(), sync.end());
    const auto result = probe.feed(bytes, sync.size());
    EXPECT_EQ(result.first, halt ? OCSD_RESP_FATAL_INVALID_DATA : OCSD_RESP_CONT);
    EXPECT_EQ(result.second, halt ? malformed.size() : bytes.size());
    ASSERT_EQ(probe.packets.size(), halt ? 2U : 3U);
    EXPECT_EQ(probe.packets[1].getType(), ETM3_PKT_BAD_SEQUENCE);
    EXPECT_EQ(static_cast<const ocsd_etmv3_pkt&>(probe.packets[1]).err_type, ETM3_PKT_BRANCH_ADDRESS);
    EXPECT_EQ(probe.packetBytes[1], malformed);
    // Without NOFWD, the default forwarding policy remains enabled for error-status packets.
    ASSERT_EQ(probe.forwardedPackets.size(), probe.packets.size());
    EXPECT_EQ(probe.forwardedPackets[1].getType(), ETM3_PKT_BAD_SEQUENCE);
  }
}

TEST(CtraceUnitTests, testOpenCsdEtmv3NoForwardKeepsMalformedAndTraceModePacketsOnMonitorOnly)
{
  const std::vector<std::vector<std::uint8_t>> malformed{
    {0x81U, 0x80U, 0x80U, 0x80U, 0U}, {0x02U}, {0x50U}, {0x34U}};
  const std::vector<ocsd_etmv3_pkt_type> statuses{
    ETM3_PKT_BAD_SEQUENCE, ETM3_PKT_BAD_TRACEMODE, ETM3_PKT_BAD_TRACEMODE, ETM3_PKT_RESERVED};
  const auto sync = OpenCsdPacketStopCases::sync(false);
  for (std::size_t i = 0U; i < malformed.size(); ++i) {
    for (const bool halt : {false, true}) {
      SCOPED_TRACE(i);
      SCOPED_TRACE(halt);
      OpenCsdPacketStopCases::V3 probe(OpenCsdPacketStopCases::v3Config(), halt, true);
      ASSERT_EQ(probe.feed(sync).first, OCSD_RESP_CONT);
      auto bytes = malformed[i];
      bytes.insert(bytes.end(), sync.begin(), sync.end());
      const auto result = probe.feed(bytes, sync.size());
      EXPECT_EQ(result.first, halt ? OCSD_RESP_FATAL_INVALID_DATA : OCSD_RESP_CONT);
      EXPECT_EQ(result.second, halt ? malformed[i].size() : bytes.size());
      ASSERT_EQ(probe.packets.size(), halt ? 2U : 3U);
      EXPECT_EQ(probe.packets[1].getType(), statuses[i]);
      EXPECT_EQ(probe.packetBytes[1], malformed[i]);
      ASSERT_EQ(probe.forwardedPackets.size(), halt ? 1U : 2U);
      for (const auto& packet : probe.forwardedPackets) {
        EXPECT_EQ(packet.getType(), ETM3_PKT_A_SYNC);
      }
    }
  }
}

TEST(CtraceUnitTests, testOpenCsdEtmv4UnsynchronizedTailRemainsNotSyncAtEot)
{
  OpenCsdPacketStopCases::V4 probe(OpenCsdPacketStopCases::v4Config());
  ASSERT_EQ(probe.feed(OpenCsdPacketStopCases::sync(true)).first, OCSD_RESP_CONT);
  probe.reset();
  // An unfinished A-Sync search after recovery must not become an incomplete protocol packet.
  const std::vector<std::uint8_t> tail{0U, 0U, 0U};
  ASSERT_EQ(probe.feed(tail).first, OCSD_RESP_CONT);
  EXPECT_EQ(probe.end(), OCSD_RESP_CONT);
  ASSERT_EQ(probe.packets.size(), 1U);
  EXPECT_EQ(probe.packetBytes.front(), tail);
  EXPECT_EQ(probe.packets.front().getType(), ETM4_PKT_I_NOTSYNC);
  EXPECT_EQ(probe.packets.front().pkt_valid.val, 0U);
  EXPECT_EQ(probe.packets.front().v_addr.valid_bits, 0U);
  EXPECT_EQ(probe.packets.front().context.updated, 0U);
  EXPECT_EQ(probe.packets.front().err_type, ETM4_PKT_I_NO_ERR_TYPE);
}

TEST(CtraceUnitTests, testOpenCsdEtmv4SynchronizedTailStillReportsIncompletePacket)
{
  OpenCsdPacketStopCases::V4 probe(OpenCsdPacketStopCases::v4Config());
  ASSERT_EQ(probe.feed(OpenCsdPacketStopCases::sync(true)).first, OCSD_RESP_CONT);
  probe.packets.clear();
  probe.packetBytes.clear();
  ASSERT_EQ(probe.feed({0x9bU, 0U}).first, OCSD_RESP_CONT);
  EXPECT_EQ(probe.end(), OCSD_RESP_CONT);
  ASSERT_EQ(probe.packets.size(), 1U);
  EXPECT_EQ(probe.packets.front().getType(), ETM4_PKT_I_INCOMPLETE_EOT);
  EXPECT_EQ(probe.packetBytes.front(), (std::vector<std::uint8_t>{0x9bU, 0U}));
}
