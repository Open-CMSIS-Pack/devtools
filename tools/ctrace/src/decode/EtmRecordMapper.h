/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#ifndef CTRACE_SRC_DECODE_ETMRECORDMAPPER_H
#define CTRACE_SRC_DECODE_ETMRECORDMAPPER_H

#include "EtmTraceEvent.h"

#include "opencsd/etmv3/trc_pkt_types_etmv3.h"
#include "opencsd/etmv4/trc_pkt_types_etmv4.h"
#include "opencsd/trc_gen_elem_types.h"

/** @brief Copies callback-owned ETM payloads into records with explicit field validity. */
class EtmRecordMapper {
public:
  struct TimestampState {
    unsigned width = 64U;
    bool complete = false;
  };
  static EtmTraceEvent packet(EtmCore core, const ocsd_etmv3_pkt& packet,
                              std::uint32_t size, const std::uint8_t* bytes, TimestampState* state = nullptr);
  static EtmTraceEvent packet(EtmCore core, const ocsd_etmv4_i_pkt& packet,
                              std::uint32_t size, const std::uint8_t* bytes, TimestampState* state = nullptr);
  static EtmTraceEvent element(EtmCore core, const ocsd_generic_trace_elem& element);

  static bool isNotSync(const EtmTraceEvent& event);
  static bool isStatus(const EtmTraceEvent& event);
  static bool isError(const EtmTraceEvent& event);
  /** @brief Recognizes usable packet synchronization; A-Sync alone only aligns bytes. */
  static bool synchronizes(const EtmTraceEvent& event);
  static bool cancels(const EtmTraceEvent& event);

private:
  static void timestamp(EtmTraceEvent& event, TimestampState* state, unsigned bits,
                        std::uint64_t value, const char* key);
  static const char* name(ocsd_etmv3_pkt_type type);
  static const char* name(ocsd_etmv4_i_pkt_type type);
  static const char* reason(unsync_info_t reason);
  static const char* exceptionKind(std::uint32_t architecturalNumber);
  static void exception(EtmTraceEvent& event, std::uint32_t raw, bool entry);
  static void field(EtmTraceEvent& event, const std::string& key, std::uint64_t value);
  static void field(EtmTraceEvent& event, const std::string& key, const std::string& value);
  static void hexField(EtmTraceEvent& event, const std::string& key, std::uint64_t value);
  static void address(EtmTraceEvent& event, const ocsd_pkt_vaddr& address, const std::string& prefix);
  static void atoms(EtmTraceEvent& event, const ocsd_pkt_atom& atoms);
  static void context(EtmTraceEvent& event, const etmv3_context_t& context);
  static void context(EtmTraceEvent& event, const etmv4_context_t& context);
  static void context(EtmTraceEvent& event, const ocsd_pe_context& context);
  static void timing(EtmTraceEvent& event, bool timestamp, const char* association);
  static EtmTraceEvent raw(EtmCore core, const char* name, std::uint32_t size, const std::uint8_t* bytes);
};

#endif // CTRACE_SRC_DECODE_ETMRECORDMAPPER_H
