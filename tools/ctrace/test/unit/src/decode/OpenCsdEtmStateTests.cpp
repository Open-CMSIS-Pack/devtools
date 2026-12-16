/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include <gtest/gtest.h>

#include "common/ocsd_dcd_tree.h"
#include "common/trc_gen_elem.h"
#include "interfaces/trc_gen_elem_in_i.h"
#include "interfaces/trc_pkt_raw_in_i.h"
#include "interfaces/trc_tgt_mem_access_i.h"
#include "opencsd/etmv3/trc_cmp_cfg_etmv3.h"
#include "opencsd/etmv3/trc_pkt_elem_etmv3.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

/** @brief Exercises ETMv3 cancellation and terminal state through the real dependency. */
class OpenCsdEtmStateDecoder final : public ITrcGenElemIn,
                                   public ITargetMemAccess,
                                   public IPktRawDataMon<EtmV3TrcPacket> {
public:
  struct Element {
    ocsd_generic_trace_elem value{};
    std::optional<ocsd_eot_pending_t> pending;
  };

  struct Packet {
    ocsd_etmv3_pkt value{};
    std::vector<std::uint8_t> bytes;
  };

  explicit OpenCsdEtmStateDecoder(bool packetsOnly = false)
    : m_tree(DecodeTree::CreateDecodeTree(OCSD_TRC_SRC_SINGLE, 0U), DecodeTree::DestroyDecodeTree)
  {
    require(m_tree != nullptr);
    m_tree->setGenTraceElemOutI(this);
    m_tree->setMemAccessI(this);
    ocsd_etmv3_cfg registers{};
    registers.arch_ver = ARCH_V7;
    registers.core_prof = profile_CortexM;
    registers.reg_idr = 0x4114f250U;
    registers.reg_ctrl = 0x810U;
    registers.reg_ccer = 0x18541800U;
    registers.reg_trc_id = 6U;
    const EtmV3Config config(&registers);
    const int flags = packetsOnly ? OCSD_CREATE_FLG_PACKET_PROC : OCSD_CREATE_FLG_FULL_DECODER;
    require(m_tree->createDecoder(OCSD_BUILTIN_DCD_ETMV3, flags, &config) == OCSD_OK);
    auto* element = m_tree->getDecoderElement(0U);
    require(element != nullptr);
    require(element->getDecoderMngr()->attachPktMonitor(element->getDecoderHandle(), this) == OCSD_OK);
  }

  /** @brief Copies the EOT extension before its callback-owned storage expires. */
  ocsd_datapath_resp_t TraceElemIn(ocsd_trc_index_t, std::uint8_t, const OcsdTraceElement& value) override
  {
    Element element;
    element.value = value;
    if (value.elem_type == OCSD_GEN_TRC_ELEM_EO_TRACE && value.extended_data) {
      require(value.ptr_extended_data != nullptr);
      const auto* pending = static_cast<const ocsd_eot_pending_t*>(value.ptr_extended_data);
      require(pending->struct_size == sizeof(*pending));
      element.pending = *pending;
    }
    element.value.ptr_extended_data = nullptr;
    m_elements.push_back(element);
    if (m_waitType && *m_waitType == value.elem_type) {
      m_waitType.reset();
      return OCSD_RESP_WAIT;
    }
    return OCSD_RESP_CONT;
  }

  void RawPacketDataMon(ocsd_datapath_op_t operation, ocsd_trc_index_t, const EtmV3TrcPacket* value,
                        const std::uint32_t size, const std::uint8_t* bytes) override
  {
    if (operation == OCSD_OP_DATA && value != nullptr) {
      Packet packet;
      packet.value = static_cast<const ocsd_etmv3_pkt&>(*value);
      if (size != 0U) {
        packet.bytes.assign(bytes, bytes + size);
      }
      m_packets.push_back(std::move(packet));
    }
  }

  /** @brief Supplies eight Thumb NOPs, without padding or live target access. */
  ocsd_err_t ReadTargetMemory(ocsd_vaddr_t address, std::uint8_t, ocsd_mem_space_acc_t,
                            std::uint32_t* size, std::uint8_t* output) override
  {
    if (address < 0x1000U || address >= 0x1010U) {
      *size = 0U;
    } else {
      *size = static_cast<std::uint32_t>(std::min<ocsd_vaddr_t>(*size, 0x1010U - address));
      for (std::uint32_t n = 0; n < *size; ++n) {
        output[n] = ((address + n) & 1U) == 0U ? 0x00U : 0xbfU;
      }
    }
    return OCSD_OK;
  }

  void InvalidateMemAccCache(std::uint8_t) override {}

  static std::vector<std::uint8_t> trace(std::initializer_list<std::uint8_t> suffix)
  {
    // A-Sync; I-Sync at Thumb 0x1000; caller-selected protocol suffix.
    std::vector<std::uint8_t> bytes{0U, 0U, 0U, 0U, 0U, 0x80U, 0x08U, 0x20U, 0x01U, 0x10U, 0U, 0U};
    bytes.insert(bytes.end(), suffix);
    return bytes;
  }

  void feed(const std::vector<std::uint8_t>& bytes, std::size_t chunkSize = 65536U)
  {
    std::size_t offset = 0U;
    while (offset < bytes.size()) {
      const auto size = static_cast<std::uint32_t>(std::min(chunkSize, bytes.size() - offset));
      std::uint32_t consumed = 0U;
      const auto response = m_tree->TraceDataIn(OCSD_OP_DATA, m_position, size, bytes.data() + offset, &consumed);
      require(consumed <= size && consumed != 0U);
      offset += consumed;
      m_position += consumed;
      drain(response);
    }
  }

  /** @brief Leaves a confirmed prefix queued behind a deliberately waiting consumer. */
  ocsd_datapath_resp_t feedUntilWait(const std::vector<std::uint8_t>& bytes)
  {
    std::uint32_t consumed = 0U;
    const auto response = m_tree->TraceDataIn(OCSD_OP_DATA, m_position,
        static_cast<std::uint32_t>(bytes.size()), bytes.data(), &consumed);
    require(consumed == bytes.size());
    m_position += consumed;
    return response;
  }

  void end()
  {
    drain(m_tree->TraceDataIn(OCSD_OP_EOT, m_position, 0U, nullptr, nullptr));
  }

  void reset()
  {
    drain(m_tree->TraceDataIn(OCSD_OP_RESET, 0U, 0U, nullptr, nullptr));
    m_position = 0U;
    m_elements.clear();
    m_packets.clear();
  }

  void waitOnceOn(ocsd_gen_trc_elem_t type) { m_waitType = type; }
  const std::vector<Packet>& packets() const { return m_packets; }

  std::vector<Element> elements(ocsd_gen_trc_elem_t type) const
  {
    std::vector<Element> result;
    for (const auto& element : m_elements) {
      if (element.value.elem_type == type) {
        result.push_back(element);
      }
    }
    return result;
  }

  std::vector<ocsd_vaddr_t> pcs() const
  {
    std::vector<ocsd_vaddr_t> result;
    for (const auto& element : m_elements) {
      if (element.value.elem_type == OCSD_GEN_TRC_ELEM_INSTR_RANGE) {
        result.push_back(element.value.st_addr);
      }
    }
    return result;
  }

private:
  static void require(bool condition)
  {
    if (!condition) {
      throw std::runtime_error("ETMv3 dependency state test setup or operation failed");
    }
  }

  void drain(ocsd_datapath_resp_t response)
  {
    for (unsigned n = 0U; OCSD_DATA_RESP_IS_WAIT(response) && n < 16U; ++n) {
      response = m_tree->TraceDataIn(OCSD_OP_FLUSH, m_position, 0U, nullptr, nullptr);
    }
    require(!OCSD_DATA_RESP_IS_FATAL(response) && !OCSD_DATA_RESP_IS_WAIT(response));
  }

  std::vector<Element> m_elements;
  std::vector<Packet> m_packets;
  std::optional<ocsd_gen_trc_elem_t> m_waitType;
  ocsd_trc_index_t m_position = 0U;
  std::unique_ptr<DecodeTree, decltype(&DecodeTree::DestroyDecodeTree)> m_tree;
};

TEST(CtraceUnitTests, testOpenCsdEtmv3CancellationIsIndependentOfAtomPacking)
{
  for (const auto chunk : {1U, 65536U}) {
    SCOPED_TRACE(chunk);
    for (const auto& bytes : {OpenCsdEtmStateDecoder::trace({0x88U, 0x95U, 0x49U, 0x3eU}),
                              OpenCsdEtmStateDecoder::trace({0x84U, 0x66U, 0x84U, 0x95U, 0x49U, 0x3eU})}) {
      OpenCsdEtmStateDecoder decoder;
      decoder.feed(bytes, chunk);
      decoder.end();
      EXPECT_EQ(decoder.pcs(), (std::vector<ocsd_vaddr_t>{0x1000U}));
      ASSERT_EQ(decoder.elements(OCSD_GEN_TRC_ELEM_EXCEPTION).size(), 1U);
      const auto terminal = decoder.elements(OCSD_GEN_TRC_ELEM_EO_TRACE);
      ASSERT_EQ(terminal.size(), 1U);
      EXPECT_FALSE(terminal.front().pending.has_value());
    }
  }
}

TEST(CtraceUnitTests, testOpenCsdEtmv3WithholdsOnlyTheUnresolvedTerminalRange)
{
  for (const auto chunk : {1U, 65536U}) {
    SCOPED_TRACE(chunk);
    OpenCsdEtmStateDecoder decoder;
    decoder.feed(OpenCsdEtmStateDecoder::trace({0x88U}), chunk);
    EXPECT_EQ(decoder.pcs(), (std::vector<ocsd_vaddr_t>{0x1000U}));
    decoder.end();
    EXPECT_EQ(decoder.pcs(), (std::vector<ocsd_vaddr_t>{0x1000U}));
    const auto terminal = decoder.elements(OCSD_GEN_TRC_ELEM_EO_TRACE);
    ASSERT_EQ(terminal.size(), 1U);
    ASSERT_TRUE(terminal.front().pending.has_value());
    EXPECT_EQ(terminal.front().pending->reason, OCSD_EOT_PENDING_ETMV3_CANCEL);
    EXPECT_EQ(terminal.front().pending->pending_ranges, 1U);
    EXPECT_EQ(terminal.front().pending->pending_exception_returns, 0U);
    EXPECT_EQ(terminal.front().value.unsync_eot_info, UNSYNC_EOT);
  }
}

TEST(CtraceUnitTests, testOpenCsdEtmv3LookaheadConfirmsTerminalRange)
{
  OpenCsdEtmStateDecoder decoder;
  decoder.feed(OpenCsdEtmStateDecoder::trace({0x88U, 0x66U}));
  decoder.end();
  EXPECT_EQ(decoder.pcs(), (std::vector<ocsd_vaddr_t>{0x1000U, 0x1002U}));
  const auto terminal = decoder.elements(OCSD_GEN_TRC_ELEM_EO_TRACE);
  ASSERT_EQ(terminal.size(), 1U);
  EXPECT_FALSE(terminal.front().pending.has_value());
}

TEST(CtraceUnitTests, testOpenCsdEtmv3WithholdsPendingExceptionReturnAtEot)
{
  OpenCsdEtmStateDecoder decoder;
  decoder.feed(OpenCsdEtmStateDecoder::trace({0x84U, 0x76U}));
  decoder.end();
  EXPECT_EQ(decoder.pcs(), (std::vector<ocsd_vaddr_t>{0x1000U}));
  EXPECT_TRUE(decoder.elements(OCSD_GEN_TRC_ELEM_EXCEPTION_RET).empty());
  const auto terminal = decoder.elements(OCSD_GEN_TRC_ELEM_EO_TRACE);
  ASSERT_EQ(terminal.size(), 1U);
  ASSERT_TRUE(terminal.front().pending.has_value());
  EXPECT_EQ(terminal.front().pending->pending_ranges, 0U);
  EXPECT_EQ(terminal.front().pending->pending_exception_returns, 1U);
}

TEST(CtraceUnitTests, testOpenCsdEtmv3ResolvesAndCancelsPendingExceptionReturn)
{
  for (const bool cancel : {false, true}) {
    SCOPED_TRACE(cancel);
    OpenCsdEtmStateDecoder decoder;
    auto bytes = OpenCsdEtmStateDecoder::trace({0x84U, 0x76U});
    const auto tail = cancel ? std::vector<std::uint8_t>{0x95U, 0x49U, 0x3eU}
                             : std::vector<std::uint8_t>{0x66U};
    bytes.insert(bytes.end(), tail.begin(), tail.end());
    decoder.feed(bytes);
    decoder.end();
    EXPECT_EQ(decoder.elements(OCSD_GEN_TRC_ELEM_EXCEPTION_RET).size(), cancel ? 0U : 1U);
    const auto terminal = decoder.elements(OCSD_GEN_TRC_ELEM_EO_TRACE);
    ASSERT_EQ(terminal.size(), 1U);
    EXPECT_FALSE(terminal.front().pending.has_value());
  }
}

TEST(CtraceUnitTests, testOpenCsdEtmv3EotRetainsConfirmedQueueBehindWaitingConsumer)
{
  OpenCsdEtmStateDecoder decoder;
  decoder.waitOnceOn(OCSD_GEN_TRC_ELEM_INSTR_RANGE);
  const auto response = decoder.feedUntilWait(OpenCsdEtmStateDecoder::trace({0x8cU}));
  EXPECT_TRUE(OCSD_DATA_RESP_IS_WAIT(response));
  EXPECT_EQ(decoder.pcs(), (std::vector<ocsd_vaddr_t>{0x1000U}));
  decoder.end();
  EXPECT_EQ(decoder.pcs(), (std::vector<ocsd_vaddr_t>{0x1000U, 0x1002U}));
  const auto terminal = decoder.elements(OCSD_GEN_TRC_ELEM_EO_TRACE);
  ASSERT_EQ(terminal.size(), 1U);
  ASSERT_TRUE(terminal.front().pending.has_value());
  EXPECT_EQ(terminal.front().pending->pending_ranges, 1U);
}

TEST(CtraceUnitTests, testOpenCsdEtmv3EotExtensionSurvivesWaitingCallback)
{
  OpenCsdEtmStateDecoder decoder;
  decoder.feed(OpenCsdEtmStateDecoder::trace({0x88U}));
  decoder.waitOnceOn(OCSD_GEN_TRC_ELEM_EO_TRACE);
  decoder.end();
  const auto terminal = decoder.elements(OCSD_GEN_TRC_ELEM_EO_TRACE);
  ASSERT_EQ(terminal.size(), 1U);
  ASSERT_TRUE(terminal.front().pending.has_value());
  EXPECT_EQ(terminal.front().pending->pending_ranges, 1U);
}

TEST(CtraceUnitTests, testOpenCsdEtmv3IncompleteBranchRetainsBytesWithoutStaleFieldsOrConfirmation)
{
  for (const auto chunk : {1U, 65536U}) {
    SCOPED_TRACE(chunk);
    OpenCsdEtmStateDecoder decoder;
    decoder.feed(OpenCsdEtmStateDecoder::trace({0x88U, 0x95U}), chunk);
    decoder.end();
    EXPECT_EQ(decoder.pcs(), (std::vector<ocsd_vaddr_t>{0x1000U}));
    ASSERT_FALSE(decoder.packets().empty());
    const auto& packet = decoder.packets().back();
    EXPECT_EQ(packet.value.type, ETM3_PKT_INCOMPLETE_EOT);
    EXPECT_EQ(packet.value.err_type, ETM3_PKT_BRANCH_ADDRESS);
    EXPECT_EQ(packet.bytes, (std::vector<std::uint8_t>{0x95U}));
    EXPECT_EQ(packet.value.addr.valid_bits, 0U);
    EXPECT_EQ(packet.value.addr.val, 0U);
    EXPECT_EQ(packet.value.exception.bits.present, 0U);
    const auto terminal = decoder.elements(OCSD_GEN_TRC_ELEM_EO_TRACE);
    ASSERT_EQ(terminal.size(), 1U);
    ASSERT_TRUE(terminal.front().pending.has_value());
    EXPECT_EQ(terminal.front().pending->pending_ranges, 1U);
  }
}

TEST(CtraceUnitTests, testOpenCsdEtmv3IncompleteIsyncCannotReusePreviousAddress)
{
  OpenCsdEtmStateDecoder decoder;
  decoder.feed(OpenCsdEtmStateDecoder::trace({0x08U, 0x20U}));
  decoder.end();
  ASSERT_FALSE(decoder.packets().empty());
  const auto& packet = decoder.packets().back();
  EXPECT_EQ(packet.value.type, ETM3_PKT_INCOMPLETE_EOT);
  EXPECT_EQ(packet.value.err_type, ETM3_PKT_I_SYNC);
  EXPECT_EQ(packet.bytes, (std::vector<std::uint8_t>{0x08U, 0x20U}));
  EXPECT_EQ(packet.value.addr.valid_bits, 0U);
  EXPECT_TRUE(decoder.pcs().empty());
}

TEST(CtraceUnitTests, testOpenCsdEtmv3UnsynchronizedTerminalBytesRemainUnsynchronized)
{
  OpenCsdEtmStateDecoder decoder(true);
  decoder.feed({0U, 0U, 0U});
  decoder.end();
  ASSERT_EQ(decoder.packets().size(), 1U);
  EXPECT_EQ(decoder.packets().front().value.type, ETM3_PKT_NOTSYNC);
  EXPECT_EQ(decoder.packets().front().bytes, (std::vector<std::uint8_t>{0U, 0U, 0U}));
}

TEST(CtraceUnitTests, testOpenCsdEtmv3PacketModeKeepsCompleteTerminalPHeader)
{
  OpenCsdEtmStateDecoder decoder(true);
  decoder.feed(OpenCsdEtmStateDecoder::trace({0x88U}));
  decoder.end();
  ASSERT_FALSE(decoder.packets().empty());
  EXPECT_EQ(decoder.packets().back().value.type, ETM3_PKT_P_HDR);
  EXPECT_EQ(decoder.packets().back().bytes, (std::vector<std::uint8_t>{0x88U}));
  EXPECT_TRUE(decoder.elements(OCSD_GEN_TRC_ELEM_EO_TRACE).empty());
}

TEST(CtraceUnitTests, testOpenCsdEtmv3ResetDoesNotLeakUnresolvedEotState)
{
  OpenCsdEtmStateDecoder decoder;
  decoder.feed(OpenCsdEtmStateDecoder::trace({0x88U}));
  decoder.end();
  decoder.reset();
  decoder.feed(OpenCsdEtmStateDecoder::trace({0x84U, 0x66U}));
  decoder.end();
  EXPECT_EQ(decoder.pcs(), (std::vector<ocsd_vaddr_t>{0x1000U}));
  const auto terminal = decoder.elements(OCSD_GEN_TRC_ELEM_EO_TRACE);
  ASSERT_EQ(terminal.size(), 1U);
  EXPECT_FALSE(terminal.front().pending.has_value());
}
