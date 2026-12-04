/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include <gtest/gtest.h>

#include "common/ocsd_dcd_mngr.h"
#include "common/ocsd_dcd_tree.h"
#include "common/ocsd_error_logger.h"
#include "i_dec/trc_i_decode.h"
#include "opencsd/etmv3/trc_pkt_decode_etmv3.h"
#include "opencsd/etmv3/trc_pkt_proc_etmv3.h"
#include "opencsd/etmv4/trc_cmp_cfg_etmv4.h"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <stdexcept>
#include <vector>

/** @brief Exercises real ETMv3 decoding with independently failing memory/instruction interfaces. */
class OpenCsdAtomErrorDecoder final : public ITrcGenElemIn, public ITargetMemAccess, public IInstrDecode {
public:
  class ErrorLog final : public ocsdDefaultErrorLogger {
  public:
    ErrorLog() { initErrorLogger(OCSD_ERR_SEV_INFO); }
    void LogError(ocsd_hndl_err_log_t, const ocsdError* error) override { errors.push_back(*error); }
    std::vector<ocsdError> errors;
  };

  OpenCsdAtomErrorDecoder()
  {
    const auto config = configuration();
    require(m_processor.setProtocolConfig(&config) == OCSD_OK);
    require(m_decoder.setProtocolConfig(&config) == OCSD_OK);
    require(m_processor.getPacketOutAttachPt()->attach(&m_decoder) == OCSD_OK);
    require(m_decoder.getTraceElemOutAttachPt()->attach(this) == OCSD_OK);
    require(m_decoder.getMemoryAccessAttachPt()->attach(this) == OCSD_OK);
    require(m_decoder.getInstrDecodeAttachPt()->attach(this) == OCSD_OK);
    require(m_decoder.getErrorLogAttachPt()->attach(&m_errors) == OCSD_OK);
  }

  static EtmV3Config configuration()
  {
    ocsd_etmv3_cfg registers{};
    registers.arch_ver = ARCH_V7;
    registers.core_prof = profile_CortexM;
    registers.reg_idr = 0x4114f250U;
    registers.reg_ctrl = 0x810U;
    registers.reg_ccer = 0x18541800U;
    registers.reg_trc_id = 6U;
    return EtmV3Config(&registers);
  }

  ocsd_datapath_resp_t feed(std::initializer_list<std::uint8_t> suffix, std::uint32_t chunkSize = 65536U)
  {
    // A-Sync and I-Sync establish Thumb address 0x1000; the first atom packet starts at index 12.
    std::vector<std::uint8_t> bytes{0U, 0U, 0U, 0U, 0U, 0x80U, 0x08U, 0x20U, 0x01U, 0x10U, 0U, 0U};
    bytes.insert(bytes.end(), suffix);
    ocsd_datapath_resp_t response = OCSD_RESP_CONT;
    std::uint32_t position = 0U;
    while (position < bytes.size() && OCSD_DATA_RESP_IS_CONT(response)) {
      const auto size = std::min(chunkSize, static_cast<std::uint32_t>(bytes.size()) - position);
      std::uint32_t consumed = 0U;
      response = m_processor.TraceDataIn(OCSD_OP_DATA, position, size, bytes.data() + position, &consumed);
      require(consumed <= size && consumed != 0U);
      position += consumed;
    }
    return response;
  }

  ocsd_datapath_resp_t TraceElemIn(ocsd_trc_index_t, std::uint8_t, const OcsdTraceElement& value) override
  {
    elements.push_back(value);
    return OCSD_RESP_CONT;
  }

  ocsd_err_t ReadTargetMemory(ocsd_vaddr_t address, std::uint8_t, ocsd_mem_space_acc_t,
                            std::uint32_t* size, std::uint8_t* output) override
  {
    ++memoryCalls;
    if (address >= faultAddress && memoryError != OCSD_OK) {
      return memoryError;
    }
    if (missingMemory) {
      *size = 0U;
    } else {
      for (std::uint32_t n = 0U; n < *size; ++n) {
        output[n] = (n & 1U) == 0U ? 0x00U : 0xbfU;
      }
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

  const std::vector<ocsdError>& errors() const { return m_errors.errors; }

  std::size_t count(ocsd_gen_trc_elem_t type) const
  {
    return static_cast<std::size_t>(std::count_if(elements.begin(), elements.end(), [type](const auto& element) {
      return element.elem_type == type;
    }));
  }

  ocsd_vaddr_t faultAddress = 0x1000U;
  ocsd_err_t memoryError = OCSD_OK;
  ocsd_err_t instructionError = OCSD_OK;
  bool missingMemory = false;
  unsigned memoryCalls = 0U;
  unsigned instructionCalls = 0U;
  std::vector<ocsd_generic_trace_elem> elements;

private:
  static void require(bool condition)
  {
    if (!condition) {
      throw std::runtime_error("OpenCSD error propagation test setup or feed failed");
    }
  }

  ErrorLog m_errors;
  TrcIDecode m_instructionDecoder;
  TrcPktDecodeEtmV3 m_decoder;
  TrcPktProcEtmV3 m_processor;
};

TEST(CtraceUnitTests, testOpenCsdEtmv3AtomPropagatesMemoryErrorsWithoutPublishingPartialRanges)
{
  for (const auto chunk : {1U, 65536U}) {
    for (const auto code : {OCSD_ERR_MEM_ACC_BAD_LEN, OCSD_ERR_NOT_INIT, OCSD_ERR_MEM, OCSD_ERR_MEM_NACC}) {
      SCOPED_TRACE(chunk);
      SCOPED_TRACE(code);
      OpenCsdAtomErrorDecoder decoder;
      decoder.faultAddress = 0x1002U;
      decoder.memoryError = code;
      EXPECT_EQ(decoder.feed({0x88U, 0x84U}, chunk), OCSD_RESP_FATAL_INVALID_DATA);
      EXPECT_EQ(decoder.memoryCalls, 2U);
      EXPECT_EQ(decoder.instructionCalls, 1U);
      EXPECT_EQ(decoder.count(OCSD_GEN_TRC_ELEM_INSTR_RANGE), 0U);
      EXPECT_EQ(decoder.count(OCSD_GEN_TRC_ELEM_ADDR_NACC), 0U);
      ASSERT_EQ(decoder.errors().size(), 1U);
      EXPECT_EQ(decoder.errors().front().getErrorCode(), code);
      EXPECT_EQ(decoder.errors().front().getErrorSeverity(), OCSD_ERR_SEV_ERROR);
      EXPECT_EQ(decoder.errors().front().getErrorIndex(), 12U);
      EXPECT_EQ(decoder.errors().front().getErrorChanID(), 6U);
      EXPECT_EQ(decoder.errors().front().getMessage(), "Error processing atom packet.");
    }
  }
}

TEST(CtraceUnitTests, testOpenCsdEtmv3AtomPropagatesInstructionDecoderErrors)
{
  for (const auto code : {OCSD_ERR_UNSUPPORTED_ISA, OCSD_ERR_INVALID_OPCODE}) {
    SCOPED_TRACE(code);
    OpenCsdAtomErrorDecoder decoder;
    decoder.instructionError = code;
    EXPECT_EQ(decoder.feed({0x88U}), OCSD_RESP_FATAL_INVALID_DATA);
    EXPECT_EQ(decoder.memoryCalls, 1U);
    EXPECT_EQ(decoder.instructionCalls, 1U);
    EXPECT_EQ(decoder.count(OCSD_GEN_TRC_ELEM_INSTR_RANGE), 0U);
    ASSERT_EQ(decoder.errors().size(), 1U);
    EXPECT_EQ(decoder.errors().front().getErrorCode(), code);
    EXPECT_EQ(decoder.errors().front().getErrorIndex(), 12U);
  }
}

TEST(CtraceUnitTests, testOpenCsdEtmv3AtomRetainsNormalMissingImageFallback)
{
  OpenCsdAtomErrorDecoder decoder;
  decoder.missingMemory = true;
  EXPECT_EQ(decoder.feed({0x88U}), OCSD_RESP_CONT);
  EXPECT_TRUE(decoder.errors().empty());
  EXPECT_EQ(decoder.memoryCalls, 1U);
  EXPECT_EQ(decoder.instructionCalls, 0U);
  EXPECT_EQ(decoder.count(OCSD_GEN_TRC_ELEM_INSTR_RANGE), 0U);
  ASSERT_EQ(decoder.count(OCSD_GEN_TRC_ELEM_ADDR_NACC), 1U);
  const auto found = std::find_if(decoder.elements.begin(), decoder.elements.end(), [](const auto& element) {
    return element.elem_type == OCSD_GEN_TRC_ELEM_ADDR_NACC;
  });
  EXPECT_EQ(found->st_addr, 0x1000U);
  EXPECT_EQ(decoder.count(OCSD_GEN_TRC_ELEM_ADDR_UNKNOWN), 1U);
}

/** @brief Fault controls and destructor counts for atomic manager construction. */
struct OpenCsdConstructionState {
  enum class Factory { Valid, Null, WrongType };
  Factory processorFactory = Factory::Valid;
  Factory decoderFactory = Factory::Valid;
  ocsd_err_t processorConfigError = OCSD_OK;
  ocsd_err_t decoderConfigError = OCSD_OK;
  bool occupiedPacketSink = false;
  unsigned processorDestroyed = 0U;
  unsigned decoderDestroyed = 0U;
  unsigned wrongDestroyed = 0U;
  unsigned processorConfigured = 0U;
  unsigned decoderConfigured = 0U;
};

class OpenCsdConstructionProcessor final : public TrcPktProcEtmV3 {
public:
  explicit OpenCsdConstructionProcessor(OpenCsdConstructionState& state) : m_state(state) {}
  ~OpenCsdConstructionProcessor() override { ++m_state.processorDestroyed; }

protected:
  ocsd_err_t onProtocolConfig() override
  {
    ++m_state.processorConfigured;
    return m_state.processorConfigError == OCSD_OK ? TrcPktProcEtmV3::onProtocolConfig()
                                                 : m_state.processorConfigError;
  }

private:
  OpenCsdConstructionState& m_state;
};

class OpenCsdConstructionDecoder final : public TrcPktDecodeEtmV3 {
public:
  explicit OpenCsdConstructionDecoder(OpenCsdConstructionState& state) : m_state(state) {}
  ~OpenCsdConstructionDecoder() override { ++m_state.decoderDestroyed; }

protected:
  ocsd_err_t onProtocolConfig() override
  {
    ++m_state.decoderConfigured;
    return m_state.decoderConfigError == OCSD_OK ? TrcPktDecodeEtmV3::onProtocolConfig()
                                               : m_state.decoderConfigError;
  }

private:
  OpenCsdConstructionState& m_state;
};

class OpenCsdWrongConstructionComponent final : public TraceComponent {
public:
  explicit OpenCsdWrongConstructionComponent(OpenCsdConstructionState& state)
    : TraceComponent("test-wrong-component"), m_state(state) {}
  ~OpenCsdWrongConstructionComponent() override { ++m_state.wrongDestroyed; }

private:
  OpenCsdConstructionState& m_state;
};

/** @brief Registry-owned test manager; factory failures use real component destruction. */
class OpenCsdConstructionManager final
    : public DecoderMngrBase<EtmV3TrcPacket, ocsd_etmv3_pkt_type, EtmV3Config>,
      public IPktDataIn<EtmV3TrcPacket> {
public:
  static OpenCsdConstructionManager& get()
  {
    auto* registry = OcsdLibDcdRegister::getDecoderRegister();
    if (!registry->isRegisteredDecoder("ctrace-construction-test")) {
      return *new OpenCsdConstructionManager;
    }
    IDecoderMngr* manager = nullptr;
    if (registry->getDecoderMngrByName("ctrace-construction-test", &manager) != OCSD_OK) {
      throw std::runtime_error("OpenCSD construction test manager lookup failed");
    }
    return *static_cast<OpenCsdConstructionManager*>(manager);
  }

  TraceComponent* createPktProc(bool, int) override
  {
    if (state->processorFactory == OpenCsdConstructionState::Factory::Null) {
      return nullptr;
    }
    if (state->processorFactory == OpenCsdConstructionState::Factory::WrongType) {
      return new OpenCsdWrongConstructionComponent(*state);
    }
    auto processor = std::make_unique<OpenCsdConstructionProcessor>(*state);
    if (state->occupiedPacketSink) {
      processor->getPacketOutAttachPt()->attach(this);
    }
    return processor.release();
  }

  TraceComponent* createPktDecode(bool, int) override
  {
    if (state->decoderFactory == OpenCsdConstructionState::Factory::Null) {
      return nullptr;
    }
    if (state->decoderFactory == OpenCsdConstructionState::Factory::WrongType) {
      return new OpenCsdWrongConstructionComponent(*state);
    }
    return new OpenCsdConstructionDecoder(*state);
  }

  CSConfig* createConfig(const void* data) override
  {
    return new EtmV3Config(static_cast<const ocsd_etmv3_cfg*>(data));
  }

  ocsd_datapath_resp_t PacketDataIn(ocsd_datapath_op_t, ocsd_trc_index_t, const EtmV3TrcPacket*) override
  {
    return OCSD_RESP_CONT;
  }

  OpenCsdConstructionState* state = nullptr;

private:
  OpenCsdConstructionManager()
    : DecoderMngrBase("ctrace-construction-test", OcsdLibDcdRegister::getNextCustomProtocolID()) {}
};

class OpenCsdConstructionTest : public testing::Test {
protected:
  void SetUp() override { manager.state = &state; }
  void TearDown() override
  {
    if (component != nullptr) {
      manager.destroyDecoder(component);
      component = nullptr;
    }
    manager.state = nullptr;
  }

  ocsd_err_t create(int flags = OCSD_CREATE_FLG_FULL_DECODER, bool configured = true)
  {
    const auto config = OpenCsdAtomErrorDecoder::configuration();
    return manager.createDecoder(flags, 0, configured ? &config : nullptr, &component);
  }

  OpenCsdConstructionManager& manager = OpenCsdConstructionManager::get();
  OpenCsdConstructionState state;
  TraceComponent* component = nullptr;
};

TEST_F(OpenCsdConstructionTest, RejectsProcessorConfigurationAndReleasesProcessor)
{
  state.processorConfigError = OCSD_ERR_HW_CFG_UNSUPP;
  EXPECT_EQ(create(), OCSD_ERR_HW_CFG_UNSUPP);
  EXPECT_EQ(component, nullptr);
  EXPECT_EQ(state.processorConfigured, 1U);
  EXPECT_EQ(state.decoderConfigured, 0U);
  EXPECT_EQ(state.processorDestroyed, 1U);
  EXPECT_EQ(state.decoderDestroyed, 0U);
}

TEST_F(OpenCsdConstructionTest, RejectsDecoderConfigurationAndReleasesBothComponents)
{
  state.decoderConfigError = OCSD_ERR_HW_CFG_UNSUPP;
  EXPECT_EQ(create(), OCSD_ERR_HW_CFG_UNSUPP);
  EXPECT_EQ(component, nullptr);
  EXPECT_EQ(state.processorConfigured, 1U);
  EXPECT_EQ(state.decoderConfigured, 1U);
  EXPECT_EQ(state.processorDestroyed, 1U);
  EXPECT_EQ(state.decoderDestroyed, 1U);
}

TEST_F(OpenCsdConstructionTest, PreservesConfigurationAllocationErrors)
{
  state.processorConfigError = OCSD_ERR_MEM;
  EXPECT_EQ(create(OCSD_CREATE_FLG_PACKET_PROC), OCSD_ERR_MEM);
  EXPECT_EQ(component, nullptr);
  EXPECT_EQ(state.processorDestroyed, 1U);
  state.processorConfigError = OCSD_OK;
  state.decoderConfigError = OCSD_ERR_MEM;
  EXPECT_EQ(create(), OCSD_ERR_MEM);
  EXPECT_EQ(component, nullptr);
  EXPECT_EQ(state.processorDestroyed, 2U);
  EXPECT_EQ(state.decoderDestroyed, 1U);
}

TEST_F(OpenCsdConstructionTest, ReleasesComponentsWhenFactoryReturnsWrongType)
{
  state.processorFactory = OpenCsdConstructionState::Factory::WrongType;
  EXPECT_EQ(create(), OCSD_ERR_INVALID_PARAM_TYPE);
  EXPECT_EQ(component, nullptr);
  EXPECT_EQ(state.wrongDestroyed, 1U);
  state.processorFactory = OpenCsdConstructionState::Factory::Valid;
  state.decoderFactory = OpenCsdConstructionState::Factory::WrongType;
  EXPECT_EQ(create(), OCSD_ERR_INVALID_PARAM_TYPE);
  EXPECT_EQ(component, nullptr);
  EXPECT_EQ(state.wrongDestroyed, 2U);
  EXPECT_EQ(state.processorDestroyed, 1U);
}

TEST_F(OpenCsdConstructionTest, ReleasesProcessorWhenDecoderAllocationFails)
{
  state.processorFactory = OpenCsdConstructionState::Factory::Null;
  EXPECT_EQ(create(), OCSD_ERR_MEM);
  EXPECT_EQ(component, nullptr);
  state.processorFactory = OpenCsdConstructionState::Factory::Valid;
  state.decoderFactory = OpenCsdConstructionState::Factory::Null;
  EXPECT_EQ(create(), OCSD_ERR_MEM);
  EXPECT_EQ(component, nullptr);
  EXPECT_EQ(state.processorDestroyed, 1U);
}

TEST_F(OpenCsdConstructionTest, RejectsFailedPacketAttachmentWithoutPublishingHandle)
{
  state.occupiedPacketSink = true;
  EXPECT_EQ(create(), OCSD_ERR_ATTACH_TOO_MANY);
  EXPECT_EQ(component, nullptr);
  EXPECT_EQ(state.processorDestroyed, 1U);
  EXPECT_EQ(state.decoderDestroyed, 1U);
}

TEST_F(OpenCsdConstructionTest, TransfersOwnershipOnlyAfterSuccessfulConstruction)
{
  ASSERT_EQ(create(), OCSD_OK);
  ASSERT_NE(component, nullptr);
  ASSERT_NE(component->getAssocComponent(), nullptr);
  EXPECT_EQ(state.processorDestroyed, 0U);
  EXPECT_EQ(state.decoderDestroyed, 0U);
  EXPECT_EQ(manager.destroyDecoder(component), OCSD_OK);
  component = nullptr;
  EXPECT_EQ(state.processorDestroyed, 1U);
  EXPECT_EQ(state.decoderDestroyed, 1U);

  ASSERT_EQ(create(OCSD_CREATE_FLG_PACKET_PROC), OCSD_OK);
  ASSERT_NE(component, nullptr);
  EXPECT_EQ(component->getAssocComponent(), nullptr);
  EXPECT_EQ(manager.destroyDecoder(component), OCSD_OK);
  component = nullptr;
  EXPECT_EQ(state.processorDestroyed, 2U);
  EXPECT_EQ(state.decoderDestroyed, 1U);
}

TEST_F(OpenCsdConstructionTest, RetainsUnconfiguredCreationAndRejectsNullOutput)
{
  EXPECT_EQ(manager.createDecoder(OCSD_CREATE_FLG_FULL_DECODER, 0, nullptr, nullptr), OCSD_ERR_INVALID_PARAM_VAL);
  ASSERT_EQ(create(OCSD_CREATE_FLG_FULL_DECODER, false), OCSD_OK);
  ASSERT_NE(component, nullptr);
  EXPECT_EQ(state.processorConfigured, 0U);
  EXPECT_EQ(state.decoderConfigured, 0U);
  EXPECT_EQ(manager.destroyDecoder(component), OCSD_OK);
  component = nullptr;
}

TEST(CtraceUnitTests, testOpenCsdRejectsUnsupportedEtmv4ConfigurationDuringCreation)
{
  std::unique_ptr<DecodeTree, decltype(&DecodeTree::DestroyDecodeTree)> tree(
      DecodeTree::CreateDecodeTree(OCSD_TRC_SRC_SINGLE, 0U), DecodeTree::DestroyDecodeTree);
  ASSERT_NE(tree, nullptr);
  ocsd_etmv4_cfg registers{};
  registers.arch_ver = ARCH_V7;
  registers.core_prof = profile_CortexM;
  registers.reg_configr = 2U; // LSP0 data elements are unsupported by the full instruction decoder.
  const EtmV4Config config(&registers);
  EXPECT_EQ(tree->createDecoder(OCSD_BUILTIN_DCD_ETMV4I, OCSD_CREATE_FLG_FULL_DECODER, &config), OCSD_ERR_HW_CFG_UNSUPP);
  auto* element = tree->getDecoderElement(0U);
  ASSERT_NE(element, nullptr);
  EXPECT_EQ(element->getDecoderHandle(), nullptr);
}
