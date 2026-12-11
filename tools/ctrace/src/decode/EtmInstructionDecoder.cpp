/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "EtmInstructionDecoder.h"
#include "EtmRecordMapper.h"
#include "Messages.h"

#include <array>
#include <stdexcept>
#include <utility>

EtmInstructionDecoder::EtmInstructionDecoder(EtmCore core, const CodeImageProvider& image,
                                             std::optional<std::uint32_t> control)
  : m_core(core), m_image(image),
    m_qualified(core == EtmCore::CortexM4 ||
                (core == EtmCore::CortexM7 && control && ((*control >> 8U) & 7U) == 0U))
{
}

bool EtmInstructionDecoder::Context::operator==(const Context& other) const
{
  return isa == other.isa && security == other.security && level == other.level &&
         bits64 == other.bits64 && contextId == other.contextId && vmid == other.vmid;
}

void EtmInstructionDecoder::reset(bool forgetContext)
{
  m_itRemaining = 0U;
  // A resumed Thumb IT block has at most four remaining instructions.
  m_unknownRemaining = 4U;
  m_nextPc.reset();
  m_exceptionEntryPending = false;
  if (forgetContext) {
    m_context.reset();
  }
}

void EtmInstructionDecoder::observeContext(const ocsd_generic_trace_elem& element)
{
  Context next;
  next.isa = element.isa;
  next.security = element.context.security_level;
  next.bits64 = element.context.bits64 != 0U;
  if (element.context.el_valid) {
    next.level = element.context.exception_level;
  }
  // Invalid ID flags mean no update, not a known zero or a forgotten identity.
  next.contextId = element.context.ctxt_id_valid ? std::optional<std::uint32_t>(element.context.context_id)
                                                : (m_context ? m_context->contextId : std::nullopt);
  next.vmid = element.context.vmid_valid ? std::optional<std::uint32_t>(element.context.vmid)
                                        : (m_context ? m_context->vmid : std::nullopt);
  const bool handlerContext = m_exceptionEntryPending && next.isa == ocsd_isa_thumb2 &&
    next.security == ocsd_sec_secure && !next.bits64 &&
    (next.level == ocsd_EL3 || (m_core == EtmCore::CortexM4 && !next.level));
  if ((!m_context || !(*m_context == next)) && !handlerContext) {
    reset();
  }
  m_context = next;
  m_exceptionEntryPending = false;
}

void EtmInstructionDecoder::observe(const ocsd_generic_trace_elem& element)
{
  switch (element.elem_type) {
    case OCSD_GEN_TRC_ELEM_UNKNOWN:
    case OCSD_GEN_TRC_ELEM_NO_SYNC:
    case OCSD_GEN_TRC_ELEM_TRACE_ON:
    case OCSD_GEN_TRC_ELEM_I_RANGE_NOPATH:
    case OCSD_GEN_TRC_ELEM_ADDR_NACC:
    case OCSD_GEN_TRC_ELEM_ADDR_UNKNOWN:
      reset(true);
      break;
    case OCSD_GEN_TRC_ELEM_EXCEPTION: {
      // The mapper distinguishes architectural handler entry from debug halt,
      // lazy FP push, lockup, reserved encodings and ETMv3 data push markers.
      const auto event = EtmRecordMapper::element(m_core, element);
      if (event.exception && event.value == 1U) {
        m_itRemaining = m_unknownRemaining = 0U;
        m_nextPc.reset();
        m_exceptionEntryPending = true;
      }
      break;
    }
    case OCSD_GEN_TRC_ELEM_EXCEPTION_RET:
      // The stacked xPSR may restore an IT block, also after a task switch.
      reset();
      break;
    case OCSD_GEN_TRC_ELEM_PE_CONTEXT:
      observeContext(element);
      break;
    default:
      break;
  }
}

std::optional<EtmInstructionDecoder::Instruction>
EtmInstructionDecoder::read(std::uint64_t address, ocsd_isa isa) const
{
  std::array<std::uint8_t, 4U> bytes{};
  const auto available = m_image.read(address, bytes.data(), bytes.size());
  if (available < 2U) {
    return std::nullopt;
  }
  const auto first = static_cast<std::uint32_t>(bytes[0]) |
                     (static_cast<std::uint32_t>(bytes[1]) << 8U);
  Instruction instruction;
  if (isa == ocsd_isa_thumb2) {
    instruction.size = (first >> 11U) >= 0x1dU ? 4U : 2U;
    instruction.opcode = first;
  } else {
    instruction.size = 4U;
  }
  if (available < instruction.size) {
    return instruction;
  }
  if (instruction.size == 4U) {
    const auto second = static_cast<std::uint32_t>(bytes[2]) |
                        (static_cast<std::uint32_t>(bytes[3]) << 8U);
    instruction.opcode = isa == ocsd_isa_thumb2 ? (first << 16U) | second : first | (second << 16U);
  }
  instruction.complete = true;
  return instruction;
}

EtmInstructionDecoder::ExpandResult
EtmInstructionDecoder::validate(const ocsd_generic_trace_elem& range) const
{
  const auto start = static_cast<std::uint64_t>(range.st_addr);
  const auto end = static_cast<std::uint64_t>(range.en_addr);
  if (range.elem_type != OCSD_GEN_TRC_ELEM_INSTR_RANGE ||
      (range.isa != ocsd_isa_thumb2 && range.isa != ocsd_isa_arm && range.isa != ocsd_isa_aarch64)) {
    throw std::runtime_error(formatMessage(MessageId::EtmInstructionRangeTypeInvalid));
  }
  const std::uint64_t alignment = range.isa == ocsd_isa_thumb2 ? 2U : 4U;
  if (start >= end || end > 0x100000000ULL || start % alignment != 0U || end % alignment != 0U ||
      range.num_instr_range == 0U || (range.last_instr_sz != 2U && range.last_instr_sz != 4U) ||
      (range.isa != ocsd_isa_thumb2 && range.last_instr_sz != 4U) ||
      range.num_instr_range > (end - start) / alignment ||
      static_cast<std::uint64_t>(range.num_instr_range) * 4U < end - start) {
    throw std::runtime_error(formatMessage(MessageId::EtmInstructionRangeBoundsInvalid));
  }
  std::uint64_t pc = start;
  std::uint64_t count = 0U;
  while (pc < end) {
    const auto instruction = read(pc, range.isa);
    if (!instruction) {
      return ExpandResult::Unavailable;
    }
    if (instruction->size > end - pc) {
      throw std::runtime_error(formatMessage(MessageId::EtmInstructionRangeEnd));
    }
    if (pc + instruction->size == end && instruction->size != range.last_instr_sz) {
      throw std::runtime_error(formatMessage(MessageId::EtmInstructionFinalSizeInvalid));
    }
    if (!instruction->complete) {
      return ExpandResult::Unavailable;
    }
    pc += instruction->size;
    ++count;
    if (count > range.num_instr_range ||
        static_cast<std::uint64_t>(range.num_instr_range) - count > (end - pc) / alignment ||
        (static_cast<std::uint64_t>(range.num_instr_range) - count) * 4U < end - pc) {
      throw std::runtime_error(formatMessage(MessageId::EtmInstructionRangeCountInvalid));
    }
  }
  // At pc == end, the remaining-byte checks above require exactly zero remaining instructions.
  return ExpandResult::Complete;
}

EtmTraceEvent EtmInstructionDecoder::classify(const ocsd_generic_trace_elem& range, std::uint64_t pc,
                                             const Instruction& instruction, bool last)
{
  EtmTraceEvent event;
  event.core = m_core;
  event.packet = "INSTRUCTION";
  event.pc = pc;
  event.value = instruction.opcode;
  event.opcodeBytes = instruction.size;
  m_exceptionEntryPending = false;
  if (!m_qualified || range.isa != ocsd_isa_thumb2) {
    event.execution = "unknown";
    event.fields.emplace_back("execution_basis", "predicate_analysis_profile_unqualified");
    reset();
    return event;
  }
  if (m_nextPc && pc != *m_nextPc) {
    reset();
  }
  const auto opcode = instruction.opcode;
  const bool narrow = instruction.size == 2U;
  const bool it = narrow && (opcode & 0xff00U) == 0xbf00U && (opcode & 0xfU) != 0U;
  const bool cbz = narrow && (opcode & 0xf500U) == 0xb100U;
  const bool conditionalBranch = (narrow && (opcode & 0xf000U) == 0xd000U &&
                                  (opcode & 0x0e00U) != 0x0e00U) ||
    (!narrow && (opcode & 0xf800d000U) == 0xf0008000U && (opcode & 0x03800000U) != 0x03800000U);
  const bool branch = last && (range.last_i_type == OCSD_INSTR_BR || range.last_i_type == OCSD_INSTR_BR_INDIRECT);
  const bool taken = range.last_instr_exec != 0U;
  const char* basis;
  if (cbz) {
    event.execution = "executed";
    basis = "CBZ_CBNZ_comparison";
  } else if (m_core == EtmCore::CortexM4 && last) {
    event.execution = taken ? "executed" : "not_executed";
    basis = "etmv3_atom_predicate";
  } else if (conditionalBranch) {
    event.execution = branch ? (taken ? "executed" : "not_executed") : "unknown";
    basis = branch ? "conditional_branch_predicate" : "missing_branch_outcome";
  } else if (branch && taken) {
    event.execution = "executed";
    basis = "branch_taken";
  } else if (branch) {
    if (m_unknownRemaining == 0U && m_itRemaining != 0U) {
      event.execution = "not_executed";
      basis = "IT_branch_predicate_failed";
    } else {
      event.execution = "unknown";
      basis = "branch_predicate_context_unavailable";
    }
  } else if (last && !taken) {
    event.execution = "unknown";
    basis = "nonbranch_last_flag_unqualified";
  } else if (it) {
    event.execution = "executed";
    basis = "IT_instruction";
  } else if (m_unknownRemaining != 0U) {
    event.execution = "unknown";
    basis = "IT_state_unavailable";
  } else if (m_itRemaining != 0U) {
    event.execution = "unknown";
    basis = "IT_predicate_not_traced";
  } else {
    event.execution = "executed";
    basis = "unpredicated_path";
  }
  event.fields.emplace_back("execution_basis", basis);
  m_nextPc = pc + instruction.size;
  if (it) {
    unsigned mask = opcode & 0xfU;
    m_itRemaining = 4U;
    while ((mask & 1U) == 0U) {
      --m_itRemaining;
      mask >>= 1U;
    }
    m_unknownRemaining = 0U;
  } else if (cbz || conditionalBranch || (branch && taken)) {
    // These conditional encodings are forbidden inside IT; a valid ordinary
    // taken branch also leaves IT. Exception return is observed separately.
    m_itRemaining = m_unknownRemaining = 0U;
    if (branch && taken) {
      m_nextPc.reset();
    }
  } else if (m_unknownRemaining != 0U) {
    --m_unknownRemaining;
  } else if (m_itRemaining != 0U) {
    --m_itRemaining;
  }
  return event;
}

EtmInstructionDecoder::ExpandResult
EtmInstructionDecoder::expand(const ocsd_generic_trace_elem& range,
                               const std::function<void(EtmTraceEvent)>& emit)
{
  const auto result = validate(range);
  if (result == ExpandResult::Unavailable) {
    reset(true);
    return result;
  }
  std::uint64_t pc = range.st_addr;
  const auto end = static_cast<std::uint64_t>(range.en_addr);
  while (pc < end) {
    const auto instruction = read(pc, range.isa);
    // Both passes read the same owned image; the caller cannot mutate it here.
    if (!instruction || !instruction->complete) {
      throw std::runtime_error(formatMessage(MessageId::EtmInstructionImageChanged));
    }
    emit(classify(range, pc, *instruction, pc + instruction->size == end));
    pc += instruction->size;
  }
  return ExpandResult::Complete;
}
