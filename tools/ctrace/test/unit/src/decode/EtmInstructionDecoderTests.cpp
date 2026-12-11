/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "EtmInstructionDecoder.h"
#include "TestPath.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

/** @brief Supplies real owned image bytes and structured generic elements. */
class EtmInstructionFixture {
public:
  using Bytes = std::vector<std::uint8_t>;

  explicit EtmInstructionFixture(EtmCore core = EtmCore::CortexM7,
                                 std::optional<std::uint32_t> control = 0U)
    : decoder(core, image, control), m_root("ctrace-etm-instruction-test")
  {
    m_root.createDirectory();
  }

  void load(const Bytes& bytes, std::uint32_t address)
  {
    const auto path = m_root.path() / (std::to_string(m_nextFile++) + ".hex");
    std::ofstream stream(path, std::ios::binary);
    stream << record(4U, 0U, {static_cast<std::uint8_t>(address >> 24U),
                             static_cast<std::uint8_t>((address >> 16U) & 0xffU)});
    stream << record(0U, static_cast<std::uint16_t>(address & 0xffffU), bytes);
    stream << record(1U, 0U, {});
    stream.close();
    if (!stream) {
      throw std::runtime_error("Cannot write instruction image fixture");
    }
    image.load(path, CodeImageFormat::IntelHex);
  }

  static ocsd_generic_trace_elem range(std::uint64_t start, std::uint64_t end,
                                      std::uint32_t count, unsigned lastSize)
  {
    ocsd_generic_trace_elem element{};
    element.elem_type = OCSD_GEN_TRC_ELEM_INSTR_RANGE;
    element.isa = ocsd_isa_thumb2;
    element.st_addr = static_cast<ocsd_vaddr_t>(start);
    element.en_addr = static_cast<ocsd_vaddr_t>(end);
    element.num_instr_range = count;
    element.last_instr_sz = lastSize;
    element.last_instr_exec = 1U;
    return element;
  }

  EtmInstructionDecoder::ExpandResult expand(const ocsd_generic_trace_elem& element)
  {
    return decoder.expand(element, [this](EtmTraceEvent event) { rows.push_back(std::move(event)); });
  }

  void expect(const Bytes& bytes, const std::string& execution, const std::string& basis,
              std::optional<bool> branch = std::nullopt, bool lastExecuted = true)
  {
    load(bytes, pc);
    auto element = range(pc, static_cast<std::uint64_t>(pc) + bytes.size(), 1U,
                         static_cast<unsigned>(bytes.size()));
    if (branch) {
      element.last_i_type = OCSD_INSTR_BR_INDIRECT;
      element.last_instr_exec = *branch ? 1U : 0U;
    } else {
      element.last_instr_exec = lastExecuted ? 1U : 0U;
    }
    const auto before = rows.size();
    ASSERT_EQ(expand(element), EtmInstructionDecoder::ExpandResult::Complete);
    ASSERT_EQ(rows.size(), before + 1U);
    EXPECT_EQ(rows.back().execution, execution);
    EXPECT_EQ(rows.back().fields, (std::vector<std::pair<std::string, std::string>>{{"execution_basis", basis}}));
    pc += static_cast<std::uint32_t>(bytes.size());
  }

  void observe(ocsd_gen_trc_elem_t type, std::uint32_t number = 0U, bool marker = false)
  {
    ocsd_generic_trace_elem element{};
    element.elem_type = type;
    element.exception_number = number;
    element.excep_data_marker = marker ? 1U : 0U;
    decoder.observe(element);
  }

  void context(ocsd_ex_level level = ocsd_EL0,
               std::optional<std::uint32_t> contextId = std::nullopt,
               std::optional<std::uint32_t> vmid = std::nullopt)
  {
    ocsd_generic_trace_elem element{};
    element.elem_type = OCSD_GEN_TRC_ELEM_PE_CONTEXT;
    element.isa = ocsd_isa_thumb2;
    element.context.exception_level = level;
    element.context.el_valid = level == ocsd_EL_unknown ? 0U : 1U;
    element.context.security_level = ocsd_sec_secure;
    element.context.ctxt_id_valid = contextId ? 1U : 0U;
    element.context.context_id = contextId.value_or(0U);
    element.context.vmid_valid = vmid ? 1U : 0U;
    element.context.vmid = vmid.value_or(0U);
    decoder.observe(element);
  }

  CodeImageProvider image;
  EtmInstructionDecoder decoder;
  std::uint32_t pc = 0x1000U;
  std::vector<EtmTraceEvent> rows;

private:
  static std::string record(std::uint8_t type, std::uint16_t address, const Bytes& data)
  {
    Bytes bytes{static_cast<std::uint8_t>(data.size()), static_cast<std::uint8_t>(address >> 8U),
                static_cast<std::uint8_t>(address & 0xffU), type};
    bytes.insert(bytes.end(), data.begin(), data.end());
    unsigned sum = 0U;
    for (const auto byte : bytes) {
      sum += byte;
    }
    bytes.push_back(static_cast<std::uint8_t>((0U - sum) & 0xffU));
    std::ostringstream output;
    output << ':' << std::hex << std::setfill('0');
    for (const auto byte : bytes) {
      output << std::setw(2) << static_cast<unsigned>(byte);
    }
    return output.str() + '\n';
  }

  TemporaryTestPath m_root;
  unsigned m_nextFile = 0U;
};

TEST(CtraceUnitTests, testEtmInstructionRangeMixedWidthsAndOwnedOpcodes)
{
  EtmInstructionFixture fixture;
  fixture.load({0x00U, 0xbfU, 0x2dU, 0xe9U, 0xf0U, 0x41U, 0x70U, 0x47U}, 0x1000U);
  fixture.observe(OCSD_GEN_TRC_ELEM_EXCEPTION, 0xfU);
  auto range = EtmInstructionFixture::range(0x1000U, 0x1008U, 3U, 2U);
  range.last_i_type = OCSD_INSTR_BR_INDIRECT;
  ASSERT_EQ(fixture.expand(range), EtmInstructionDecoder::ExpandResult::Complete);
  ASSERT_EQ(fixture.rows.size(), 3U);
  EXPECT_EQ(fixture.rows[0].pc, 0x1000U);
  EXPECT_EQ(fixture.rows[0].value, 0xbf00U);
  EXPECT_EQ(fixture.rows[0].opcodeBytes, 2U);
  EXPECT_EQ(fixture.rows[1].pc, 0x1002U);
  EXPECT_EQ(fixture.rows[1].value, 0xe92d41f0U);
  EXPECT_EQ(fixture.rows[1].opcodeBytes, 4U);
  EXPECT_EQ(fixture.rows[2].pc, 0x1006U);
  for (const auto& row : fixture.rows) {
    EXPECT_EQ(row.packet, "INSTRUCTION");
    EXPECT_EQ(row.core, EtmCore::CortexM7);
    EXPECT_EQ(row.execution, "executed");
    EXPECT_FALSE(row.address);
    EXPECT_FALSE(row.exception);
    EXPECT_FALSE(row.packetSize);
    EXPECT_TRUE(row.packetBytes.empty());
  }
}

TEST(CtraceUnitTests, testEtmInstructionRangeCompleteThumb16AtImageEnd)
{
  EtmInstructionFixture fixture;
  fixture.expect({0x00U, 0xb1U}, "executed", "CBZ_CBNZ_comparison", false);
}

TEST(CtraceUnitTests, testEtmInstructionRangeRecognizesAllThumb32Prefixes)
{
  for (const auto prefix : EtmInstructionFixture::Bytes{0xe8U, 0xf0U, 0xf8U}) {
    EtmInstructionFixture fixture;
    fixture.load({0U, prefix, 0U, 0U}, 0x1000U);
    ASSERT_EQ(fixture.expand(EtmInstructionFixture::range(0x1000U, 0x1004U, 1U, 4U)),
              EtmInstructionDecoder::ExpandResult::Complete);
    ASSERT_EQ(fixture.rows.size(), 1U);
    EXPECT_EQ(fixture.rows.front().opcodeBytes, 4U);
  }
}

TEST(CtraceUnitTests, testEtmInstructionRangeMissingHalfwordAndThumb32AreUnavailable)
{
  for (const EtmInstructionFixture::Bytes& bytes : {
         EtmInstructionFixture::Bytes{}, {0x00U}, {0x00U, 0xf0U}, {0x00U, 0xf0U, 0x00U}}) {
    EtmInstructionFixture fixture;
    fixture.load(bytes, 0x1000U);
    EXPECT_EQ(fixture.expand(EtmInstructionFixture::range(0x1000U, 0x1004U, 1U, 4U)),
              EtmInstructionDecoder::ExpandResult::Unavailable);
    EXPECT_TRUE(fixture.rows.empty());
  }
}

TEST(CtraceUnitTests, testEtmInstructionRangeUnavailableSuffixEmitsNoPartialRange)
{
  EtmInstructionFixture fixture;
  fixture.load({0U, 0xbfU}, 0x1000U);
  fixture.load({0U, 0xbfU}, 0x1004U);
  EXPECT_EQ(fixture.expand(EtmInstructionFixture::range(0x1000U, 0x1006U, 3U, 2U)),
            EtmInstructionDecoder::ExpandResult::Unavailable);
  EXPECT_TRUE(fixture.rows.empty());
}

TEST(CtraceUnitTests, testEtmInstructionRangeAdjacentImagesCompleteOneThumb32)
{
  EtmInstructionFixture fixture;
  fixture.load({0x2dU, 0xe9U}, 0x1000U);
  fixture.load({0xf0U, 0x41U}, 0x1002U);
  EXPECT_EQ(fixture.expand(EtmInstructionFixture::range(0x1000U, 0x1004U, 1U, 4U)),
            EtmInstructionDecoder::ExpandResult::Complete);
  ASSERT_EQ(fixture.rows.size(), 1U);
  EXPECT_EQ(fixture.rows.front().value, 0xe92d41f0U);
}

TEST(CtraceUnitTests, testEtmInstructionRangeRejectsMalformedBoundsCountAndFinalSize)
{
  EtmInstructionFixture fixture;
  fixture.load({0U, 0xbfU, 0U, 0xbfU, 0U, 0xf0U, 0U, 0xf8U}, 0x1000U);
  const std::vector<ocsd_generic_trace_elem> invalid{
    EtmInstructionFixture::range(0x1000U, 0x1000U, 1U, 2U),
    EtmInstructionFixture::range(0x1001U, 0x1004U, 1U, 2U),
    EtmInstructionFixture::range(0x1000U, 0x1003U, 1U, 2U),
    EtmInstructionFixture::range(0x1000U, 0x1004U, 0U, 2U),
    EtmInstructionFixture::range(0x1000U, 0x1004U, 3U, 2U),
    EtmInstructionFixture::range(0x1000U, 0x1004U, 1U, 2U),
    EtmInstructionFixture::range(0x1000U, 0x1008U, 4U, 4U),
    EtmInstructionFixture::range(0x1000U, 0x1008U, 3U, 2U),
    EtmInstructionFixture::range(0x1000U, 0x1008U, 3U, 1U),
    EtmInstructionFixture::range(0x1004U, 0x1006U, 1U, 2U),
    EtmInstructionFixture::range(0xfffffffeU, 0x100000002ULL, 1U, 4U),
  };
  for (const auto& range : invalid) {
    EXPECT_THROW(fixture.expand(range), std::runtime_error);
    EXPECT_TRUE(fixture.rows.empty());
  }
}

TEST(CtraceUnitTests, testEtmInstructionRangeThumb32PrefixProvesInvalidShortRange)
{
  EtmInstructionFixture fixture;
  fixture.load({0x00U, 0xf0U}, 0x1000U);
  EXPECT_THROW(fixture.expand(EtmInstructionFixture::range(0x1000U, 0x1002U, 1U, 2U)), std::runtime_error);
  EXPECT_THROW(fixture.expand(EtmInstructionFixture::range(0x1000U, 0x1004U, 1U, 2U)), std::runtime_error);
  EXPECT_TRUE(fixture.rows.empty());
}

TEST(CtraceUnitTests, testEtmInstructionRangeKnownPrefixProvesCountMismatchBeforeImageGap)
{
  EtmInstructionFixture fixture;
  fixture.load({0x00U, 0xbfU}, 0x1000U);
  EXPECT_THROW(fixture.expand(EtmInstructionFixture::range(0x1000U, 0x1004U, 1U, 2U)), std::runtime_error);
  EXPECT_TRUE(fixture.rows.empty());
}

TEST(CtraceUnitTests, testEtmInstructionRangeLastAddressDoesNotWrap)
{
  EtmInstructionFixture fixture;
  fixture.load({0x00U, 0xbfU}, 0xfffffffeU);
  EXPECT_EQ(fixture.expand(EtmInstructionFixture::range(0xfffffffeU, 0x100000000ULL, 1U, 2U)),
            EtmInstructionDecoder::ExpandResult::Complete);
  ASSERT_EQ(fixture.rows.size(), 1U);
  EXPECT_EQ(fixture.rows.front().pc, 0xfffffffeU);
}

TEST(CtraceUnitTests, testEtmInstructionRangeUnsupportedIsaAndNonRangeAreErrors)
{
  EtmInstructionFixture fixture;
  auto range = EtmInstructionFixture::range(0x1000U, 0x1002U, 1U, 2U);
  range.isa = ocsd_isa_unknown;
  EXPECT_THROW(fixture.expand(range), std::runtime_error);
  range.isa = ocsd_isa_thumb2;
  range.elem_type = OCSD_GEN_TRC_ELEM_I_RANGE_NOPATH;
  EXPECT_THROW(fixture.expand(range), std::runtime_error);
  EXPECT_TRUE(fixture.rows.empty());
}

TEST(CtraceUnitTests, testEtmInstructionCbzCbnzCompareOnBothBranchOutcomes)
{
  for (const bool taken : {false, true}) {
    for (const auto opcode : EtmInstructionFixture::Bytes{0xb1U, 0xb9U}) {
      EtmInstructionFixture fixture;
      fixture.expect({0U, opcode}, "executed", "CBZ_CBNZ_comparison", taken);
      if (taken) {
        fixture.pc += 0x100U;
      }
      fixture.expect({0U, 0x46U}, "executed", "unpredicated_path");
    }
  }
}

TEST(CtraceUnitTests, testEtmInstructionConditionalBranchesUsePredicateOutcome)
{
  for (const EtmInstructionFixture::Bytes& bytes : {
         EtmInstructionFixture::Bytes{0x27U, 0xd1U}, {0x00U, 0xf0U, 0x00U, 0x80U}}) {
    for (const bool taken : {false, true}) {
      EtmInstructionFixture fixture;
      fixture.expect(bytes, taken ? "executed" : "not_executed", "conditional_branch_predicate", taken);
      if (taken) {
        fixture.pc += 0x100U;
      }
      fixture.expect({0U, 0x46U}, "executed", "unpredicated_path");
    }
  }
}

TEST(CtraceUnitTests, testEtmInstructionMissingConditionalBranchOutcomeStaysUnknown)
{
  EtmInstructionFixture fixture;
  fixture.expect({0x27U, 0xd1U}, "unknown", "missing_branch_outcome");
}

TEST(CtraceUnitTests, testEtmInstructionItLastExecutedFlagDoesNotProvePredicate)
{
  EtmInstructionFixture fixture;
  fixture.expect({0x08U, 0xbfU}, "executed", "IT_instruction");
  fixture.expect({0U, 0x46U}, "unknown", "IT_predicate_not_traced", std::nullopt, true);
  fixture.expect({0U, 0x46U}, "executed", "unpredicated_path");
  fixture.expect({0U, 0x46U}, "unknown", "nonbranch_last_flag_unqualified", std::nullopt, false);
}

TEST(CtraceUnitTests, testEtmInstructionItBlockWidthsAndFailedBranch)
{
  EtmInstructionFixture fixture;
  fixture.expect({0x0cU, 0xbfU}, "executed", "IT_instruction");
  fixture.expect({0x2dU, 0xe9U, 0xf0U, 0x41U}, "unknown", "IT_predicate_not_traced");
  fixture.expect({0x70U, 0x47U}, "not_executed", "IT_branch_predicate_failed", false);
  fixture.expect({0U, 0x46U}, "executed", "unpredicated_path");
}

TEST(CtraceUnitTests, testEtmInstructionFourSlotItBlockAndUnknownInitialState)
{
  EtmInstructionFixture fixture;
  for (unsigned index = 0U; index < 4U; ++index) {
    fixture.expect({0U, 0x46U}, "unknown", "IT_state_unavailable");
  }
  fixture.expect({0U, 0x46U}, "executed", "unpredicated_path");
  fixture.expect({0x01U, 0xbfU}, "executed", "IT_instruction");
  for (unsigned index = 0U; index < 4U; ++index) {
    fixture.expect({0U, 0x46U}, "unknown", "IT_predicate_not_traced");
  }
  fixture.expect({0U, 0x46U}, "executed", "unpredicated_path");
}

TEST(CtraceUnitTests, testEtmInstructionUnknownUntakenIndirectBranchStaysUnknown)
{
  EtmInstructionFixture fixture;
  fixture.expect({0x70U, 0x47U}, "unknown", "branch_predicate_context_unavailable", false);
}

TEST(CtraceUnitTests, testEtmInstructionOrdinaryTakenBranchesClearItState)
{
  for (const EtmInstructionFixture::Bytes& bytes : {
         EtmInstructionFixture::Bytes{0x80U, 0x47U}, {0x70U, 0x47U}, {0x70U, 0xbdU},
         {0x00U, 0xf0U, 0x00U, 0xf8U}}) {
    EtmInstructionFixture fixture;
    fixture.expect({0x01U, 0xbfU}, "executed", "IT_instruction");
    fixture.expect(bytes, "executed", "branch_taken", true);
    fixture.pc += 0x100U;
    fixture.expect({0U, 0x46U}, "executed", "unpredicated_path");
  }
}

TEST(CtraceUnitTests, testEtmInstructionExceptionEntryAndHandlerContextClearItState)
{
  EtmInstructionFixture fixture;
  fixture.context();
  fixture.expect({0x01U, 0xbfU}, "executed", "IT_instruction");
  fixture.observe(OCSD_GEN_TRC_ELEM_EXCEPTION, 0xfU);
  fixture.context(ocsd_EL3);
  fixture.pc += 0x100U;
  fixture.expect({0x01U, 0xb5U}, "executed", "unpredicated_path");
}

TEST(CtraceUnitTests, testEtmInstructionExceptionReturnRestoresUnknownItState)
{
  EtmInstructionFixture fixture;
  fixture.context(ocsd_EL3);
  fixture.expect({0x70U, 0x47U}, "executed", "branch_taken", true);
  fixture.observe(OCSD_GEN_TRC_ELEM_EXCEPTION_RET);
  fixture.context();
  fixture.pc += 0x100U;
  fixture.expect({0U, 0x46U}, "unknown", "IT_state_unavailable");
  fixture.context();
  fixture.expect({0U, 0x46U}, "unknown", "IT_state_unavailable");
}

TEST(CtraceUnitTests, testEtmInstructionDebugLazyFpLockupAndMarkerPreserveItState)
{
  for (const auto raw : {0x18U, 0x19U, 0x1aU, 0x7U}) {
    EtmInstructionFixture fixture;
    fixture.expect({0x08U, 0xbfU}, "executed", "IT_instruction");
    fixture.observe(OCSD_GEN_TRC_ELEM_EXCEPTION, raw);
    fixture.expect({0U, 0x46U}, "unknown", "IT_predicate_not_traced");
  }
  EtmInstructionFixture fixture;
  fixture.expect({0x08U, 0xbfU}, "executed", "IT_instruction");
  fixture.observe(OCSD_GEN_TRC_ELEM_EXCEPTION, 0xfU, true);
  fixture.expect({0U, 0x46U}, "unknown", "IT_predicate_not_traced");
}

TEST(CtraceUnitTests, testEtmInstructionRepeatedContextAndOmittedIdsPreserveKnowledge)
{
  EtmInstructionFixture fixture;
  fixture.context(ocsd_EL0, 7U, 5U);
  fixture.expect({0x0cU, 0xbfU}, "executed", "IT_instruction");
  fixture.context();
  fixture.expect({0U, 0x46U}, "unknown", "IT_predicate_not_traced");
  fixture.context(ocsd_EL0, 7U, 5U);
  fixture.expect({0x70U, 0x47U}, "not_executed", "IT_branch_predicate_failed", false);
  fixture.expect({0U, 0x46U}, "executed", "unpredicated_path");
  fixture.context(ocsd_EL0, 0U);
  fixture.expect({0U, 0x46U}, "unknown", "IT_state_unavailable");
}

TEST(CtraceUnitTests, testEtmInstructionUnknownIdsAreNotInventedAsZero)
{
  EtmInstructionFixture fixture;
  fixture.context();
  fixture.expect({0U, 0xb1U}, "executed", "CBZ_CBNZ_comparison", false);
  fixture.context();
  fixture.expect({0U, 0x46U}, "executed", "unpredicated_path");
  fixture.context(ocsd_EL0, 0U, 0U);
  fixture.expect({0U, 0x46U}, "unknown", "IT_state_unavailable");
}

TEST(CtraceUnitTests, testEtmInstructionPeriodicContextPreservesBranchTargetState)
{
  EtmInstructionFixture fixture;
  fixture.context(ocsd_EL3);
  fixture.expect({0x00U, 0xf0U, 0x00U, 0xf8U}, "executed", "branch_taken", true);
  fixture.context(ocsd_EL3);
  fixture.pc += 0x100U;
  fixture.expect({0U, 0x46U}, "executed", "unpredicated_path");
  fixture.context(ocsd_EL0);
  fixture.expect({0U, 0x46U}, "unknown", "IT_state_unavailable");
}

TEST(CtraceUnitTests, testEtmInstructionGapsAndUnexpectedPcChangesInvalidateState)
{
  for (const auto type : {OCSD_GEN_TRC_ELEM_UNKNOWN, OCSD_GEN_TRC_ELEM_NO_SYNC,
                          OCSD_GEN_TRC_ELEM_TRACE_ON, OCSD_GEN_TRC_ELEM_ADDR_NACC,
                          OCSD_GEN_TRC_ELEM_ADDR_UNKNOWN, OCSD_GEN_TRC_ELEM_I_RANGE_NOPATH}) {
    EtmInstructionFixture fixture;
    fixture.expect({0U, 0xb1U}, "executed", "CBZ_CBNZ_comparison", false);
    fixture.observe(type);
    fixture.expect({0U, 0x46U}, "unknown", "IT_state_unavailable");
  }
  EtmInstructionFixture fixture;
  fixture.expect({0U, 0xb1U}, "executed", "CBZ_CBNZ_comparison", false);
  fixture.pc += 0x100U;
  fixture.expect({0U, 0x46U}, "unknown", "IT_state_unavailable");
}

TEST(CtraceUnitTests, testEtmInstructionUnavailableRangeInvalidatesPredicateKnowledge)
{
  EtmInstructionFixture fixture;
  fixture.expect({0U, 0xb1U}, "executed", "CBZ_CBNZ_comparison", false);
  ASSERT_EQ(fixture.expand(EtmInstructionFixture::range(fixture.pc, fixture.pc + 2U, 1U, 2U)),
            EtmInstructionDecoder::ExpandResult::Unavailable);
  fixture.expect({0U, 0x46U}, "unknown", "IT_state_unavailable");
}

TEST(CtraceUnitTests, testEtmInstructionNonControlEventsPreserveItState)
{
  EtmInstructionFixture fixture;
  fixture.expect({0x08U, 0xbfU}, "executed", "IT_instruction");
  for (const auto type : {OCSD_GEN_TRC_ELEM_TIMESTAMP, OCSD_GEN_TRC_ELEM_CYCLE_COUNT,
                          OCSD_GEN_TRC_ELEM_EVENT, OCSD_GEN_TRC_ELEM_EO_TRACE}) {
    fixture.observe(type);
  }
  fixture.expect({0U, 0x46U}, "unknown", "IT_predicate_not_traced");
}

TEST(CtraceUnitTests, testEtmInstructionM4UsesResolvedAtomAndCbzException)
{
  EtmInstructionFixture fixture(EtmCore::CortexM4);
  fixture.expect({0U, 0x46U}, "executed", "etmv3_atom_predicate");
  fixture.expect({0U, 0x46U}, "not_executed", "etmv3_atom_predicate", std::nullopt, false);
  fixture.expect({0x27U, 0xd1U}, "not_executed", "etmv3_atom_predicate", false);
  fixture.expect({0U, 0xb1U}, "executed", "CBZ_CBNZ_comparison", false);
  fixture.expect({0U, 0xb9U}, "executed", "CBZ_CBNZ_comparison", true);
  EXPECT_EQ(fixture.rows.back().core, EtmCore::CortexM4);
}

TEST(CtraceUnitTests, testEtmInstructionUnqualifiedM7ControlNeverClaimsPredication)
{
  for (const auto control : {std::optional<std::uint32_t>{}, std::optional<std::uint32_t>{0x100U},
                             std::optional<std::uint32_t>{0x700U}}) {
    EtmInstructionFixture fixture(EtmCore::CortexM7, control);
    fixture.observe(OCSD_GEN_TRC_ELEM_EXCEPTION, 0xfU);
    fixture.expect({0U, 0xb1U}, "unknown", "predicate_analysis_profile_unqualified", false);
  }
}

TEST(CtraceUnitTests, testEtmInstructionFixedWidthIsaKeepsBytesButIsUnqualified)
{
  for (const auto isa : {ocsd_isa_arm, ocsd_isa_aarch64}) {
    EtmInstructionFixture fixture;
    fixture.load({0x12U, 0x34U, 0x56U, 0x78U}, 0x1000U);
    auto range = EtmInstructionFixture::range(0x1000U, 0x1004U, 1U, 4U);
    range.isa = isa;
    ASSERT_EQ(fixture.expand(range), EtmInstructionDecoder::ExpandResult::Complete);
    ASSERT_EQ(fixture.rows.size(), 1U);
    EXPECT_EQ(fixture.rows.front().value, 0x78563412U);
    EXPECT_EQ(fixture.rows.front().execution, "unknown");
    EXPECT_EQ(fixture.rows.front().fields.front().second, "predicate_analysis_profile_unqualified");
  }
}

TEST(CtraceUnitTests, testEtmInstructionIndependentSourcesDoNotShareItState)
{
  EtmInstructionFixture first;
  EtmInstructionFixture second;
  first.expect({0x08U, 0xbfU}, "executed", "IT_instruction");
  second.expect({0U, 0xb1U}, "executed", "CBZ_CBNZ_comparison", false);
  first.expect({0U, 0x46U}, "unknown", "IT_predicate_not_traced");
  second.expect({0U, 0x46U}, "executed", "unpredicated_path");
}

TEST(CtraceUnitTests, testEtmInstructionRejectsImageMutationInsideOutputCallback)
{
  EtmInstructionFixture fixture;
  fixture.load({0U, 0xbfU, 0U, 0xbfU}, 0x1000U);
  const auto range = EtmInstructionFixture::range(0x1000U, 0x1004U, 2U, 2U);
  // The callback deliberately violates the immutable-image contract. Guard the
  // second read instead of dereferencing a missing instruction or inventing a PC.
  EXPECT_THROW(fixture.decoder.expand(range, [&](EtmTraceEvent event) {
    fixture.rows.push_back(std::move(event));
    fixture.image = CodeImageProvider{};
  }), std::runtime_error);
  ASSERT_EQ(fixture.rows.size(), 1U);
  EXPECT_EQ(fixture.rows.front().pc, 0x1000U);
}
