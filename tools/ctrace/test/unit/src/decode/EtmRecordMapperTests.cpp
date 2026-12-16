/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "EtmRecordMapper.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>

class EtmRecordMapperTest : public ::testing::Test {
protected:
  static std::optional<std::string> field(const EtmTraceEvent& event, const std::string& key)
  {
    const auto found = std::find_if(event.fields.begin(), event.fields.end(), [&key](const auto& field) {
      return field.first == key;
    });
    return found == event.fields.end() ? std::nullopt : std::make_optional(found->second);
  }

  static EtmTraceEvent packet(const ocsd_etmv3_pkt& value)
  {
    return EtmRecordMapper::packet(EtmCore::CortexM4, value, 0U, nullptr);
  }

  static EtmTraceEvent packet(const ocsd_etmv4_i_pkt& value)
  {
    return EtmRecordMapper::packet(EtmCore::CortexM7, value, 0U, nullptr);
  }

  static EtmTraceEvent exception(EtmCore core, std::uint32_t number)
  {
    ocsd_generic_trace_elem value{};
    value.elem_type = OCSD_GEN_TRC_ELEM_EXCEPTION;
    value.exception_number = number;
    return EtmRecordMapper::element(core, value);
  }

  static void expectNoInstructionPayload(const EtmTraceEvent& event)
  {
    EXPECT_FALSE(event.pc);
    EXPECT_FALSE(event.address);
    EXPECT_FALSE(event.exception);
    EXPECT_FALSE(event.value);
    EXPECT_FALSE(event.opcode);
    EXPECT_EQ(event.opcodeBytes, 0U);
    EXPECT_FALSE(field(event, "element.num_instr_range"));
  }
};

TEST_F(EtmRecordMapperTest, RawRecordsOwnEveryByteAndRejectMissingStorage)
{
  std::array<std::uint8_t, 4U> bytes{0x08U, 0x20U, 0xffU, 0U};
  ocsd_etmv3_pkt value{};
  value.type = ETM3_PKT_I_SYNC;
  const auto event = EtmRecordMapper::packet(EtmCore::CortexM4, value, bytes.size(), bytes.data());
  bytes.fill(0U);
  EXPECT_EQ(event.packetSize, 4U);
  EXPECT_EQ(event.packetBytes, (std::vector<std::uint8_t>{0x08U, 0x20U, 0xffU, 0U}));
  EXPECT_THROW(EtmRecordMapper::packet(EtmCore::CortexM4, value, 1U, nullptr), std::invalid_argument);
  EXPECT_TRUE(packet(value).packetBytes.empty());
}

TEST_F(EtmRecordMapperTest, AppendixNamesKeepFormatVariantsDistinct)
{
  const std::pair<ocsd_etmv4_i_pkt_type, const char*> names[]{
    {ETM4_PKT_I_TRACE_INFO, "I_TRACE_INFO"}, {ETM4_PKT_I_TRACE_ON, "I_TRACE_ON"},
    {ETM4_PKT_I_TIMESTAMP, "I_TIMESTAMP"}, {ETM4_PKT_I_IGNORE, "I_IGNORE"},
    {ETM4_PKT_I_DISCARD, "I_DISCARD"}, {ETM4_PKT_I_OVERFLOW, "I_OVERFLOW"},
    {ETM4_PKT_I_EXCEPT, "I_EXCEPT"}, {ETM4_PKT_I_EXCEPT_RTN, "I_EXCEPT_RTN"},
    {ETM4_PKT_I_CCNT_F1, "I_CCNT_F1"}, {ETM4_PKT_I_CCNT_F2, "I_CCNT_F2"}, {ETM4_PKT_I_CCNT_F3, "I_CCNT_F3"},
    {ETM4_PKT_I_COMMIT, "I_COMMIT"}, {ETM4_PKT_I_MISPREDICT, "I_MISPREDICT"},
    {ETM4_PKT_I_CANCEL_F1, "I_CANCEL_F1"}, {ETM4_PKT_I_CANCEL_F1_MISPRED, "I_CANCEL_F1_MISPRED"},
    {ETM4_PKT_I_CANCEL_F2, "I_CANCEL_F2"}, {ETM4_PKT_I_CANCEL_F3, "I_CANCEL_F3"},
    {ETM4_PKT_I_COND_I_F1, "I_COND_I_F1"}, {ETM4_PKT_I_COND_I_F2, "I_COND_I_F2"},
    {ETM4_PKT_I_COND_I_F3, "I_COND_I_F3"}, {ETM4_PKT_I_COND_FLUSH, "I_COND_FLUSH"},
    {ETM4_PKT_I_COND_RES_F1, "I_COND_RES_F1"}, {ETM4_PKT_I_COND_RES_F2, "I_COND_RES_F2"},
    {ETM4_PKT_I_COND_RES_F3, "I_COND_RES_F3"}, {ETM4_PKT_I_COND_RES_F4, "I_COND_RES_F4"},
    {ETM4_PKT_I_EVENT, "I_EVENT"}, {ETM4_PKT_I_CTXT, "I_CTXT"},
    {ETM4_PKT_I_ADDR_CTXT_L_32IS0, "I_ADDR_CTXT_L_32IS0"}, {ETM4_PKT_I_ADDR_CTXT_L_32IS1, "I_ADDR_CTXT_L_32IS1"},
    {ETM4_PKT_I_ADDR_CTXT_L_64IS0, "I_ADDR_CTXT_L_64IS0"}, {ETM4_PKT_I_ADDR_CTXT_L_64IS1, "I_ADDR_CTXT_L_64IS1"},
    {ETM4_PKT_I_ADDR_MATCH, "I_ADDR_MATCH"}, {ETM4_PKT_I_ADDR_S_IS0, "I_ADDR_S_IS0"},
    {ETM4_PKT_I_ADDR_S_IS1, "I_ADDR_S_IS1"}, {ETM4_PKT_I_ADDR_L_32IS0, "I_ADDR_L_32IS0"},
    {ETM4_PKT_I_ADDR_L_32IS1, "I_ADDR_L_32IS1"}, {ETM4_PKT_I_ADDR_L_64IS0, "I_ADDR_L_64IS0"},
    {ETM4_PKT_I_ADDR_L_64IS1, "I_ADDR_L_64IS1"}, {ETM4_PKT_I_Q, "I_Q"},
    {ETM4_PKT_I_ATOM_F1, "I_ATOM_F1"}, {ETM4_PKT_I_ATOM_F2, "I_ATOM_F2"}, {ETM4_PKT_I_ATOM_F3, "I_ATOM_F3"},
    {ETM4_PKT_I_ATOM_F4, "I_ATOM_F4"}, {ETM4_PKT_I_ATOM_F5, "I_ATOM_F5"}, {ETM4_PKT_I_ATOM_F6, "I_ATOM_F6"},
    {ETM4_PKT_I_TS_MARKER, "I_TS_MARKER"}, {ETM4_PKT_I_FUNC_RET, "I_FUNC_RET"},
    {ETM4_PKT_I_NUM_DS_MKR, "I_NUM_DS_MKR"}, {ETM4_PKT_I_UNNUM_DS_MKR, "I_UNNUM_DS_MKR"},
    {ETM4_PKT_I_ASYNC, "I_ASYNC"},
  };
  for (const auto& entry : names) {
    ocsd_etmv4_i_pkt value{};
    value.type = entry.first;
    EXPECT_EQ(packet(value).packet, entry.second);
  }
  const std::pair<ocsd_etmv3_pkt_type, const char*> names3[]{
    {ETM3_PKT_A_SYNC, "A_SYNC"}, {ETM3_PKT_BRANCH_ADDRESS, "BRANCH_ADDRESS"},
    {ETM3_PKT_I_SYNC, "I_SYNC"}, {ETM3_PKT_I_SYNC_CYCLE, "I_SYNC_CYCLE"},
    {ETM3_PKT_P_HDR, "P_HDR"}, {ETM3_PKT_CYCLE_COUNT, "CYCLE_COUNT"},
    {ETM3_PKT_TRIGGER, "TRIGGER"}, {ETM3_PKT_CONTEXT_ID, "CONTEXT_ID"},
    {ETM3_PKT_VMID, "VMID"}, {ETM3_PKT_EXCEPTION_EXIT, "EXCEPTION_EXIT"},
    {ETM3_PKT_TIMESTAMP, "TIMESTAMP"}, {ETM3_PKT_IGNORE, "IGNORE"},
    {ETM3_PKT_STORE_FAIL, "STORE_FAIL"}, {ETM3_PKT_OOO_DATA, "OOO_DATA"},
    {ETM3_PKT_OOO_ADDR_PLC, "OOO_ADDR_PLC"}, {ETM3_PKT_NORM_DATA, "NORM_DATA"},
    {ETM3_PKT_DATA_SUPPRESSED, "DATA_SUPPRESSED"}, {ETM3_PKT_VAL_NOT_TRACED, "VAL_NOT_TRACED"},
    {ETM3_PKT_EXCEPTION_ENTRY, "EXCEPTION_ENTRY"},
  };
  for (const auto& entry : names3) {
    ocsd_etmv3_pkt value{};
    value.type = entry.first;
    EXPECT_EQ(packet(value).packet, entry.second);
  }
}

TEST_F(EtmRecordMapperTest, ParserStatusesNeverCopyStaleSemanticPayload)
{
  for (const auto type : {ETM3_PKT_NOTSYNC, ETM3_PKT_INCOMPLETE_EOT, ETM3_PKT_BAD_SEQUENCE,
                          ETM3_PKT_BAD_TRACEMODE, ETM3_PKT_RESERVED}) {
    ocsd_etmv3_pkt value{};
    value.type = type;
    value.err_type = ETM3_PKT_BRANCH_ADDRESS;
    value.addr.val = 0x12345678U;
    value.addr.valid_bits = 32U;
    value.exception.number = 0x11U;
    value.exception.bits.present = 1U;
    value.exception.bits.cancel = 1U;
    value.timestamp = 1234U;
    const auto event = packet(value);
    expectNoInstructionPayload(event);
    EXPECT_TRUE(EtmRecordMapper::isStatus(event));
    EXPECT_EQ(EtmRecordMapper::isError(event), type != ETM3_PKT_NOTSYNC);
    EXPECT_EQ(field(event, "record"), "status");
    EXPECT_FALSE(EtmRecordMapper::cancels(event));
  }
  for (const auto type : {ETM4_PKT_I_NOTSYNC, ETM4_PKT_I_INCOMPLETE_EOT, ETM4_PKT_I_BAD_SEQUENCE,
                          ETM4_PKT_I_BAD_TRACEMODE, ETM4_PKT_I_RESERVED, ETM4_PKT_I_RESERVED_CFG}) {
    ocsd_etmv4_i_pkt value{};
    value.type = type;
    value.err_type = ETM4_PKT_I_ADDR_L_32IS0;
    value.v_addr.val = 0x12345678U;
    value.v_addr.valid_bits = 32U;
    value.pkt_valid.val = ~0U;
    value.cancel_elements = 1U;
    value.atom.num = 1U;
    const auto event = packet(value);
    expectNoInstructionPayload(event);
    EXPECT_TRUE(EtmRecordMapper::isStatus(event));
    EXPECT_EQ(EtmRecordMapper::isError(event), type != ETM4_PKT_I_NOTSYNC);
    EXPECT_FALSE(field(event, "packet.atom.num"));
    EXPECT_FALSE(EtmRecordMapper::cancels(event));
  }
}

TEST_F(EtmRecordMapperTest, InternalAndOutOfProfileEnumsAreNotInventedWirePackets)
{
  ocsd_etmv3_pkt value3{};
  for (const auto type : {ETM3_PKT_NOERROR, ETM3_PKT_BRANCH_OR_BYPASS_EOT}) {
    value3.type = type;
    EXPECT_THROW(packet(value3), std::invalid_argument);
  }
  ocsd_etmv4_i_pkt value4{};
  for (const auto type : {ETM4_PKT_I_NO_ERR_TYPE, ETM4_PKT_I_EXTENSION, ETE_PKT_I_ITE, ETE_PKT_I_PE_RESET,
                          ETE_PKT_I_SRC_ADDR_MATCH}) {
    value4.type = type;
    EXPECT_THROW(packet(value4), std::invalid_argument);
  }
  ocsd_generic_trace_elem generic{};
  for (const auto type : {OCSD_GEN_TRC_ELEM_SWTRACE, OCSD_GEN_TRC_ELEM_MEMTRANS,
                          OCSD_GEN_TRC_ELEM_INSTRUMENTATION, OCSD_GEN_TRC_ELEM_ITMTRACE,
                          OCSD_GEN_TRC_ELEM_CUSTOM}) {
    generic.elem_type = type;
    EXPECT_THROW(EtmRecordMapper::element(EtmCore::CortexM7, generic), std::invalid_argument);
  }
}

TEST_F(EtmRecordMapperTest, SynchronizationRequiresInstructionSyncOrTraceInfo)
{
  ocsd_etmv3_pkt value3{};
  value3.type = ETM3_PKT_A_SYNC;
  EXPECT_FALSE(EtmRecordMapper::synchronizes(packet(value3)));
  value3.type = ETM3_PKT_I_SYNC;
  EXPECT_TRUE(EtmRecordMapper::synchronizes(packet(value3)));
  value3.type = ETM3_PKT_I_SYNC_CYCLE;
  EXPECT_TRUE(EtmRecordMapper::synchronizes(packet(value3)));
  ocsd_etmv4_i_pkt value4{};
  value4.type = ETM4_PKT_I_ASYNC;
  EXPECT_FALSE(EtmRecordMapper::synchronizes(packet(value4)));
  value4.type = ETM4_PKT_I_TRACE_INFO;
  EXPECT_TRUE(EtmRecordMapper::synchronizes(packet(value4)));
  value4.type = ETM4_PKT_I_TRACE_ON;
  EXPECT_FALSE(EtmRecordMapper::synchronizes(packet(value4)));
  value4.type = ETM4_PKT_I_DISCARD;
  EXPECT_FALSE(EtmRecordMapper::isError(packet(value4)));
  EXPECT_FALSE(EtmRecordMapper::cancels(packet(value4)));
}

TEST_F(EtmRecordMapperTest, PartialAddressesExposeOnlyValidBitsAndDoNotBecomePCs)
{
  ocsd_etmv3_pkt value{};
  value.type = ETM3_PKT_BRANCH_ADDRESS;
  value.addr.val = 0xdeadbeefU;
  value.addr.pkt_bits = 8U;
  value.addr.valid_bits = 8U;
  auto event = packet(value);
  EXPECT_FALSE(event.address);
  EXPECT_FALSE(event.pc);
  EXPECT_EQ(field(event, "packet.addr.val"), "0xef");
  EXPECT_EQ(field(event, "packet.addr.valid_mask"), "0xff");
  value.addr.valid_bits = 32U;
  event = packet(value);
  EXPECT_EQ(event.address, 0xdeadbeefU);
  EXPECT_FALSE(event.pc);
  EXPECT_FALSE(field(event, "packet.addr.val"));
  ocsd_etmv4_i_pkt value4{};
  value4.type = ETM4_PKT_I_ADDR_L_64IS0;
  value4.v_addr.size = VA_64BIT;
  value4.v_addr.val = 0xfedcba9876543210ULL;
  value4.v_addr.valid_bits = 63U;
  EXPECT_EQ(field(packet(value4), "packet.v_addr.valid_mask"), "0x7fffffffffffffff");
  value4.v_addr.valid_bits = 64U;
  EXPECT_EQ(packet(value4).address, value4.v_addr.val);
}

TEST_F(EtmRecordMapperTest, CompletePacketsDoNotInheritPriorAddressExceptionOrTimestamp)
{
  ocsd_etmv3_pkt value{};
  value.type = ETM3_PKT_P_HDR;
  value.atom.num = 2U;
  value.atom.En_bits = 1U;
  value.p_hdr_fmt = 2U;
  value.addr.valid_bits = 32U;
  value.addr.val = 0x1000U;
  value.exception.bits.present = 1U;
  value.exception.number = 0x13U;
  value.timestamp = 999U;
  value.cycle_count = 2U;
  const auto event = packet(value);
  expectNoInstructionPayload(event);
  EXPECT_EQ(field(event, "packet.atom.num"), "2");
  EXPECT_EQ(field(event, "packet.atom.En_bits"), "0x1");
  EXPECT_EQ(field(event, "packet.p_hdr_fmt"), "2");
  EXPECT_FALSE(field(event, "exception_raw"));
  EXPECT_FALSE(field(event, "timing_domain"));
}

TEST_F(EtmRecordMapperTest, M4ExceptionsUseProtocolTableIncludingIrq8Boundary)
{
  const std::pair<std::uint32_t, std::uint32_t> cases[]{
    {1U, 17U}, {7U, 23U}, {8U, 16U}, {9U, 6U}, {10U, 2U}, {11U, 11U},
    {12U, 12U}, {13U, 4U}, {14U, 14U}, {15U, 15U}, {0x11U, 1U}, {0x13U, 3U},
    {0x15U, 5U}, {0x18U, 24U}, {0x1ffU, 511U},
  };
  for (const auto& test : cases) {
    const auto event = exception(EtmCore::CortexM4, test.first);
    EXPECT_EQ(event.exception, test.second) << test.first;
    EXPECT_EQ(event.value, 1U);
  }
  for (const auto raw : {0U, 0x10U, 0x12U, 0x14U, 0x16U, 0x17U, 0x200U}) {
    const auto event = exception(EtmCore::CortexM4, raw);
    EXPECT_FALSE(event.exception) << raw;
    EXPECT_FALSE(event.value);
  }
}

TEST_F(EtmRecordMapperTest, M7ExceptionsSeparateHandlerEntriesFromDebugAndLazyFpEvents)
{
  for (const auto raw : {1U, 2U, 3U, 4U, 5U, 6U, 11U, 12U, 14U, 15U, 16U, 23U}) {
    const auto event = exception(EtmCore::CortexM7, raw);
    EXPECT_EQ(event.exception, raw);
    EXPECT_EQ(event.value, 1U);
  }
  EXPECT_EQ(exception(EtmCore::CortexM7, 0x208U).exception, 24U);
  EXPECT_EQ(exception(EtmCore::CortexM7, 0x3efU).exception, 511U);
  for (const auto raw : {0U, 7U, 0x18U, 0x19U, 0x1aU, 0x207U, 0x3f0U}) {
    const auto event = exception(EtmCore::CortexM7, raw);
    EXPECT_FALSE(event.exception);
    EXPECT_FALSE(event.value);
  }
  EXPECT_EQ(field(exception(EtmCore::CortexM7, 0x18U), "exception_kind"), "debug_halt");
  EXPECT_EQ(field(exception(EtmCore::CortexM7, 0x19U), "exception_kind"), "lazy_fp_push");
  EXPECT_EQ(field(exception(EtmCore::CortexM7, 0x1aU), "exception_kind"), "lockup");
}

TEST_F(EtmRecordMapperTest, ProtocolExceptionAndCancellationDoNotClaimConfirmedHandlerEntry)
{
  ocsd_etmv3_pkt value{};
  value.type = ETM3_PKT_BRANCH_ADDRESS;
  value.exception.bits.present = 1U;
  value.exception.bits.cm_type = 1U;
  value.exception.bits.cm_irq_n = 0U; // Pinned OpenCSD's derived IRQ number is wrong at IRQ8.
  value.exception.bits.cancel = 1U;
  value.exception.number = 0x18U;
  auto event = packet(value);
  EXPECT_EQ(event.exception, 24U);
  EXPECT_FALSE(event.value);
  EXPECT_TRUE(EtmRecordMapper::cancels(event));
  EXPECT_FALSE(field(event, "packet.exception.bits.cm_irq_n"));
  value.exception.bits.present = 0U;
  event = packet(value);
  EXPECT_FALSE(event.exception);
  EXPECT_FALSE(EtmRecordMapper::cancels(event));
  ocsd_etmv4_i_pkt value4{};
  value4.type = ETM4_PKT_I_EXCEPT;
  value4.exception_info.exceptionType = 0x208U;
  event = packet(value4);
  EXPECT_EQ(event.exception, 24U);
  EXPECT_FALSE(event.value);
}

TEST_F(EtmRecordMapperTest, ResetReturnAddressRemainsUnknownDespiteDecoderFlag)
{
  ocsd_generic_trace_elem value{};
  value.elem_type = OCSD_GEN_TRC_ELEM_EXCEPTION;
  value.exception_number = 1U;
  value.excep_ret_addr = 1U;
  value.en_addr = 0x12345678U;
  auto event = EtmRecordMapper::element(EtmCore::CortexM7, value);
  EXPECT_EQ(event.exception, 1U);
  EXPECT_FALSE(event.address);
  EXPECT_EQ(field(event, "element.en_addr"), "0x12345678");
  EXPECT_EQ(field(event, "address_role"), "unknown");
  value.exception_number = 15U;
  event = EtmRecordMapper::element(EtmCore::CortexM7, value);
  EXPECT_EQ(event.address, 0x12345678U);
  EXPECT_EQ(field(event, "address_role"), "preferred_return");
  value.excep_ret_addr = 0U;
  value.excep_M_tail_chain = 1U;
  EXPECT_FALSE(EtmRecordMapper::element(EtmCore::CortexM7, value).address);
}

TEST_F(EtmRecordMapperTest, DataPushAndReturnMarkersDoNotInferExceptionTransitions)
{
  ocsd_etmv3_pkt raw{};
  raw.type = ETM3_PKT_EXCEPTION_ENTRY;
  raw.exception.number = 0x13U;
  const auto marker = packet(raw);
  expectNoInstructionPayload(marker);
  EXPECT_EQ(field(marker, "exception_kind"), "data_push_marker");
  ocsd_generic_trace_elem value{};
  value.elem_type = OCSD_GEN_TRC_ELEM_EXCEPTION;
  value.exception_number = 0x13U;
  value.excep_data_marker = 1U;
  value.en_addr = 0x1000U;
  value.excep_ret_addr = 1U;
  auto event = EtmRecordMapper::element(EtmCore::CortexM4, value);
  expectNoInstructionPayload(event);
  EXPECT_EQ(field(event, "exception_kind"), "data_push_marker");
  value.elem_type = OCSD_GEN_TRC_ELEM_EXCEPTION_RET;
  event = EtmRecordMapper::element(EtmCore::CortexM4, value);
  expectNoInstructionPayload(event);
  EXPECT_EQ(field(event, "return_marker"), "1");
}

TEST_F(EtmRecordMapperTest, ContextValiditySuppressesUntransmittedIds)
{
  ocsd_etmv4_i_pkt value{};
  value.type = ETM4_PKT_I_CTXT;
  value.context.ctxtID = 0xfaceU;
  value.context.VMID = 0x123U;
  value.context.updated = 1U;
  value.context.updated_c = 1U;
  EXPECT_FALSE(field(packet(value), "packet.context.ctxtID"));
  value.pkt_valid.bits.context_valid = 1U;
  auto event = packet(value);
  EXPECT_EQ(field(event, "packet.context.ctxtID"), "0xface");
  EXPECT_FALSE(field(event, "packet.context.VMID"));
  value.context.updated_c = 0U;
  EXPECT_FALSE(field(packet(value), "packet.context.ctxtID"));
  ocsd_generic_trace_elem generic{};
  generic.elem_type = OCSD_GEN_TRC_ELEM_PE_CONTEXT;
  generic.context.context_id = 0xfaceU;
  generic.context.vmid = 0x123U;
  generic.context.ctxt_id_valid = 1U;
  event = EtmRecordMapper::element(EtmCore::CortexM7, generic);
  EXPECT_EQ(field(event, "element.context.context_id"), "0xface");
  EXPECT_FALSE(field(event, "element.context.vmid"));
  EXPECT_FALSE(field(event, "element.context.exception_level"));
}

TEST_F(EtmRecordMapperTest, TraceInfoExcludesDecoderBookkeepingAndInvalidOptionalFields)
{
  ocsd_etmv4_i_pkt value{};
  value.type = ETM4_PKT_I_TRACE_INFO;
  value.trace_info.val = 0x30031U;
  value.pkt_valid.bits.trace_info_valid = 1U;
  value.pkt_valid.bits.spec_depth_valid = 1U;
  value.curr_spec_depth = 5U;
  value.p0_key = 15U;
  value.cc_threshold = 255U;
  auto event = packet(value);
  EXPECT_EQ(field(event, "packet.trace_info.val"), "0x31");
  EXPECT_EQ(field(event, "packet.curr_spec_depth"), "5");
  EXPECT_FALSE(field(event, "packet.p0_key"));
  EXPECT_FALSE(field(event, "packet.cc_threshold"));
  EXPECT_FALSE(field(event, "packet.trace_info.bits.initial_t_info"));
  value.pkt_valid.bits.p0_key_valid = 1U;
  value.pkt_valid.bits.cc_thresh_valid = 1U;
  event = packet(value);
  EXPECT_EQ(field(event, "packet.p0_key"), "15");
  EXPECT_EQ(field(event, "packet.cc_threshold"), "255");
  expectNoInstructionPayload(event);
}

TEST_F(EtmRecordMapperTest, CompoundPacketsRetainAtomsCountsAndSpeculationResolution)
{
  ocsd_etmv4_i_pkt value{};
  value.type = ETM4_PKT_I_CANCEL_F3;
  value.atom.num = 2U;
  value.atom.En_bits = 2U;
  value.pkt_valid.bits.cancel_elem_valid = 1U;
  value.cancel_elements = 3U;
  value.commit_elements = 99U;
  auto event = packet(value);
  EXPECT_EQ(field(event, "packet.atom.num"), "2");
  EXPECT_EQ(field(event, "packet.atom.En_bits"), "0x2");
  EXPECT_EQ(field(event, "packet.cancel_elements"), "3");
  EXPECT_FALSE(field(event, "packet.commit_elements"));
  EXPECT_TRUE(EtmRecordMapper::cancels(event));
  value.type = ETM4_PKT_I_CCNT_F1;
  value.atom.num = 0U;
  value.pkt_valid.bits.cancel_elem_valid = 0U;
  value.pkt_valid.bits.cc_valid = 1U;
  value.pkt_valid.bits.commit_elem_valid = 1U;
  value.cycle_count = 45U;
  value.commit_elements = 2U;
  event = packet(value);
  EXPECT_EQ(event.value, 45U);
  EXPECT_EQ(field(event, "packet.commit_elements"), "2");
  EXPECT_FALSE(EtmRecordMapper::cancels(event));
}

TEST_F(EtmRecordMapperTest, ConditionalAndQVariantsDoNotReadInactivePayload)
{
  ocsd_etmv4_i_pkt value{};
  value.type = ETM4_PKT_I_COND_RES_F3;
  value.cond_result.f3_tokens = 0xa5U;
  value.cond_result.key_res_0_set = 1U;
  value.cond_result.cond_r_key_0 = 1234U;
  auto event = packet(value);
  EXPECT_EQ(field(event, "packet.cond_result.f3_tokens"), "0xa5");
  EXPECT_FALSE(field(event, "packet.cond_result.cond_r_key_0"));
  value.type = ETM4_PKT_I_Q;
  value.Q_pkt.q_type = 15U;
  value.Q_pkt.q_count = 25U;
  value.v_addr.val = 0x1000U;
  value.v_addr.valid_bits = 32U;
  event = packet(value);
  EXPECT_FALSE(event.address);
  EXPECT_FALSE(field(event, "packet.Q_pkt.q_count"));
  value.Q_pkt.addr_present = 1U;
  value.Q_pkt.count_present = 1U;
  event = packet(value);
  EXPECT_EQ(event.address, 0x1000U);
  EXPECT_EQ(field(event, "packet.Q_pkt.q_count"), "25");
  value.Q_pkt.addr_match = 1U;
  value.addr_exact_match_idx = 2U;
  event = packet(value);
  EXPECT_EQ(event.address, 0x1000U);
  EXPECT_EQ(field(event, "packet.addr_exact_match_idx"), "2");
  value.Q_pkt.addr_present = 0U;
  event = packet(value);
  EXPECT_FALSE(event.address);
  EXPECT_FALSE(field(event, "packet.addr_exact_match_idx"));
}

TEST_F(EtmRecordMapperTest, PartialTimestampsDoNotClaimAnEstablishedAbsoluteValue)
{
  ocsd_etmv4_i_pkt value{};
  value.type = ETM4_PKT_I_TIMESTAMP;
  value.ts.timestamp = 0x1234U;
  value.ts.bits_changed = 8U;
  EXPECT_FALSE(field(packet(value), "packet.ts.timestamp"));
  value.pkt_valid.bits.ts_valid = 1U;
  auto event = packet(value);
  EXPECT_FALSE(event.value);
  EXPECT_EQ(field(event, "packet.ts.timestamp"), "0x34");
  EXPECT_EQ(field(event, "timestamp_complete"), "unknown");
  value.ts.bits_changed = 64U;
  event = packet(value);
  EXPECT_EQ(event.value, 0x1234U);
  EXPECT_EQ(field(event, "timestamp_complete"), "1");
  ocsd_etmv3_pkt value3{};
  value3.type = ETM3_PKT_TIMESTAMP;
  value3.timestamp = 0x1234U;
  value3.ts_update_bits = 7U;
  EXPECT_FALSE(packet(value3).value);
  value3.ts_update_bits = 64U;
  EXPECT_EQ(packet(value3).value, 0x1234U);
}

TEST_F(EtmRecordMapperTest, GenericRangesKeepEndpointFlagsInternal)
{
  for (const auto type : {OCSD_GEN_TRC_ELEM_INSTR_RANGE, OCSD_GEN_TRC_ELEM_I_RANGE_NOPATH}) {
    ocsd_generic_trace_elem value{};
    value.elem_type = type;
    value.st_addr = 0x1000U;
    value.en_addr = 0x1006U;
    value.num_instr_range = 2U;
    value.last_instr_exec = 1U;
    value.last_instr_sz = 4U;
    value.last_instr_cond = 1U;
    const auto event = EtmRecordMapper::element(EtmCore::CortexM4, value);
    EXPECT_EQ(event.pc, 0x1000U);
    EXPECT_EQ(event.address, 0x1006U);
    EXPECT_EQ(event.fields.size(), 1U);
    EXPECT_EQ(field(event, "element.num_instr_range"), "2");
    EXPECT_FALSE(event.opcode);
  }
}

TEST_F(EtmRecordMapperTest, EventMasksAndFailedMemorySpacesAreNotExceptionIndices)
{
  ocsd_generic_trace_elem value{};
  value.elem_type = OCSD_GEN_TRC_ELEM_EVENT;
  value.trace_event.ev_type = EVENT_NUMBERED;
  value.trace_event.ev_number = 15U;
  auto event = EtmRecordMapper::element(EtmCore::CortexM7, value);
  expectNoInstructionPayload(event);
  EXPECT_EQ(field(event, "element.trace_event.ev_number"), "15");
  value.elem_type = OCSD_GEN_TRC_ELEM_ADDR_NACC;
  value.st_addr = 0x1000U;
  value.exception_number = OCSD_MEM_SPACE_ANY;
  event = EtmRecordMapper::element(EtmCore::CortexM4, value);
  EXPECT_EQ(event.address, 0x1000U);
  EXPECT_FALSE(event.exception);
  EXPECT_FALSE(event.pc);
}

TEST_F(EtmRecordMapperTest, EotCopiesExactPendingStateAndClearsAllInstructionPayload)
{
  ocsd_eot_pending_t pending{sizeof(ocsd_eot_pending_t), OCSD_EOT_PENDING_ETMV3_CANCEL, 1U, 2U};
  ocsd_generic_trace_elem value{};
  value.elem_type = OCSD_GEN_TRC_ELEM_EO_TRACE;
  value.unsync_eot_info = UNSYNC_EOT;
  value.extended_data = 1U;
  value.ptr_extended_data = &pending;
  value.st_addr = 0x1000U;
  value.en_addr = 0x2000U;
  value.has_ts = 1U;
  value.has_cc = 1U;
  value.timestamp = 1234U;
  value.cycle_count = 1234U;
  const auto event = EtmRecordMapper::element(EtmCore::CortexM4, value);
  pending.pending_ranges = 9U;
  pending.pending_exception_returns = 9U;
  expectNoInstructionPayload(event);
  EXPECT_EQ(event.packet, "EO_TRACE");
  EXPECT_EQ(field(event, "reason"), "end_of_trace");
  EXPECT_EQ(field(event, "unresolved"), "1");
  EXPECT_EQ(field(event, "unresolved_reason"), "etmv3_cancel_lookahead_missing");
  EXPECT_EQ(field(event, "pending_ranges"), "1");
  EXPECT_EQ(field(event, "pending_exception_returns"), "2");
  EXPECT_FALSE(field(event, "element.timestamp"));
  EXPECT_FALSE(field(event, "element.cycle_count"));
  EXPECT_FALSE(EtmRecordMapper::isError(event));
}

TEST_F(EtmRecordMapperTest, EotExtensionValidationPreventsUnsupportedPayloadInterpretation)
{
  ocsd_generic_trace_elem value{};
  value.elem_type = OCSD_GEN_TRC_ELEM_EO_TRACE;
  value.unsync_eot_info = UNSYNC_EOT;
  value.extended_data = 1U;
  EXPECT_THROW(EtmRecordMapper::element(EtmCore::CortexM4, value), std::invalid_argument);
  std::uint32_t tooSmall = sizeof(std::uint32_t);
  value.ptr_extended_data = &tooSmall;
  EXPECT_THROW(EtmRecordMapper::element(EtmCore::CortexM4, value), std::invalid_argument);
  ocsd_eot_pending_t pending{sizeof(ocsd_eot_pending_t), static_cast<ocsd_eot_pending_reason_t>(2), 1U, 0U};
  value.ptr_extended_data = &pending;
  EXPECT_THROW(EtmRecordMapper::element(EtmCore::CortexM4, value), std::invalid_argument);
  value.extended_data = 0U;
  EXPECT_FALSE(field(EtmRecordMapper::element(EtmCore::CortexM4, value), "unresolved"));
}

TEST_F(EtmRecordMapperTest, NoSyncDiscardRetainsCauseWithoutBecomingAParserError)
{
  ocsd_generic_trace_elem value{};
  value.elem_type = OCSD_GEN_TRC_ELEM_NO_SYNC;
  value.unsync_eot_info = UNSYNC_DISCARD;
  value.has_ts = 1U;
  const auto event = EtmRecordMapper::element(EtmCore::CortexM7, value);
  EXPECT_EQ(event.packet, "NO_SYNC");
  EXPECT_EQ(field(event, "reason"), "discard");
  EXPECT_FALSE(EtmRecordMapper::isStatus(event));
  EXPECT_FALSE(EtmRecordMapper::isError(event));
  EXPECT_FALSE(EtmRecordMapper::synchronizes(event));
  expectNoInstructionPayload(event);
}

TEST_F(EtmRecordMapperTest, M4InstructionSyncKeepsSupplementaryAddressSeparate)
{
  ocsd_etmv3_pkt value{};
  value.type = ETM3_PKT_I_SYNC_CYCLE;
  value.addr.val = 0x1000U;
  value.addr.valid_bits = 32U;
  value.isync_info.has_LSipAddress = 1U;
  value.data.addr.val = 0x2002U;
  value.data.addr.valid_bits = 32U;
  value.isync_info.has_cycle_count = 1U;
  value.cycle_count = 73U;
  auto event = packet(value);
  EXPECT_EQ(event.packet, "I_SYNC_CYCLE");
  EXPECT_EQ(event.address, 0x1000U);
  EXPECT_FALSE(event.pc);
  EXPECT_FALSE(event.value);
  EXPECT_EQ(field(event, "packet.data.addr.val"), "0x2002");
  EXPECT_EQ(field(event, "packet.cycle_count"), "73");
  EXPECT_EQ(field(event, "timing_domain"), "source_cycles");
  EXPECT_EQ(field(event, "timing_association"), "instruction_synchronization");

  value.isync_info.no_address = 1U;
  value.data.addr.valid_bits = 8U;
  value.isync_info.has_cycle_count = 0U;
  event = packet(value);
  EXPECT_FALSE(event.address);
  EXPECT_FALSE(field(event, "packet.addr.valid_bits"));
  EXPECT_EQ(field(event, "packet.data.addr.val"), "0x2");
  EXPECT_EQ(field(event, "packet.data.addr.valid_mask"), "0xff");
  EXPECT_FALSE(field(event, "packet.cycle_count"));
  EXPECT_FALSE(field(event, "timing_domain"));
}

TEST_F(EtmRecordMapperTest, M4DataRecordsExportOnlyUpdatedFieldsAndApplicableTags)
{
  for (const auto type : {ETM3_PKT_OOO_DATA, ETM3_PKT_OOO_ADDR_PLC, ETM3_PKT_NORM_DATA,
                          ETM3_PKT_VAL_NOT_TRACED}) {
    SCOPED_TRACE(static_cast<unsigned>(type));
    ocsd_etmv3_pkt value{};
    value.type = type;
    value.data.addr.val = 0x20001000U;
    value.data.addr.valid_bits = 32U;
    value.data.value = 0xabcdefU;
    value.data.be = 1U;
    value.data.ooo_tag = 3U;
    auto event = packet(value);
    expectNoInstructionPayload(event);
    EXPECT_EQ(field(event, "packet.data.update_addr"), "0");
    EXPECT_EQ(field(event, "packet.data.update_dval"), "0");
    EXPECT_EQ(field(event, "packet.data.update_be"), "0");
    EXPECT_FALSE(field(event, "packet.data.value"));
    EXPECT_FALSE(field(event, "packet.data.be"));
    const bool outOfOrder = type == ETM3_PKT_OOO_DATA || type == ETM3_PKT_OOO_ADDR_PLC;
    EXPECT_EQ(field(event, "packet.data.ooo_tag"),
              outOfOrder ? std::make_optional<std::string>("3") : std::nullopt);

    value.data.update_addr = 1U;
    value.data.update_dval = 1U;
    value.data.update_be = 1U;
    event = packet(value);
    EXPECT_EQ(event.address, 0x20001000U);
    EXPECT_FALSE(event.pc);
    EXPECT_FALSE(event.value);
    EXPECT_FALSE(event.exception);
    EXPECT_EQ(field(event, "packet.data.value"), "0xabcdef");
    EXPECT_EQ(field(event, "packet.data.be"), "1");
    EXPECT_EQ(field(event, "packet.data.update_addr"), "1");
    EXPECT_EQ(field(event, "packet.data.update_dval"), "1");
    EXPECT_EQ(field(event, "packet.data.update_be"), "1");
  }
}

TEST_F(EtmRecordMapperTest, M4ContextChangesDoNotImplyAnInstructionOrUnchangedId)
{
  ocsd_etmv3_pkt value{};
  value.type = ETM3_PKT_CONTEXT_ID;
  value.context.updated = 1U;
  value.context.updated_c = 1U;
  value.context.curr_NS = 1U;
  value.context.curr_Hyp = 1U;
  value.context.ctxtID = 0x12345678U;
  value.context.VMID = 0xa5U;
  auto event = packet(value);
  expectNoInstructionPayload(event);
  EXPECT_EQ(field(event, "packet.context.curr_NS"), "1");
  EXPECT_EQ(field(event, "packet.context.curr_Hyp"), "1");
  EXPECT_EQ(field(event, "packet.context.ctxtID"), "0x12345678");
  EXPECT_FALSE(field(event, "packet.context.VMID"));

  value.type = ETM3_PKT_VMID;
  value.context.updated = 0U;
  value.context.updated_c = 0U;
  value.context.updated_v = 1U;
  event = packet(value);
  expectNoInstructionPayload(event);
  EXPECT_EQ(field(event, "packet.context.VMID"), "0xa5");
  EXPECT_FALSE(field(event, "packet.context.ctxtID"));
  EXPECT_FALSE(field(event, "packet.context.curr_NS"));
  EXPECT_FALSE(field(event, "packet.context.curr_Hyp"));
}

TEST_F(EtmRecordMapperTest, M7ContextPreservesValidVirtualMachineAndExceptionLevel)
{
  ocsd_etmv4_i_pkt value{};
  value.type = ETM4_PKT_I_CTXT;
  value.pkt_valid.bits.context_valid = 1U;
  value.context.updated_v = 1U;
  value.context.VMID = 0xfaceU;
  auto event = packet(value);
  EXPECT_EQ(field(event, "packet.context.VMID"), "0xface");
  EXPECT_FALSE(field(event, "packet.context.ctxtID"));
  EXPECT_FALSE(field(event, "packet.context.EL"));
  expectNoInstructionPayload(event);

  ocsd_generic_trace_elem generic{};
  generic.elem_type = OCSD_GEN_TRC_ELEM_PE_CONTEXT;
  generic.context.vmid_valid = 1U;
  generic.context.vmid = 0xfaceU;
  generic.context.el_valid = 1U;
  generic.context.exception_level = ocsd_EL1;
  event = EtmRecordMapper::element(EtmCore::CortexM7, generic);
  EXPECT_EQ(event.packet, "PE_CONTEXT");
  EXPECT_EQ(field(event, "element.context.vmid"), "0xface");
  EXPECT_EQ(field(event, "element.context.exception_level"), "1");
  EXPECT_FALSE(field(event, "element.context.context_id"));
  expectNoInstructionPayload(event);
}

TEST_F(EtmRecordMapperTest, ConditionalInstructionFormatsRetainOnlyTheirOwnControlFields)
{
  for (const auto type : {ETM4_PKT_I_COND_I_F1, ETM4_PKT_I_COND_I_F2, ETM4_PKT_I_COND_I_F3}) {
    SCOPED_TRACE(static_cast<unsigned>(type));
    ocsd_etmv4_i_pkt value{};
    value.type = type;
    value.cond_instr.num_c_elem = 3U;
    value.cond_instr.cond_key_set = 1U;
    value.cond_instr.cond_c_key = 257U;
    value.cond_instr.f2_cond_incr = 1U;
    value.cond_instr.f3_final_elem = 1U;
    auto event = packet(value);
    expectNoInstructionPayload(event);
    EXPECT_EQ(field(event, "packet.cond_instr.num_c_elem"), "3");
    EXPECT_EQ(field(event, "packet.cond_instr.cond_c_key"), "257");
    EXPECT_EQ(field(event, "packet.cond_instr.f2_cond_incr"),
              type == ETM4_PKT_I_COND_I_F2 ? std::make_optional<std::string>("1") : std::nullopt);
    EXPECT_EQ(field(event, "packet.cond_instr.f3_final_elem"),
              type == ETM4_PKT_I_COND_I_F3 ? std::make_optional<std::string>("1") : std::nullopt);
    value.cond_instr.cond_key_set = 0U;
    event = packet(value);
    EXPECT_FALSE(field(event, "packet.cond_instr.cond_c_key"));
    EXPECT_EQ(field(event, "packet.cond_instr.cond_key_set"), "0");
  }
}

TEST_F(EtmRecordMapperTest, ConditionalResultsPreserveIndependentKeysAndFormatTokens)
{
  ocsd_etmv4_i_pkt value{};
  value.type = ETM4_PKT_I_COND_RES_F1;
  value.cond_result.key_res_0_set = 1U;
  value.cond_result.key_res_1_set = 1U;
  value.cond_result.cond_r_key_0 = 257U;
  value.cond_result.cond_r_key_1 = 513U;
  value.cond_result.res_0 = 5U;
  value.cond_result.res_1 = 10U;
  value.cond_result.ci_0 = 0U;
  value.cond_result.ci_1 = 1U;
  auto event = packet(value);
  expectNoInstructionPayload(event);
  EXPECT_EQ(field(event, "packet.cond_result.cond_r_key_0"), "257");
  EXPECT_EQ(field(event, "packet.cond_result.cond_r_key_1"), "513");
  EXPECT_EQ(field(event, "packet.cond_result.res_0"), "5");
  EXPECT_EQ(field(event, "packet.cond_result.res_1"), "10");
  EXPECT_EQ(field(event, "packet.cond_result.ci_0"), "0");
  EXPECT_EQ(field(event, "packet.cond_result.ci_1"), "1");
  value.cond_result.key_res_0_set = 0U;
  event = packet(value);
  EXPECT_FALSE(field(event, "packet.cond_result.cond_r_key_0"));
  EXPECT_FALSE(field(event, "packet.cond_result.res_0"));
  EXPECT_FALSE(field(event, "packet.cond_result.ci_0"));
  EXPECT_EQ(field(event, "packet.cond_result.cond_r_key_1"), "513");

  value.type = ETM4_PKT_I_COND_RES_F2;
  value.cond_result.f2_key_incr = 2U;
  value.cond_result.f2f4_token = 3U;
  event = packet(value);
  EXPECT_EQ(field(event, "packet.cond_result.f2_key_incr"), "2");
  EXPECT_EQ(field(event, "packet.cond_result.f2f4_token"), "3");
  EXPECT_FALSE(field(event, "packet.cond_result.cond_r_key_1"));
  EXPECT_FALSE(field(event, "packet.cond_result.res_1"));
  value.type = ETM4_PKT_I_COND_RES_F4;
  event = packet(value);
  EXPECT_EQ(field(event, "packet.cond_result.f2f4_token"), "3");
  EXPECT_FALSE(field(event, "packet.cond_result.f2_key_incr"));
}

TEST_F(EtmRecordMapperTest, TimestampWithCycleCountKeepsTimingDomainsSeparate)
{
  ocsd_etmv4_i_pkt value{};
  value.type = ETM4_PKT_I_TIMESTAMP;
  value.pkt_valid.bits.ts_valid = 1U;
  value.ts.bits_changed = 64U;
  value.ts.timestamp = 0x123456789abcdef0ULL;
  value.pkt_valid.bits.cc_valid = 1U;
  value.cycle_count = 73U;
  auto event = packet(value);
  EXPECT_EQ(event.value, 0x123456789abcdef0ULL);
  EXPECT_EQ(field(event, "timing_domain"), "trace_timestamp");
  EXPECT_EQ(field(event, "packet.cycle_count"), "73");
  EXPECT_EQ(field(event, "packet.pkt_valid.bits.cc_valid"), "1");
  value.pkt_valid.bits.cc_valid = 0U;
  event = packet(value);
  EXPECT_EQ(event.value, 0x123456789abcdef0ULL);
  EXPECT_FALSE(field(event, "packet.cycle_count"));
  EXPECT_FALSE(field(event, "packet.pkt_valid.bits.cc_valid"));
}

TEST_F(EtmRecordMapperTest, GenericTimingRecordsRetainAssociationWithoutDuplicateValues)
{
  ocsd_generic_trace_elem value{};
  value.elem_type = OCSD_GEN_TRC_ELEM_TIMESTAMP;
  value.timestamp = 0x123456789abcdef0ULL;
  value.has_ts = 1U;
  auto event = EtmRecordMapper::element(EtmCore::CortexM7, value);
  EXPECT_EQ(event.packet, "TIMESTAMP");
  EXPECT_EQ(event.value, 0x123456789abcdef0ULL);
  EXPECT_EQ(field(event, "timing_domain"), "trace_timestamp");
  EXPECT_EQ(field(event, "timing_association"), "preceding_elements");
  EXPECT_EQ(field(event, "element.has_ts"), "1");
  EXPECT_FALSE(field(event, "element.timestamp"));
  EXPECT_FALSE(field(event, "element.has_cc"));

  value.elem_type = OCSD_GEN_TRC_ELEM_CYCLE_COUNT;
  value.has_ts = 0U;
  value.has_cc = 1U;
  value.cycle_count = 73U;
  event = EtmRecordMapper::element(EtmCore::CortexM4, value);
  EXPECT_EQ(event.packet, "CYCLE_COUNT");
  EXPECT_EQ(event.value, 73U);
  EXPECT_EQ(field(event, "timing_domain"), "source_cycles");
  EXPECT_EQ(field(event, "timing_association"), "preceding_instruction_range");
  EXPECT_EQ(field(event, "element.has_cc"), "1");
  EXPECT_FALSE(field(event, "element.cycle_count"));
  EXPECT_FALSE(field(event, "element.timestamp"));
  EXPECT_FALSE(field(event, "element.has_ts"));
  EXPECT_FALSE(event.pc);
  EXPECT_FALSE(event.address);
  EXPECT_FALSE(event.exception);
}

TEST_F(EtmRecordMapperTest, AssociatedTimingAndFrequencyChangeDoNotReplaceEventSemantics)
{
  ocsd_generic_trace_elem value{};
  value.elem_type = OCSD_GEN_TRC_ELEM_EVENT;
  value.trace_event.ev_type = EVENT_TRIGGER;
  value.trace_event.ev_number = 99U;
  value.has_ts = 1U;
  value.timestamp = 0x1234U;
  value.has_cc = 1U;
  value.cycle_count = 73U;
  value.cpu_freq_change = 1U;
  const auto event = EtmRecordMapper::element(EtmCore::CortexM7, value);
  EXPECT_EQ(event.packet, "EVENT");
  expectNoInstructionPayload(event);
  EXPECT_EQ(field(event, "element.trace_event.ev_type"), "1");
  EXPECT_FALSE(field(event, "element.trace_event.ev_number"));
  EXPECT_EQ(field(event, "element.timestamp"), "0x1234");
  EXPECT_EQ(field(event, "element.cycle_count"), "73");
  EXPECT_EQ(field(event, "element.cpu_freq_change"), "1");
  EXPECT_FALSE(field(event, "timing_association"));
}

TEST_F(EtmRecordMapperTest, GenericDiscontinuitiesRetainDistinctReasonsWithoutStalePayload)
{
  const std::pair<unsync_info_t, const char*> reasons[]{
    {UNSYNC_UNKNOWN, "unknown"}, {UNSYNC_INIT_DECODER, "initial_decoder"},
    {UNSYNC_RESET_DECODER, "decoder_reset"}, {UNSYNC_OVERFLOW, "overflow"},
    {UNSYNC_DISCARD, "discard"}, {UNSYNC_BAD_PACKET, "bad_packet"},
    {UNSYNC_BAD_IMAGE, "bad_image"}, {UNSYNC_EOT, "end_of_trace"},
  };
  for (const auto type : {OCSD_GEN_TRC_ELEM_NO_SYNC, OCSD_GEN_TRC_ELEM_EO_TRACE}) {
    for (const auto& entry : reasons) {
      ocsd_generic_trace_elem value{};
      value.elem_type = type;
      value.unsync_eot_info = entry.first;
      value.st_addr = 0x1000U;
      value.en_addr = 0x2000U;
      value.has_ts = 1U;
      value.timestamp = 99U;
      const auto event = EtmRecordMapper::element(EtmCore::CortexM7, value);
      EXPECT_EQ(event.packet, type == OCSD_GEN_TRC_ELEM_NO_SYNC ? "NO_SYNC" : "EO_TRACE");
      EXPECT_EQ(field(event, "reason"), entry.second);
      expectNoInstructionPayload(event);
      EXPECT_FALSE(field(event, "element.timestamp"));
      EXPECT_FALSE(field(event, "unresolved"));
    }
  }
}

TEST_F(EtmRecordMapperTest, TraceStartReasonsRemainDistinctFromSynchronizationEvidence)
{
  const std::pair<trace_on_reason_t, const char*> reasons[]{
    {TRACE_ON_NORMAL, "normal"}, {TRACE_ON_OVERFLOW, "overflow"},
    {TRACE_ON_EX_DEBUG, "debug_exit"}, {static_cast<trace_on_reason_t>(3), "unknown"},
  };
  for (const auto& entry : reasons) {
    ocsd_generic_trace_elem value{};
    value.elem_type = OCSD_GEN_TRC_ELEM_TRACE_ON;
    value.trace_on_reason = entry.first;
    const auto event = EtmRecordMapper::element(EtmCore::CortexM7, value);
    EXPECT_EQ(event.packet, "TRACE_ON");
    EXPECT_EQ(field(event, "reason"), entry.second);
    expectNoInstructionPayload(event);
    EXPECT_FALSE(EtmRecordMapper::isError(event));
    EXPECT_FALSE(EtmRecordMapper::synchronizes(event));
  }
}

TEST_F(EtmRecordMapperTest, GenericMarkersAndUnknownAddressesDoNotInventInstructionLocations)
{
  ocsd_generic_trace_elem value{};
  value.elem_type = OCSD_GEN_TRC_ELEM_SYNC_MARKER;
  value.sync_marker.type = ELEM_MARKER_TS;
  value.sync_marker.value = 42U;
  value.st_addr = 0x1000U;
  value.en_addr = 0x2000U;
  auto event = EtmRecordMapper::element(EtmCore::CortexM7, value);
  EXPECT_EQ(event.packet, "SYNC_MARKER");
  EXPECT_EQ(field(event, "element.sync_marker.type"), "0");
  EXPECT_EQ(field(event, "element.sync_marker.value"), "42");
  expectNoInstructionPayload(event);
  value.elem_type = OCSD_GEN_TRC_ELEM_ADDR_UNKNOWN;
  event = EtmRecordMapper::element(EtmCore::CortexM4, value);
  EXPECT_EQ(event.packet, "ADDR_UNKNOWN");
  EXPECT_EQ(field(event, "reason"), "address_unknown");
  EXPECT_FALSE(field(event, "element.sync_marker.value"));
  expectNoInstructionPayload(event);
  value.elem_type = OCSD_GEN_TRC_ELEM_UNKNOWN;
  event = EtmRecordMapper::element(EtmCore::CortexM7, value);
  EXPECT_EQ(event.packet, "UNKNOWN");
  EXPECT_EQ(field(event, "reason"), "unknown_element");
  EXPECT_FALSE(field(event, "element.sync_marker.value"));
  expectNoInstructionPayload(event);
}

TEST_F(EtmRecordMapperTest, TimestampValidityIsSourceLocalAndLostOnStatusOrOverflow)
{
  EtmRecordMapper::TimestampState a{48U}, b{64U};
  ocsd_etmv4_i_pkt value{};
  value.type = ETM4_PKT_I_TIMESTAMP;
  value.ts.timestamp = 0x123456789abcULL;
  value.ts.bits_changed = 49U;
  value.pkt_valid.bits.ts_valid = 1U;
  auto decode = [&](auto& state) {
    return EtmRecordMapper::packet(EtmCore::CortexM7, value, 0U, nullptr, &state);
  };
  EXPECT_EQ(decode(a).value, value.ts.timestamp);
  EXPECT_FALSE(decode(b).value);
  value.ts.bits_changed = 7U;
  EXPECT_EQ(decode(a).value, value.ts.timestamp);
  EXPECT_FALSE(decode(b).value);
  for (auto type : {ETM4_PKT_I_OVERFLOW, ETM4_PKT_I_NOTSYNC, ETM4_PKT_I_BAD_SEQUENCE}) {
    value.type = type;
    decode(a);
    value.type = ETM4_PKT_I_TIMESTAMP;
    EXPECT_FALSE(decode(a).value);
    value.ts.bits_changed = 64U;
    EXPECT_EQ(decode(a).value, value.ts.timestamp);
    value.ts.bits_changed = 7U;
  }

  ocsd_etmv3_pkt m4{};
  m4.type = ETM3_PKT_I_SYNC_CYCLE;
  m4.isync_info.reason = iSync_TraceRestartAfterOverflow;
  EXPECT_EQ(EtmRecordMapper::packet(EtmCore::CortexM4, m4, 0U, nullptr, &a).index, 2U);
  EXPECT_FALSE(a.complete);
  m4.type = ETM3_PKT_TIMESTAMP;
  m4.ts_update_bits = 48U;
  m4.timestamp = 4096U;
  EXPECT_EQ(EtmRecordMapper::packet(EtmCore::CortexM4, m4, 0U, nullptr, &a).value, 4096U);
}
