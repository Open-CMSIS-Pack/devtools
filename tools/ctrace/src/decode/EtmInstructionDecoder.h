/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#ifndef CTRACE_SRC_DECODE_ETMINSTRUCTIONDECODER_H
#define CTRACE_SRC_DECODE_ETMINSTRUCTIONDECODER_H

#include "CodeImageProvider.h"
#include "EtmTraceEvent.h"
#include "opencsd/trc_gen_elem_types.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>

/** @brief Validates confirmed ranges and tracks one ETM source's Thumb predication. */
class EtmInstructionDecoder {
public:
  enum class ExpandResult { Complete, Unavailable };

  /** @brief Uses capture-time ETMCR/TRCCONFIGR to qualify protocol predicate evidence.
   *
   * M7 conditional non-branch tracing must be known disabled. The image must
   * outlive the decoder and must not be changed while expand() is running.
   */
  EtmInstructionDecoder(EtmCore core, const CodeImageProvider& image,
                        std::optional<std::uint32_t> control = std::nullopt);

  /** @brief Observes confirmed generic elements; packet display strings are never inspected. */
  void observe(const ocsd_generic_trace_elem& element);

  /** @brief Emits a complete, prevalidated range, or no rows when code is unavailable.
   *
   * Invalid ranges throw before emission. Validation reads the owned image in a
   * first pass and reuses up to 16 validated opcodes for short ranges. The caller
   * supplies only decoder-confirmed ranges and handles output callback errors.
   */
  ExpandResult expand(const ocsd_generic_trace_elem& range,
                      const std::function<void(EtmTraceEvent)>& emit);

private:
  struct Instruction {
    std::uint32_t opcode = 0U;
    std::uint8_t size = 0U;
    bool complete = false;
  };

  struct Context {
    ocsd_isa isa = ocsd_isa_unknown;
    ocsd_sec_level security = ocsd_sec_secure;
    std::optional<ocsd_ex_level> level;
    bool bits64 = false;
    std::optional<std::uint32_t> contextId;
    std::optional<std::uint32_t> vmid;

    bool operator==(const Context& other) const;
  };

  std::optional<Instruction> read(std::uint64_t address, ocsd_isa isa) const;
  using InstructionBuffer = std::array<Instruction, 16U>;
  ExpandResult validate(const ocsd_generic_trace_elem& range, InstructionBuffer& buffer) const;
  EtmTraceEvent classify(const ocsd_generic_trace_elem& range, std::uint64_t pc,
                         const Instruction& instruction, bool last);
  void reset(bool forgetContext = false);
  void observeContext(const ocsd_generic_trace_elem& element);

  EtmCore m_core;
  const CodeImageProvider& m_image;
  bool m_qualified;
  unsigned m_itRemaining = 0U;
  unsigned m_unknownRemaining = 4U;
  std::optional<std::uint64_t> m_nextPc;
  std::optional<Context> m_context;
  bool m_exceptionEntryPending = false;
};

#endif // CTRACE_SRC_DECODE_ETMINSTRUCTIONDECODER_H
