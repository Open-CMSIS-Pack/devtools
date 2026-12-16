/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#ifndef CTRACE_SRC_MODEL_ETMTRACEEVENT_H
#define CTRACE_SRC_MODEL_ETMTRACEEVENT_H

#include "EtmTraceConfig.h"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/** @brief Selects instruction reconstruction or image-free ETM packet inspection. */
enum class EtmOutputMode {
  Instructions,
  Packets,
};

/** @brief Owns one confirmed ETM output record without external-library storage. */
struct EtmTraceEvent {
  EtmCore core = EtmCore::CortexM4;
  std::string packet;
  std::optional<std::uint32_t> index;
  std::optional<std::uint32_t> timestampCycles;
  bool trigger = false;
  std::optional<std::uint32_t> exception;
  std::optional<std::uint64_t> value;
  std::optional<std::uint64_t> pc;
  std::optional<std::uint64_t> address;
  // An opcode retains its original two- or four-byte display width.
  std::uint8_t opcodeBytes = 0U;
  std::optional<std::uint32_t> opcode;
  std::optional<std::uint64_t> packetSize;
  std::vector<std::uint8_t> packetBytes;
  // Decoder metadata stays internal unless needed for a diagnostic or trigger attribution.
  std::vector<std::pair<std::string, std::string>> fields;
};

#endif // CTRACE_SRC_MODEL_ETMTRACEEVENT_H
