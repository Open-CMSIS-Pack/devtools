/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "TraceRunConfig.h"

#include "DiagnosticMessages.h"

#include <algorithm>
#include <initializer_list>
#include <iterator>
#include <stdexcept>
#include <string_view>

bool TraceRunReference::isProtocolPacket(std::string_view packet) const
{
  // OpenCSD packetTypeName spellings for wire packets. Keep the YAML vocabulary
  // independent of local CSV labels, decoder status codes and ETE-only packets.
  static constexpr std::string_view v3Packets[] = {
      "BRANCH_ADDRESS", "A_SYNC", "CYCLE_COUNT", "I_SYNC", "I_SYNC_CYCLE", "TRIGGER", "P_HDR",
      "STORE_FAIL", "OOO_DATA", "OOO_ADDR_PLC", "NORM_DATA", "DATA_SUPPRESSED", "VAL_NOT_TRACED",
      "IGNORE", "CONTEXT_ID", "VMID", "EXCEPTION_ENTRY", "EXCEPTION_EXIT", "TIMESTAMP"};
  static constexpr std::string_view v4Packets[] = {
      "I_TRACE_INFO", "I_TIMESTAMP", "I_TRACE_ON", "I_FUNC_RET", "I_EXCEPT", "I_EXCEPT_RTN",
      "I_CCNT_F1", "I_CCNT_F2", "I_CCNT_F3", "I_NUM_DS_MKR", "I_UNNUM_DS_MKR", "I_COMMIT",
      "I_CANCEL_F1", "I_CANCEL_F1_MISPRED", "I_MISPREDICT", "I_CANCEL_F2", "I_CANCEL_F3",
      "I_COND_I_F1", "I_COND_I_F2", "I_COND_I_F3", "I_COND_FLUSH", "I_COND_RES_F1",
      "I_COND_RES_F2", "I_COND_RES_F3", "I_COND_RES_F4", "I_IGNORE", "I_EVENT", "I_CTXT",
      "I_ADDR_CTXT_L_32IS0", "I_ADDR_CTXT_L_32IS1", "I_ADDR_CTXT_L_64IS0", "I_ADDR_CTXT_L_64IS1",
      "I_TS_MARKER", "I_ADDR_MATCH", "I_ADDR_S_IS0", "I_ADDR_S_IS1", "I_ADDR_L_32IS0",
      "I_ADDR_L_32IS1", "I_ADDR_L_64IS0", "I_ADDR_L_64IS1", "I_Q", "I_ATOM_F1", "I_ATOM_F2",
      "I_ATOM_F3", "I_ATOM_F4", "I_ATOM_F5", "I_ATOM_F6", "I_ASYNC", "I_DISCARD", "I_OVERFLOW"};
  const auto contains = [packet](const auto& names) {
    return std::find(std::begin(names), std::end(names), packet) != std::end(names);
  };
  return type == "etmv3" ? contains(v3Packets) : contains(v4Packets);
}

void TraceRunReference::validateSelectors(const std::string& path) const
{
  const auto fail = [&](MessageId id, std::initializer_list<MessageArgument> args = {}) {
    throw std::runtime_error(locatedDiagnosticMessage(path, line, formatMessage(id, MessageStyle::Detailed, args)));
  };
  if (!TraceRunSchema::isEtmType(type)) {
    if (!packets.empty()) {
      fail(MessageId::TraceRunPacketUnsupportedType);
    }
    if (type == "trigger" && stream.has_value()) {
      fail(MessageId::TraceRunTriggerStreamForbidden);
    }
    if (type == "trigger" && !indices.empty()) {
      fail(MessageId::TraceRunTriggerIndexForbidden);
    }
    return;
  }

  for (const auto& packet : packets) {
    if (!isProtocolPacket(packet)) {
      fail(MessageId::TraceRunPacketInvalid, {type, packet, ref});
    }
  }

  const bool v3 = type == "etmv3";
  const auto onlyPacket = [&](std::string_view name) { return packets.size() == 1U && packets.front() == name; };
  const auto onlyIndex = [&](std::uint32_t value) { return indices.size() == 1U && indices.front() == value; };
  const auto isSync = [](std::string_view name) { return name == "I_SYNC" || name == "I_SYNC_CYCLE"; };
  using Condition = TraceRunSchema::Condition;
  switch (TraceRunSchema::condition(ref)) {
    case Condition::Start:
      if (v3) {
        if (packets.size() != 2U || !isSync(packets[0]) || !isSync(packets[1]) || packets[0] == packets[1] ||
            !onlyIndex(1U)) {
          fail(MessageId::TraceRunStartV3, {ref});
        }
      } else if (!onlyPacket("I_TRACE_ON") || !indices.empty()) {
        fail(MessageId::TraceRunStartV4, {ref});
      }
      break;
    case Condition::Stop:
      if (!packets.empty() || !indices.empty()) {
        fail(MessageId::TraceRunStop, {ref});
      }
      break;
    case Condition::Halt:
      if (v3) {
        if (!onlyPacket("TRIGGER") || !indices.empty()) {
          fail(MessageId::TraceRunHaltV3, {ref});
        }
      } else if (!onlyPacket("I_EVENT") || !onlyIndex(0U)) {
        fail(MessageId::TraceRunHaltV4, {ref});
      }
      break;
    case Condition::None:
      // I-Sync has four reason codes. I_EVENT identifies one of four event bits.
      if (!indices.empty()) {
        const auto indexedPacket = [&](std::string_view packet) { return isSync(packet) || packet == "I_EVENT"; };
        if (packets.empty() || !std::all_of(packets.begin(), packets.end(), indexedPacket) ||
            std::any_of(indices.begin(), indices.end(), [](auto index) { return index > 3U; })) {
          fail(MessageId::TraceRunPacketIndex, {ref});
        }
      }
      break;
  }
}
