/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "EtmRecordMapper.h"
#include "Messages.h"

#include <algorithm>
#include <cstring>
#include <sstream>
#include <stdexcept>

// OpenCSD packetTypeName is private. Retain its protocol spellings, including status punctuation.
const char* EtmRecordMapper::name(ocsd_etmv3_pkt_type type)
{
  switch (type) {
    case ETM3_PKT_NOTSYNC: return "NOTSYNC";
    case ETM3_PKT_INCOMPLETE_EOT: return "INCOMPLETE_EOT.";
    case ETM3_PKT_BRANCH_ADDRESS: return "BRANCH_ADDRESS";
    case ETM3_PKT_A_SYNC: return "A_SYNC";
    case ETM3_PKT_CYCLE_COUNT: return "CYCLE_COUNT";
    case ETM3_PKT_I_SYNC: return "I_SYNC";
    case ETM3_PKT_I_SYNC_CYCLE: return "I_SYNC_CYCLE";
    case ETM3_PKT_TRIGGER: return "TRIGGER";
    case ETM3_PKT_P_HDR: return "P_HDR";
    case ETM3_PKT_STORE_FAIL: return "STORE_FAIL";
    case ETM3_PKT_OOO_DATA: return "OOO_DATA";
    case ETM3_PKT_OOO_ADDR_PLC: return "OOO_ADDR_PLC";
    case ETM3_PKT_NORM_DATA: return "NORM_DATA";
    case ETM3_PKT_DATA_SUPPRESSED: return "DATA_SUPPRESSED";
    case ETM3_PKT_VAL_NOT_TRACED: return "VAL_NOT_TRACED";
    case ETM3_PKT_IGNORE: return "IGNORE";
    case ETM3_PKT_CONTEXT_ID: return "CONTEXT_ID";
    case ETM3_PKT_VMID: return "VMID";
    case ETM3_PKT_EXCEPTION_ENTRY: return "EXCEPTION_ENTRY";
    case ETM3_PKT_EXCEPTION_EXIT: return "EXCEPTION_EXIT";
    case ETM3_PKT_TIMESTAMP: return "TIMESTAMP";
    case ETM3_PKT_BAD_SEQUENCE: return "BAD_SEQUENCE";
    case ETM3_PKT_BAD_TRACEMODE: return "BAD_TRACEMODE";
    case ETM3_PKT_RESERVED: return "I_RESERVED";
    default: throw std::invalid_argument(formatMessage(MessageId::EtmV3PacketUnsupported));
  }
}

const char* EtmRecordMapper::name(ocsd_etmv4_i_pkt_type type)
{
  switch (type) {
    case ETM4_PKT_I_NOTSYNC: return "I_NOT_SYNC";
    case ETM4_PKT_I_INCOMPLETE_EOT: return "I_INCOMPLETE_EOT";
    case ETM4_PKT_I_BAD_SEQUENCE: return "I_BAD_SEQUENCE";
    case ETM4_PKT_I_BAD_TRACEMODE: return "I_BAD_TRACEMODE";
    case ETM4_PKT_I_RESERVED: return "I_RESERVED";
    case ETM4_PKT_I_RESERVED_CFG: return "I_RESERVED_CFG";
    case ETM4_PKT_I_TRACE_INFO: return "I_TRACE_INFO";
    case ETM4_PKT_I_TIMESTAMP: return "I_TIMESTAMP";
    case ETM4_PKT_I_TRACE_ON: return "I_TRACE_ON";
    case ETM4_PKT_I_FUNC_RET: return "I_FUNC_RET";
    case ETM4_PKT_I_EXCEPT: return "I_EXCEPT";
    case ETM4_PKT_I_EXCEPT_RTN: return "I_EXCEPT_RTN";
    case ETM4_PKT_I_CCNT_F1: return "I_CCNT_F1";
    case ETM4_PKT_I_CCNT_F2: return "I_CCNT_F2";
    case ETM4_PKT_I_CCNT_F3: return "I_CCNT_F3";
    case ETM4_PKT_I_NUM_DS_MKR: return "I_NUM_DS_MKR";
    case ETM4_PKT_I_UNNUM_DS_MKR: return "I_UNNUM_DS_MKR";
    case ETM4_PKT_I_COMMIT: return "I_COMMIT";
    case ETM4_PKT_I_CANCEL_F1: return "I_CANCEL_F1";
    case ETM4_PKT_I_CANCEL_F1_MISPRED: return "I_CANCEL_F1_MISPRED";
    case ETM4_PKT_I_MISPREDICT: return "I_MISPREDICT";
    case ETM4_PKT_I_CANCEL_F2: return "I_CANCEL_F2";
    case ETM4_PKT_I_CANCEL_F3: return "I_CANCEL_F3";
    case ETM4_PKT_I_COND_I_F1: return "I_COND_I_F1";
    case ETM4_PKT_I_COND_I_F2: return "I_COND_I_F2";
    case ETM4_PKT_I_COND_I_F3: return "I_COND_I_F3";
    case ETM4_PKT_I_COND_FLUSH: return "I_COND_FLUSH";
    case ETM4_PKT_I_COND_RES_F1: return "I_COND_RES_F1";
    case ETM4_PKT_I_COND_RES_F2: return "I_COND_RES_F2";
    case ETM4_PKT_I_COND_RES_F3: return "I_COND_RES_F3";
    case ETM4_PKT_I_COND_RES_F4: return "I_COND_RES_F4";
    case ETM4_PKT_I_IGNORE: return "I_IGNORE";
    case ETM4_PKT_I_EVENT: return "I_EVENT";
    case ETM4_PKT_I_CTXT: return "I_CTXT";
    case ETM4_PKT_I_ADDR_CTXT_L_32IS0: return "I_ADDR_CTXT_L_32IS0";
    case ETM4_PKT_I_ADDR_CTXT_L_32IS1: return "I_ADDR_CTXT_L_32IS1";
    case ETM4_PKT_I_ADDR_CTXT_L_64IS0: return "I_ADDR_CTXT_L_64IS0";
    case ETM4_PKT_I_ADDR_CTXT_L_64IS1: return "I_ADDR_CTXT_L_64IS1";
    case ETM4_PKT_I_TS_MARKER: return "I_TS_MARKER";
    case ETM4_PKT_I_ADDR_MATCH: return "I_ADDR_MATCH";
    case ETM4_PKT_I_ADDR_S_IS0: return "I_ADDR_S_IS0";
    case ETM4_PKT_I_ADDR_S_IS1: return "I_ADDR_S_IS1";
    case ETM4_PKT_I_ADDR_L_32IS0: return "I_ADDR_L_32IS0";
    case ETM4_PKT_I_ADDR_L_32IS1: return "I_ADDR_L_32IS1";
    case ETM4_PKT_I_ADDR_L_64IS0: return "I_ADDR_L_64IS0";
    case ETM4_PKT_I_ADDR_L_64IS1: return "I_ADDR_L_64IS1";
    case ETM4_PKT_I_Q: return "I_Q";
    case ETM4_PKT_I_ATOM_F1: return "I_ATOM_F1";
    case ETM4_PKT_I_ATOM_F2: return "I_ATOM_F2";
    case ETM4_PKT_I_ATOM_F3: return "I_ATOM_F3";
    case ETM4_PKT_I_ATOM_F4: return "I_ATOM_F4";
    case ETM4_PKT_I_ATOM_F5: return "I_ATOM_F5";
    case ETM4_PKT_I_ATOM_F6: return "I_ATOM_F6";
    case ETM4_PKT_I_ASYNC: return "I_ASYNC";
    case ETM4_PKT_I_DISCARD: return "I_DISCARD";
    case ETM4_PKT_I_OVERFLOW: return "I_OVERFLOW";
    default: throw std::invalid_argument(formatMessage(MessageId::EtmV4PacketUnsupported));
  }
}

const char* EtmRecordMapper::reason(unsync_info_t value)
{
  switch (value) {
    case UNSYNC_INIT_DECODER: return "initial_decoder";
    case UNSYNC_RESET_DECODER: return "decoder_reset";
    case UNSYNC_OVERFLOW: return "overflow";
    case UNSYNC_DISCARD: return "discard";
    case UNSYNC_BAD_PACKET: return "bad_packet";
    case UNSYNC_BAD_IMAGE: return "bad_image";
    case UNSYNC_EOT: return "end_of_trace";
    default: return "unknown";
  }
}

void EtmRecordMapper::field(EtmTraceEvent& event, const std::string& key, std::uint64_t value)
{
  field(event, key, std::to_string(value));
}

void EtmRecordMapper::field(EtmTraceEvent& event, const std::string& key, const std::string& value)
{
  event.fields.emplace_back(key, value);
}

void EtmRecordMapper::hexField(EtmTraceEvent& event, const std::string& key, std::uint64_t value)
{
  std::ostringstream text;
  text << "0x" << std::hex << value;
  field(event, key, text.str());
}

EtmTraceEvent EtmRecordMapper::raw(EtmCore core, const char* name, std::uint32_t size, const std::uint8_t* bytes)
{
  if (size != 0U && bytes == nullptr) {
    throw std::invalid_argument(formatMessage(MessageId::EtmPacketBytesMissing));
  }
  EtmTraceEvent event;
  event.core = core;
  event.packet = name;
  event.packetSize = size;
  if (size != 0U) {
    event.packetBytes.assign(bytes, bytes + size);
  }
  if (isStatus(event)) {
    field(event, "record", "status");
    field(event, "reason", name);
  }
  return event;
}

bool EtmRecordMapper::isStatus(const EtmTraceEvent& event)
{
  return isNotSync(event) || event.packet == "INCOMPLETE_EOT." || event.packet == "I_INCOMPLETE_EOT" ||
         event.packet == "BAD_SEQUENCE" || event.packet == "I_BAD_SEQUENCE" ||
         event.packet == "BAD_TRACEMODE" || event.packet == "I_BAD_TRACEMODE" ||
         event.packet == "I_RESERVED" || event.packet == "I_RESERVED_CFG";
}

bool EtmRecordMapper::isNotSync(const EtmTraceEvent& event)
{
  return event.packet == "NOTSYNC" || event.packet == "I_NOT_SYNC";
}

bool EtmRecordMapper::isError(const EtmTraceEvent& event)
{
  return isStatus(event) && !isNotSync(event);
}

bool EtmRecordMapper::synchronizes(const EtmTraceEvent& event)
{
  return event.packet == "I_SYNC" || event.packet == "I_SYNC_CYCLE" || event.packet == "I_TRACE_INFO";
}

bool EtmRecordMapper::cancels(const EtmTraceEvent& event)
{
  return std::any_of(event.fields.begin(), event.fields.end(), [](const auto& field) {
    return (field.first == "cancel_previous" && field.second == "1") ||
           (field.first == "packet.cancel_elements" && field.second != "0");
  });
}

void EtmRecordMapper::address(EtmTraceEvent& event, const ocsd_pkt_vaddr& value, const std::string& prefix)
{
  const std::uint32_t width = value.size == VA_64BIT ? 64U : 32U;
  field(event, prefix + ".size", width);
  field(event, prefix + ".pkt_bits", value.pkt_bits);
  field(event, prefix + ".valid_bits", value.valid_bits);
  if (value.valid_bits >= width) {
    event.address = value.val;
  } else {
    const auto mask = value.valid_bits == 0U ? 0ULL : (1ULL << value.valid_bits) - 1ULL;
    hexField(event, prefix + ".val", value.val & mask);
    hexField(event, prefix + ".valid_mask", mask);
  }
}

void EtmRecordMapper::atoms(EtmTraceEvent& event, const ocsd_pkt_atom& value)
{
  field(event, "packet.atom.num", value.num);
  hexField(event, "packet.atom.En_bits", value.En_bits);
}

const char* EtmRecordMapper::exceptionKind(std::uint32_t number)
{
  switch (number) {
    case 1U: return "reset";
    case 2U: return "nmi";
    case 3U: return "hard_fault";
    case 4U: return "mem_manage";
    case 5U: return "bus_fault";
    case 6U: return "usage_fault";
    case 11U: return "svcall";
    case 12U: return "debug_monitor";
    case 14U: return "pendsv";
    case 15U: return "systick";
    default: return "irq";
  }
}

void EtmRecordMapper::exception(EtmTraceEvent& event, std::uint32_t raw, bool entry)
{
  hexField(event, "exception_raw", raw);
  if (event.core == EtmCore::CortexM4) {
    if (raw >= 1U && raw <= 7U) {
      event.exception = raw + 16U;
    } else if (raw >= 0x18U && raw <= 0x1ffU) {
      event.exception = raw;
    } else {
      switch (raw) {
        case 0x08U: event.exception = 16U; break;
        case 0x09U: event.exception = 6U; break;
        case 0x0aU: event.exception = 2U; break;
        case 0x0bU: event.exception = 11U; break;
        case 0x0cU: event.exception = 12U; break;
        case 0x0dU: event.exception = 4U; break;
        case 0x0eU: event.exception = 14U; break;
        case 0x0fU: event.exception = 15U; break;
        case 0x11U: event.exception = 1U; break;
        case 0x13U: event.exception = 3U; break;
        case 0x15U: event.exception = 5U; break;
        default: break;
      }
    }
  } else {
    if ((raw >= 1U && raw <= 6U) || raw == 11U || raw == 12U || raw == 14U || raw == 15U ||
        (raw >= 16U && raw <= 23U)) {
      event.exception = raw;
    } else if (raw >= 0x208U && raw <= 0x3efU) {
      event.exception = raw - 0x1f0U;
    }
  }
  if (event.exception) {
    field(event, "exception_kind", exceptionKind(*event.exception));
    if (entry) {
      event.value = 1U;
    }
  } else if (event.core == EtmCore::CortexM7 && raw >= 0x18U && raw <= 0x1aU) {
    field(event, "exception_kind", raw == 0x18U ? "debug_halt" : raw == 0x19U ? "lazy_fp_push" : "lockup");
  } else {
    field(event, "exception_kind", raw == 0U ? "none" : "reserved");
  }
}

void EtmRecordMapper::context(EtmTraceEvent& event, const etmv3_context_t& value)
{
  field(event, "packet.context.updated", value.updated);
  field(event, "packet.context.updated_c", value.updated_c);
  field(event, "packet.context.updated_v", value.updated_v);
  if (value.updated) {
    field(event, "packet.context.curr_NS", value.curr_NS);
    field(event, "packet.context.curr_Hyp", value.curr_Hyp);
  }
  if (value.updated_c) {
    hexField(event, "packet.context.ctxtID", value.ctxtID);
  }
  if (value.updated_v) {
    hexField(event, "packet.context.VMID", value.VMID);
  }
}

void EtmRecordMapper::context(EtmTraceEvent& event, const etmv4_context_t& value)
{
  field(event, "packet.context.updated", value.updated);
  field(event, "packet.context.updated_c", value.updated_c);
  field(event, "packet.context.updated_v", value.updated_v);
  if (value.updated) {
    field(event, "packet.context.EL", value.EL);
    field(event, "packet.context.NS", value.NS);
    field(event, "packet.context.NSE", value.NSE);
  }
  if (value.updated_c) {
    hexField(event, "packet.context.ctxtID", value.ctxtID);
  }
  if (value.updated_v) {
    hexField(event, "packet.context.VMID", value.VMID);
  }
}

void EtmRecordMapper::context(EtmTraceEvent& event, const ocsd_pe_context& value)
{
  field(event, "element.context.security_level", value.security_level);
  field(event, "element.context.ctxt_id_valid", value.ctxt_id_valid);
  field(event, "element.context.vmid_valid", value.vmid_valid);
  field(event, "element.context.el_valid", value.el_valid);
  if (value.ctxt_id_valid) {
    hexField(event, "element.context.context_id", value.context_id);
  }
  if (value.vmid_valid) {
    hexField(event, "element.context.vmid", value.vmid);
  }
  if (value.el_valid) {
    field(event, "element.context.exception_level", std::to_string(static_cast<int>(value.exception_level)));
  }
}

void EtmRecordMapper::timing(EtmTraceEvent& event, bool timestamp, const char* association)
{
  field(event, "timing_domain", timestamp ? "trace_timestamp" : "source_cycles");
  field(event, "timing_association", association);
}

void EtmRecordMapper::timestamp(EtmTraceEvent& event, TimestampState* state, unsigned bits,
                                std::uint64_t value, const char* key)
{
  // OpenCSD merges updates into the previous timestamp. Track validity separately per source.
  const unsigned width = state && state->width == 48U ? 48U : 64U;
  const bool complete = bits >= width || (state && state->complete);
  if (complete) {
    event.value = width == 48U ? value & 0xffffffffffffULL : value;
  } else {
    hexField(event, key, value & ((1ULL << bits) - 1ULL));
  }
  if (state) {
    state->complete = complete;
  }
  field(event, "timestamp_complete", complete ? "1" : "unknown");
  timing(event, true, "protocol");
}

EtmTraceEvent EtmRecordMapper::packet(EtmCore core, const ocsd_etmv3_pkt& value,
                                    std::uint32_t size, const std::uint8_t* bytes, TimestampState* state)
{
  auto event = raw(core, name(value.type), size, bytes);
  if (isStatus(event)) {
    if (state) {
      state->complete = false;
    }
    if (value.err_type != ETM3_PKT_NOERROR) {
      field(event, "packet.err_type", static_cast<std::uint32_t>(value.err_type));
    }
    return event;
  }
  switch (value.type) {
    case ETM3_PKT_BRANCH_ADDRESS:
      address(event, value.addr, "packet.addr");
      context(event, value.context);
      field(event, "packet.exception.bits.present", value.exception.bits.present);
      if (value.exception.bits.present) {
        exception(event, value.exception.number, false);
        field(event, "packet.exception.bits.cm_type", value.exception.bits.cm_type);
        if (value.exception.bits.cm_type) {
          field(event, "packet.exception.bits.cm_resume", value.exception.bits.cm_resume);
        }
        field(event, "cancel_previous", value.exception.bits.cancel);
      }
      break;
    case ETM3_PKT_I_SYNC:
    case ETM3_PKT_I_SYNC_CYCLE:
      if (state && value.isync_info.reason == iSync_TraceRestartAfterOverflow) {
        state->complete = false;
      }
      event.index = static_cast<std::uint32_t>(value.isync_info.reason);
      field(event, "packet.isync_info.reason", value.isync_info.reason);
      field(event, "packet.isync_info.no_address", value.isync_info.no_address);
      field(event, "packet.isync_info.has_LSipAddress", value.isync_info.has_LSipAddress);
      field(event, "packet.isync_info.has_cycle_count", value.isync_info.has_cycle_count);
      if (!value.isync_info.no_address) {
        address(event, value.addr, "packet.addr");
      }
      if (value.isync_info.has_LSipAddress) {
        // The additional data address must not replace the instruction synchronization address.
        EtmTraceEvent extra;
        address(extra, value.data.addr, "packet.data.addr");
        event.fields.insert(event.fields.end(), extra.fields.begin(), extra.fields.end());
        if (extra.address) {
          hexField(event, "packet.data.addr.val", *extra.address);
        }
      }
      context(event, value.context);
      if (value.isync_info.has_cycle_count) {
        field(event, "packet.cycle_count", value.cycle_count);
        timing(event, false, "instruction_synchronization");
      }
      break;
    case ETM3_PKT_P_HDR:
      atoms(event, value.atom);
      field(event, "packet.p_hdr_fmt", value.p_hdr_fmt);
      // In non-cycle-accurate mode this member can count atoms; it is not a cycle timestamp.
      field(event, "packet.cycle_count", value.cycle_count);
      break;
    case ETM3_PKT_CYCLE_COUNT:
      event.value = value.cycle_count;
      timing(event, false, "protocol");
      break;
    case ETM3_PKT_CONTEXT_ID:
    case ETM3_PKT_VMID:
      context(event, value.context);
      break;
    case ETM3_PKT_TIMESTAMP:
      field(event, "packet.ts_update_bits", value.ts_update_bits);
      timestamp(event, state, value.ts_update_bits, value.timestamp, "packet.timestamp");
      break;
    case ETM3_PKT_EXCEPTION_ENTRY:
      field(event, "exception_kind", "data_push_marker");
      break;
    case ETM3_PKT_EXCEPTION_EXIT:
      field(event, "return_marker", 1U);
      break;
    case ETM3_PKT_OOO_DATA:
    case ETM3_PKT_OOO_ADDR_PLC:
    case ETM3_PKT_NORM_DATA:
    case ETM3_PKT_VAL_NOT_TRACED:
      field(event, "packet.data.update_addr", value.data.update_addr);
      field(event, "packet.data.update_dval", value.data.update_dval);
      field(event, "packet.data.update_be", value.data.update_be);
      if (value.type == ETM3_PKT_OOO_DATA || value.type == ETM3_PKT_OOO_ADDR_PLC) {
        field(event, "packet.data.ooo_tag", value.data.ooo_tag);
      }
      if (value.data.update_addr) {
        address(event, value.data.addr, "packet.data.addr");
      }
      if (value.data.update_dval) {
        hexField(event, "packet.data.value", value.data.value);
      }
      if (value.data.update_be) {
        field(event, "packet.data.be", value.data.be);
      }
      break;
    default: break;
  }
  return event;
}

EtmTraceEvent EtmRecordMapper::packet(EtmCore core, const ocsd_etmv4_i_pkt& value,
                                    std::uint32_t size, const std::uint8_t* bytes, TimestampState* state)
{
  auto event = raw(core, name(value.type), size, bytes);
  if (isStatus(event)) {
    if (state) {
      state->complete = false;
    }
    if (value.err_type != ETM4_PKT_I_NO_ERR_TYPE) {
      field(event, "packet.err_type", static_cast<std::uint32_t>(value.err_type));
    }
    if (!isNotSync(event)) {
      hexField(event, "packet.err_hdr_val", value.err_hdr_val);
    }
    return event;
  }
  switch (value.type) {
    case ETM4_PKT_I_OVERFLOW:
      if (state) {
        state->complete = false;
      }
      break;
    case ETM4_PKT_I_TRACE_INFO:
      field(event, "packet.pkt_valid.bits.trace_info_valid", value.pkt_valid.bits.trace_info_valid);
      field(event, "packet.pkt_valid.bits.spec_depth_valid", value.pkt_valid.bits.spec_depth_valid);
      field(event, "packet.pkt_valid.bits.p0_key_valid", value.pkt_valid.bits.p0_key_valid);
      field(event, "packet.pkt_valid.bits.cc_thresh_valid", value.pkt_valid.bits.cc_thresh_valid);
      if (value.pkt_valid.bits.trace_info_valid) {
        // The high bits contain private decoder state, not the transmitted INFO value.
        hexField(event, "packet.trace_info.val", value.trace_info.val & 0xffffU);
      }
      if (value.pkt_valid.bits.spec_depth_valid) {
        field(event, "packet.curr_spec_depth", value.curr_spec_depth);
      }
      if (value.pkt_valid.bits.p0_key_valid) {
        field(event, "packet.p0_key", value.p0_key);
      }
      if (value.pkt_valid.bits.cc_thresh_valid) {
        field(event, "packet.cc_threshold", value.cc_threshold);
      }
      break;
    case ETM4_PKT_I_TIMESTAMP:
      field(event, "packet.pkt_valid.bits.ts_valid", value.pkt_valid.bits.ts_valid);
      if (value.pkt_valid.bits.ts_valid) {
        field(event, "packet.ts.bits_changed", value.ts.bits_changed);
        timestamp(event, state, value.ts.bits_changed, value.ts.timestamp, "packet.ts.timestamp");
      }
      break;
    case ETM4_PKT_I_EXCEPT:
      exception(event, value.exception_info.exceptionType, false);
      field(event, "packet.exception_info.addr_interp", value.exception_info.addr_interp);
      field(event, "packet.exception_info.m_fault_pending", value.exception_info.m_fault_pending);
      field(event, "packet.exception_info.m_type", value.exception_info.m_type);
      break;
    case ETM4_PKT_I_EXCEPT_RTN:
      field(event, "return_marker", 1U);
      break;
    case ETM4_PKT_I_CTXT:
    case ETM4_PKT_I_ADDR_CTXT_L_32IS0:
    case ETM4_PKT_I_ADDR_CTXT_L_32IS1:
    case ETM4_PKT_I_ADDR_CTXT_L_64IS0:
    case ETM4_PKT_I_ADDR_CTXT_L_64IS1:
      field(event, "packet.pkt_valid.bits.context_valid", value.pkt_valid.bits.context_valid);
      if (value.pkt_valid.bits.context_valid) {
        context(event, value.context);
      }
      if (value.type == ETM4_PKT_I_CTXT) {
        break;
      }
      [[fallthrough]];
    case ETM4_PKT_I_ADDR_MATCH:
    case ETM4_PKT_I_ADDR_S_IS0:
    case ETM4_PKT_I_ADDR_S_IS1:
    case ETM4_PKT_I_ADDR_L_32IS0:
    case ETM4_PKT_I_ADDR_L_32IS1:
    case ETM4_PKT_I_ADDR_L_64IS0:
    case ETM4_PKT_I_ADDR_L_64IS1:
      address(event, value.v_addr, "packet.v_addr");
      if (value.type == ETM4_PKT_I_ADDR_MATCH) {
        field(event, "packet.addr_exact_match_idx", value.addr_exact_match_idx);
      }
      break;
    case ETM4_PKT_I_NUM_DS_MKR:
    case ETM4_PKT_I_UNNUM_DS_MKR:
      field(event, "packet.dsm_val", value.dsm_val);
      break;
    case ETM4_PKT_I_EVENT:
      event.value = value.event_val;
      for (std::uint32_t bit = 0U; bit < 4U; ++bit) {
        if (value.event_val == (1U << bit)) {
          event.index = bit;
        }
      }
      break;
    case ETM4_PKT_I_COND_I_F1:
    case ETM4_PKT_I_COND_I_F2:
    case ETM4_PKT_I_COND_I_F3:
      field(event, "packet.cond_instr.num_c_elem", value.cond_instr.num_c_elem);
      field(event, "packet.cond_instr.cond_key_set", value.cond_instr.cond_key_set);
      if (value.cond_instr.cond_key_set) {
        field(event, "packet.cond_instr.cond_c_key", value.cond_instr.cond_c_key);
      }
      if (value.type == ETM4_PKT_I_COND_I_F2) {
        field(event, "packet.cond_instr.f2_cond_incr", value.cond_instr.f2_cond_incr);
      }
      if (value.type == ETM4_PKT_I_COND_I_F3) {
        field(event, "packet.cond_instr.f3_final_elem", value.cond_instr.f3_final_elem);
      }
      break;
    case ETM4_PKT_I_COND_RES_F1:
      field(event, "packet.cond_result.key_res_0_set", value.cond_result.key_res_0_set);
      field(event, "packet.cond_result.key_res_1_set", value.cond_result.key_res_1_set);
      if (value.cond_result.key_res_0_set) {
        field(event, "packet.cond_result.cond_r_key_0", value.cond_result.cond_r_key_0);
        field(event, "packet.cond_result.res_0", value.cond_result.res_0);
        field(event, "packet.cond_result.ci_0", value.cond_result.ci_0);
      }
      if (value.cond_result.key_res_1_set) {
        field(event, "packet.cond_result.cond_r_key_1", value.cond_result.cond_r_key_1);
        field(event, "packet.cond_result.res_1", value.cond_result.res_1);
        field(event, "packet.cond_result.ci_1", value.cond_result.ci_1);
      }
      break;
    case ETM4_PKT_I_COND_RES_F2:
      field(event, "packet.cond_result.f2_key_incr", value.cond_result.f2_key_incr);
      [[fallthrough]];
    case ETM4_PKT_I_COND_RES_F4:
      field(event, "packet.cond_result.f2f4_token", value.cond_result.f2f4_token);
      break;
    case ETM4_PKT_I_COND_RES_F3:
      hexField(event, "packet.cond_result.f3_tokens", value.cond_result.f3_tokens);
      break;
    case ETM4_PKT_I_Q:
      field(event, "packet.Q_pkt.q_type", value.Q_pkt.q_type);
      field(event, "packet.Q_pkt.addr_present", value.Q_pkt.addr_present);
      field(event, "packet.Q_pkt.addr_match", value.Q_pkt.addr_match);
      field(event, "packet.Q_pkt.count_present", value.Q_pkt.count_present);
      if (value.Q_pkt.addr_present) {
        address(event, value.v_addr, "packet.v_addr");
        if (value.Q_pkt.addr_match) {
          field(event, "packet.addr_exact_match_idx", value.addr_exact_match_idx);
        }
      }
      if (value.Q_pkt.count_present) {
        field(event, "packet.Q_pkt.q_count", value.Q_pkt.q_count);
      }
      break;
    default: break;
  }
  // These fields are explicitly reset at every packet boundary by OpenCSD.
  if (value.atom.num != 0U) {
    atoms(event, value.atom);
  }
  if (value.pkt_valid.bits.cc_valid) {
    field(event, "packet.pkt_valid.bits.cc_valid", 1U);
    if (value.type == ETM4_PKT_I_CCNT_F1 || value.type == ETM4_PKT_I_CCNT_F2 || value.type == ETM4_PKT_I_CCNT_F3) {
      event.value = value.cycle_count;
      timing(event, false, "protocol");
    } else {
      field(event, "packet.cycle_count", value.cycle_count);
      if (value.type == ETM4_PKT_I_TIMESTAMP) {
        event.timestampCycles = value.cycle_count;
      }
    }
  }
  if (value.pkt_valid.bits.commit_elem_valid) {
    field(event, "packet.commit_elements", value.commit_elements);
  }
  if (value.pkt_valid.bits.cancel_elem_valid) {
    field(event, "packet.cancel_elements", value.cancel_elements);
  }
  return event;
}

EtmTraceEvent EtmRecordMapper::element(EtmCore core, const ocsd_generic_trace_elem& value)
{
  EtmTraceEvent event;
  event.core = core;
  switch (value.elem_type) {
    case OCSD_GEN_TRC_ELEM_NO_SYNC:
    case OCSD_GEN_TRC_ELEM_EO_TRACE:
      event.packet = value.elem_type == OCSD_GEN_TRC_ELEM_NO_SYNC ? "NO_SYNC" : "EO_TRACE";
      field(event, "reason", reason(value.unsync_eot_info));
      if (value.elem_type == OCSD_GEN_TRC_ELEM_EO_TRACE && value.extended_data) {
        if (value.ptr_extended_data == nullptr) {
          throw std::invalid_argument(formatMessage(MessageId::EtmEotExtensionMissing));
        }
        std::uint32_t size = 0U;
        std::memcpy(&size, value.ptr_extended_data, sizeof(size));
        if (size < sizeof(ocsd_eot_pending_t)) {
          throw std::invalid_argument(formatMessage(MessageId::EtmEotExtensionIncomplete));
        }
        ocsd_eot_pending_t pending{};
        std::memcpy(&pending, value.ptr_extended_data, sizeof(pending));
        if (pending.reason != OCSD_EOT_PENDING_ETMV3_CANCEL) {
          throw std::invalid_argument(formatMessage(MessageId::EtmEotExtensionUnsupported));
        }
        field(event, "unresolved", 1U);
        field(event, "unresolved_reason", "etmv3_cancel_lookahead_missing");
        field(event, "pending_ranges", pending.pending_ranges);
        field(event, "pending_exception_returns", pending.pending_exception_returns);
      }
      // Terminal rows never inherit payload flags or addresses from reused element storage.
      return event;
    case OCSD_GEN_TRC_ELEM_TRACE_ON:
      event.packet = "TRACE_ON";
      switch (value.trace_on_reason) {
        case TRACE_ON_NORMAL: field(event, "reason", "normal"); break;
        case TRACE_ON_OVERFLOW: field(event, "reason", "overflow"); break;
        case TRACE_ON_EX_DEBUG: field(event, "reason", "debug_exit"); break;
        default: field(event, "reason", "unknown"); break;
      }
      break;
    case OCSD_GEN_TRC_ELEM_PE_CONTEXT:
      event.packet = "PE_CONTEXT";
      context(event, value.context);
      break;
    case OCSD_GEN_TRC_ELEM_INSTR_RANGE:
    case OCSD_GEN_TRC_ELEM_I_RANGE_NOPATH:
      event.packet = value.elem_type == OCSD_GEN_TRC_ELEM_INSTR_RANGE ? "INSTR_RANGE" : "I_RANGE_NOPATH";
      event.pc = value.st_addr;
      event.address = value.en_addr;
      field(event, "element.num_instr_range", value.num_instr_range);
      break;
    case OCSD_GEN_TRC_ELEM_ADDR_NACC:
      event.packet = "ADDR_NACC";
      event.address = value.st_addr;
      // ETMv3 uses the union member to describe the failed memory access, not an exception.
      if (core == EtmCore::CortexM4) {
        field(event, "element.exception_number", value.exception_number);
      }
      break;
    case OCSD_GEN_TRC_ELEM_EXCEPTION:
      event.packet = "EXCEPTION";
      field(event, "element.excep_data_marker", value.excep_data_marker);
      if (value.excep_data_marker) {
        field(event, "exception_kind", "data_push_marker");
        break;
      }
      exception(event, value.exception_number, true);
      field(event, "element.excep_ret_addr", value.excep_ret_addr);
      field(event, "element.excep_ret_addr_br_tgt", value.excep_ret_addr_br_tgt);
      field(event, "element.excep_M_tail_chain", value.excep_M_tail_chain);
      if (value.excep_ret_addr) {
        if (core == EtmCore::CortexM7 && value.exception_number == 1U) {
          hexField(event, "element.en_addr", value.en_addr);
          field(event, "address_role", "unknown");
        } else {
          event.address = value.en_addr;
          field(event, "address_role", "preferred_return");
        }
      }
      break;
    case OCSD_GEN_TRC_ELEM_EXCEPTION_RET:
      event.packet = "EXCEPTION_RET";
      field(event, "return_marker", 1U);
      break;
    case OCSD_GEN_TRC_ELEM_TIMESTAMP:
      event.packet = "TIMESTAMP";
      event.value = value.timestamp;
      timing(event, true, "preceding_elements");
      break;
    case OCSD_GEN_TRC_ELEM_CYCLE_COUNT:
      event.packet = "CYCLE_COUNT";
      event.value = value.cycle_count;
      timing(event, false, "preceding_instruction_range");
      break;
    case OCSD_GEN_TRC_ELEM_EVENT:
      event.packet = "EVENT";
      field(event, "element.trace_event.ev_type", value.trace_event.ev_type);
      if (value.trace_event.ev_type == EVENT_NUMBERED) {
        field(event, "element.trace_event.ev_number", value.trace_event.ev_number);
      }
      break;
    case OCSD_GEN_TRC_ELEM_SYNC_MARKER:
      event.packet = "SYNC_MARKER";
      field(event, "element.sync_marker.type", value.sync_marker.type);
      field(event, "element.sync_marker.value", value.sync_marker.value);
      break;
    case OCSD_GEN_TRC_ELEM_ADDR_UNKNOWN:
      event.packet = "ADDR_UNKNOWN";
      field(event, "reason", "address_unknown");
      break;
    case OCSD_GEN_TRC_ELEM_UNKNOWN:
      event.packet = "UNKNOWN";
      field(event, "reason", "unknown_element");
      break;
    default: throw std::invalid_argument(formatMessage(MessageId::EtmElementUnsupported));
  }
  if (value.has_cc) {
    field(event, "element.has_cc", 1U);
    if (value.elem_type != OCSD_GEN_TRC_ELEM_CYCLE_COUNT) {
      field(event, "element.cycle_count", value.cycle_count);
    }
  }
  if (value.has_ts) {
    field(event, "element.has_ts", 1U);
    if (value.elem_type != OCSD_GEN_TRC_ELEM_TIMESTAMP) {
      hexField(event, "element.timestamp", value.timestamp);
    }
  }
  if (value.cpu_freq_change) {
    field(event, "element.cpu_freq_change", 1U);
  }
  return event;
}
