/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "TestPlatform.h"

#include <gtest/gtest.h>

#include "common/ocsd_error_logger.h"
#include "i_dec/trc_i_decode.h"
#include "opencsd/etmv4/trc_pkt_decode_etmv4i.h"
#include "opencsd/etmv4/trc_pkt_proc_etmv4i.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

/** @brief Exercises actual ETMv4 packet consumers with counted, unpadded instruction reads. */
class OpenCsdRangeLimitDecoder final : public ITrcGenElemIn, public ITargetMemAccess, public IInstrDecode {
public:
  enum class Consumer { Atom, Exception, Q };
  using Bytes = std::vector<std::uint8_t>;

  class ErrorLog final : public ocsdDefaultErrorLogger {
  public:
    ErrorLog() { initErrorLogger(OCSD_ERR_SEV_INFO); }
    void LogError(ocsd_hndl_err_log_t, const ocsdError* error) override { errors.push_back(*error); }
    std::vector<ocsdError> errors;
  };

  explicit OpenCsdRangeLimitDecoder(bool haltOnError = true)
  {
    if (haltOnError) {
      m_decoder.setComponentOpMode(OCSD_OPFLG_PKTDEC_HALT_BAD_PKTS | OCSD_OPFLG_PKTDEC_ERROR_BAD_PKTS);
    }
    ocsd_etmv4_cfg registers{};
    registers.arch_ver = ARCH_V7;
    registers.core_prof = profile_CortexM;
    registers.reg_idr0 = 0x080186e1U; // Include Q-packet support.
    registers.reg_idr1 = 0x4100f401U;
    registers.reg_idr2 = 4U;
    registers.reg_idr8 = 1U;
    registers.reg_configr = 1U;
    registers.reg_traceidr = TraceId;
    const EtmV4Config config(&registers);
    require(m_processor.setProtocolConfig(&config) == OCSD_OK);
    require(m_decoder.setProtocolConfig(&config) == OCSD_OK);
    require(m_processor.getPacketOutAttachPt()->attach(&m_decoder) == OCSD_OK);
    require(m_processor.getErrorLogAttachPt()->attach(&m_errors) == OCSD_OK);
    require(m_decoder.getErrorLogAttachPt()->attach(&m_errors) == OCSD_OK);
    require(m_decoder.getTraceElemOutAttachPt()->attach(this) == OCSD_OK);
    require(m_decoder.getMemoryAccessAttachPt()->attach(this) == OCSD_OK);
    require(m_decoder.getInstrDecodeAttachPt()->attach(this) == OCSD_OK);
  }

  void image(unsigned instructions, bool lastIsBranch)
  {
    m_image.clear();
    for (unsigned n = 0U; n < instructions; ++n) {
      const bool branch = lastIsBranch && n + 1U == instructions;
      m_image.insert(m_image.end(), {static_cast<std::uint8_t>(branch ? 0x70U : 0x00U),
                                     static_cast<std::uint8_t>(branch ? 0x47U : 0xbfU)});
    }
  }

  static Bytes synchronization()
  {
    // A-Sync; Trace Info; full Thumb address and context at 0x1000.
    return {0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0x80U,
            0x01U, 0x01U, 0U, 0x83U, 0U, 0x10U, 0U, 0U, 0x03U};
  }

  static Bytes packet(Consumer consumer, unsigned instructions)
  {
    Bytes bytes;
    const auto endAddress = CodeAddress + 2U * instructions;
    if (consumer == Consumer::Atom) {
      bytes = {0xf7U}; // One E atom.
    } else {
      if (consumer == Consumer::Exception) {
        bytes = {0x06U, 0x02U, 0x9bU}; // Exception 1, preferred return address follows.
      } else {
        bytes = {0xabU}; // Q with full IS1 continuation address and instruction count.
      }
      bytes.push_back(static_cast<std::uint8_t>(endAddress >> 1U));
      bytes.push_back(static_cast<std::uint8_t>(endAddress >> 8U));
      bytes.push_back(static_cast<std::uint8_t>(endAddress >> 16U));
      bytes.push_back(static_cast<std::uint8_t>(endAddress >> 24U));
      if (consumer == Consumer::Q) {
        require(instructions < 128U);
        bytes.push_back(static_cast<std::uint8_t>(instructions));
      }
    }
    bytes.insert(bytes.end(), {0x2dU, 0x01U}); // Commit the P0 element.
    return bytes;
  }

  ocsd_datapath_resp_t feed(Consumer consumer, unsigned instructions, std::uint32_t chunkSize = 65536U)
  {
    auto bytes = synchronization();
    const auto suffix = packet(consumer, instructions);
    bytes.insert(bytes.end(), suffix.begin(), suffix.end());
    return feedBytes(bytes, chunkSize);
  }

  ocsd_datapath_resp_t feedBytes(const Bytes& bytes, std::uint32_t chunkSize = 65536U)
  {
    std::uint32_t offset = 0U;
    ocsd_datapath_resp_t response = OCSD_RESP_CONT;
    while (offset < bytes.size() && OCSD_DATA_RESP_IS_CONT(response)) {
      const auto size = std::min(chunkSize, static_cast<std::uint32_t>(bytes.size()) - offset);
      std::uint32_t consumed = 0U;
      response = m_processor.TraceDataIn(OCSD_OP_DATA, m_position, size, bytes.data() + offset, &consumed);
      require(consumed > 0U && consumed <= size);
      offset += consumed;
      m_position += consumed;
    }
    return response;
  }

  void reset()
  {
    require(m_processor.TraceDataIn(OCSD_OP_RESET, m_position, 0U, nullptr, nullptr) == OCSD_RESP_CONT);
  }

  ocsd_datapath_resp_t TraceElemIn(ocsd_trc_index_t, std::uint8_t, const OcsdTraceElement& element) override
  {
    elements.push_back(element);
    return OCSD_RESP_CONT;
  }

  ocsd_err_t ReadTargetMemory(ocsd_vaddr_t address, std::uint8_t, ocsd_mem_space_acc_t,
                            std::uint32_t* size, std::uint8_t* output) override
  {
    ++memoryCalls;
    if (address >= faultAddress && memoryError != OCSD_OK) {
      return memoryError;
    }
    if (address < CodeAddress || address - CodeAddress >= m_image.size()) {
      *size = 0U;
    } else {
      const auto offset = static_cast<std::size_t>(address - CodeAddress);
      *size = static_cast<std::uint32_t>(std::min<std::size_t>(*size, m_image.size() - offset));
      std::copy_n(m_image.data() + offset, *size, output);
    }
    return OCSD_OK;
  }

  void InvalidateMemAccCache(std::uint8_t) override {}

  ocsd_err_t DecodeInstruction(ocsd_instr_info* instruction) override
  {
    ++instructionCalls;
    return instruction->instr_addr >= faultAddress && instructionError != OCSD_OK
               ? instructionError : m_instructionDecoder.DecodeInstruction(instruction);
  }

  std::vector<ocsd_generic_trace_elem> elementsOfType(ocsd_gen_trc_elem_t type) const
  {
    std::vector<ocsd_generic_trace_elem> matches;
    std::copy_if(elements.begin(), elements.end(), std::back_inserter(matches), [type](const auto& element) {
      return element.elem_type == type;
    });
    return matches;
  }

  void expectError(Consumer consumer, ocsd_err_t code, ocsd_err_severity_t severity = OCSD_ERR_SEV_ERROR) const
  {
    ASSERT_EQ(m_errors.errors.size(), 1U);
    const auto& error = m_errors.errors.front();
    EXPECT_EQ(error.getErrorCode(), code);
    EXPECT_EQ(error.getErrorSeverity(), severity);
    EXPECT_EQ(error.getErrorIndex(), 21U);
    EXPECT_EQ(error.getErrorChanID(), TraceId);
    const auto message = consumer == Consumer::Atom ? "processing atom packet."
                       : consumer == Consumer::Exception ? "processing exception packet." : "processing Q packet";
    EXPECT_NE(error.getMessage().find(message), std::string::npos);
  }

  const std::vector<ocsdError>& errors() const { return m_errors.errors; }

  static constexpr std::uint8_t TraceId = 6U;
  static constexpr ocsd_vaddr_t CodeAddress = 0x1000U;
  ocsd_vaddr_t faultAddress = std::numeric_limits<ocsd_vaddr_t>::max();
  ocsd_err_t memoryError = OCSD_OK;
  ocsd_err_t instructionError = OCSD_OK;
  unsigned memoryCalls = 0U;
  unsigned instructionCalls = 0U;
  std::vector<ocsd_generic_trace_elem> elements;

private:
  static void require(bool condition)
  {
    if (!condition) {
      throw std::runtime_error("OpenCSD range-limit test setup or feed failed");
    }
  }

  Bytes m_image;
  ocsd_trc_index_t m_position = 0U;
  ErrorLog m_errors;
  TrcIDecode m_instructionDecoder;
  TrcPktDecodeEtmV4I m_decoder;
  TrcPktProcEtmV4I m_processor;
};

TEST(CtraceUnitTests, testOpenCsdInstructionRangeLimitStopsBeforeTheNextReadAndDiscardsPartialOutput)
{
  TestPlatform::withEnvironmentVariable(OCSD_ENV_INSTR_RANGE_LIMIT, "3", [] {
    using Decoder = OpenCsdRangeLimitDecoder;
    for (const auto consumer : {Decoder::Consumer::Atom, Decoder::Consumer::Exception, Decoder::Consumer::Q}) {
      for (const auto chunk : {1U, 65536U}) {
        SCOPED_TRACE(static_cast<int>(consumer));
        SCOPED_TRACE(chunk);
        Decoder decoder;
        decoder.image(4U, consumer == Decoder::Consumer::Atom);
        // A distinct error at the forbidden fourth read must not replace the range-limit error.
        decoder.faultAddress = Decoder::CodeAddress + 6U;
        decoder.memoryError = OCSD_ERR_MEM_ACC_BAD_LEN;
        EXPECT_EQ(decoder.feed(consumer, 4U, chunk), OCSD_RESP_FATAL_INVALID_DATA);
        EXPECT_EQ(decoder.memoryCalls, 3U);
        EXPECT_EQ(decoder.instructionCalls, 3U);
        EXPECT_TRUE(decoder.elementsOfType(OCSD_GEN_TRC_ELEM_INSTR_RANGE).empty());
        EXPECT_TRUE(decoder.elementsOfType(OCSD_GEN_TRC_ELEM_I_RANGE_NOPATH).empty());
        EXPECT_TRUE(decoder.elementsOfType(OCSD_GEN_TRC_ELEM_ADDR_NACC).empty());
        EXPECT_TRUE(decoder.elementsOfType(OCSD_GEN_TRC_ELEM_EXCEPTION).empty());
        decoder.expectError(consumer, OCSD_ERR_I_RANGE_LIMIT_OVERRUN);
      }
    }
  });
}

TEST(CtraceUnitTests, testOpenCsdInstructionRangeLimitAllowsAnExactlyCompleteRange)
{
  TestPlatform::withEnvironmentVariable(OCSD_ENV_INSTR_RANGE_LIMIT, "3", [] {
    using Decoder = OpenCsdRangeLimitDecoder;
    for (const auto consumer : {Decoder::Consumer::Atom, Decoder::Consumer::Exception, Decoder::Consumer::Q}) {
      SCOPED_TRACE(static_cast<int>(consumer));
      Decoder decoder;
      decoder.image(3U, consumer == Decoder::Consumer::Atom);
      EXPECT_EQ(decoder.feed(consumer, 3U), OCSD_RESP_CONT);
      EXPECT_EQ(decoder.memoryCalls, 3U);
      EXPECT_EQ(decoder.instructionCalls, 3U);
      EXPECT_TRUE(decoder.errors().empty());
      const auto ranges = decoder.elementsOfType(OCSD_GEN_TRC_ELEM_INSTR_RANGE);
      ASSERT_EQ(ranges.size(), 1U);
      EXPECT_EQ(ranges.front().st_addr, Decoder::CodeAddress);
      EXPECT_EQ(ranges.front().en_addr, Decoder::CodeAddress + 6U);
      EXPECT_EQ(ranges.front().num_instr_range, 3U);
      EXPECT_EQ(decoder.elementsOfType(OCSD_GEN_TRC_ELEM_EXCEPTION).size(),
                consumer == Decoder::Consumer::Exception ? 1U : 0U);
    }
  });
}

TEST(CtraceUnitTests, testOpenCsdInstructionRangeLimitRemainsAnOptIn)
{
  for (const auto value : {std::optional<std::string_view>{}, std::optional<std::string_view>{"0"}}) {
    TestPlatform::withEnvironmentVariable(OCSD_ENV_INSTR_RANGE_LIMIT, value, [] {
      OpenCsdRangeLimitDecoder decoder;
      decoder.image(5U, true);
      EXPECT_EQ(decoder.feed(OpenCsdRangeLimitDecoder::Consumer::Atom, 5U), OCSD_RESP_CONT);
      EXPECT_EQ(decoder.memoryCalls, 5U);
      EXPECT_TRUE(decoder.errors().empty());
      const auto ranges = decoder.elementsOfType(OCSD_GEN_TRC_ELEM_INSTR_RANGE);
      ASSERT_EQ(ranges.size(), 1U);
      EXPECT_EQ(ranges.front().num_instr_range, 5U);
    });
  }
}

TEST(CtraceUnitTests, testOpenCsdInstructionRangeLimitPreservesEarlierConsumerErrorsAndSeverity)
{
  TestPlatform::withEnvironmentVariable(OCSD_ENV_INSTR_RANGE_LIMIT, "3", [] {
    using Decoder = OpenCsdRangeLimitDecoder;
    for (const auto consumer : {Decoder::Consumer::Atom, Decoder::Consumer::Exception, Decoder::Consumer::Q}) {
      for (const auto code : {OCSD_ERR_MEM_ACC_BAD_LEN, OCSD_ERR_INVALID_OPCODE, OCSD_ERR_UNSUPPORTED_ISA}) {
        SCOPED_TRACE(static_cast<int>(consumer));
        SCOPED_TRACE(code);
        Decoder decoder;
        decoder.image(4U, false);
        decoder.faultAddress = Decoder::CodeAddress + 2U;
        if (code == OCSD_ERR_MEM_ACC_BAD_LEN) {
          decoder.memoryError = code;
        } else {
          decoder.instructionError = code;
        }
        const bool warning = code == OCSD_ERR_UNSUPPORTED_ISA && consumer != Decoder::Consumer::Q;
        const auto response = warning && consumer == Decoder::Consumer::Atom ? OCSD_RESP_CONT
                                                                           : OCSD_RESP_FATAL_INVALID_DATA;
        EXPECT_EQ(decoder.feed(consumer, 4U), response);
        EXPECT_EQ(decoder.memoryCalls, 2U);
        EXPECT_EQ(decoder.instructionCalls, code == OCSD_ERR_MEM_ACC_BAD_LEN ? 1U : 2U);
        EXPECT_TRUE(decoder.elementsOfType(OCSD_GEN_TRC_ELEM_INSTR_RANGE).empty());
        EXPECT_TRUE(decoder.elementsOfType(OCSD_GEN_TRC_ELEM_I_RANGE_NOPATH).empty());
        decoder.expectError(consumer, code, warning ? OCSD_ERR_SEV_WARN : OCSD_ERR_SEV_ERROR);
      }
    }
  });
}

TEST(CtraceUnitTests, testOpenCsdInstructionRangeLimitRetainsNormalQBranchFallback)
{
  TestPlatform::withEnvironmentVariable(OCSD_ENV_INSTR_RANGE_LIMIT, "3", [] {
    OpenCsdRangeLimitDecoder decoder;
    decoder.image(2U, true);
    EXPECT_EQ(decoder.feed(OpenCsdRangeLimitDecoder::Consumer::Q, 5U), OCSD_RESP_CONT);
    EXPECT_EQ(decoder.memoryCalls, 2U);
    EXPECT_TRUE(decoder.errors().empty());
    EXPECT_TRUE(decoder.elementsOfType(OCSD_GEN_TRC_ELEM_INSTR_RANGE).empty());
    const auto unknown = decoder.elementsOfType(OCSD_GEN_TRC_ELEM_I_RANGE_NOPATH);
    ASSERT_EQ(unknown.size(), 1U);
    EXPECT_EQ(unknown.front().num_instr_range, 5U);
  });
}

TEST(CtraceUnitTests, testOpenCsdInstructionRangeLimitAllowsRecoveryAfterResetAndCompleteSynchronization)
{
  TestPlatform::withEnvironmentVariable(OCSD_ENV_INSTR_RANGE_LIMIT, "3", [] {
    OpenCsdRangeLimitDecoder decoder;
    decoder.image(4U, true);
    EXPECT_EQ(decoder.feed(OpenCsdRangeLimitDecoder::Consumer::Atom, 4U), OCSD_RESP_FATAL_INVALID_DATA);
    decoder.expectError(OpenCsdRangeLimitDecoder::Consumer::Atom, OCSD_ERR_I_RANGE_LIMIT_OVERRUN);
    EXPECT_TRUE(decoder.elementsOfType(OCSD_GEN_TRC_ELEM_INSTR_RANGE).empty());
    decoder.reset();
    decoder.image(1U, true);
    // An atom alone cannot resume the discarded address/context after reset.
    EXPECT_EQ(decoder.feedBytes(OpenCsdRangeLimitDecoder::packet(OpenCsdRangeLimitDecoder::Consumer::Atom, 1U)),
              OCSD_RESP_CONT);
    EXPECT_EQ(decoder.memoryCalls, 3U);
    EXPECT_EQ(decoder.feed(OpenCsdRangeLimitDecoder::Consumer::Atom, 1U), OCSD_RESP_CONT);
    EXPECT_EQ(decoder.memoryCalls, 4U);
    ASSERT_EQ(decoder.errors().size(), 1U);
    const auto ranges = decoder.elementsOfType(OCSD_GEN_TRC_ELEM_INSTR_RANGE);
    ASSERT_EQ(ranges.size(), 1U);
    EXPECT_EQ(ranges.front().st_addr, OpenCsdRangeLimitDecoder::CodeAddress);
    EXPECT_EQ(ranges.front().num_instr_range, 1U);
  });
}

TEST(CtraceUnitTests, testOpenCsdInstructionRangeLimitRetainsNativeResetMode)
{
  TestPlatform::withEnvironmentVariable(OCSD_ENV_INSTR_RANGE_LIMIT, "3", [] {
    OpenCsdRangeLimitDecoder decoder(false);
    decoder.image(4U, true);
    EXPECT_EQ(decoder.feed(OpenCsdRangeLimitDecoder::Consumer::Atom, 4U), OCSD_RESP_CONT);
    EXPECT_EQ(decoder.memoryCalls, 3U);
    decoder.expectError(OpenCsdRangeLimitDecoder::Consumer::Atom, OCSD_ERR_I_RANGE_LIMIT_OVERRUN);
    EXPECT_TRUE(decoder.elementsOfType(OCSD_GEN_TRC_ELEM_INSTR_RANGE).empty());
  });
}
