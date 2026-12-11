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

const char* EtmRecordMapper::name(ocsd_etmv3_pkt_type type)
{
  switch (type) {
    case ETM3_PKT_NOTSYNC: return "notsync";
    case ETM3_PKT_INCOMPLETE_EOT: return "incomplete_eot";
    case ETM3_PKT_BRANCH_ADDRESS: return "branch_address";
    case ETM3_PKT_A_SYNC: return "async";
    case ETM3_PKT_CYCLE_COUNT: return "cycle_count";
    case ETM3_PKT_I_SYNC: return "i_sync";
    case ETM3_PKT_I_SYNC_CYCLE: return "i_sync_cycle";
    case ETM3_PKT_TRIGGER: return "trigger";
    case ETM3_PKT_P_HDR: return "p_hdr";
    case ETM3_PKT_STORE_FAIL: return "store_fail";
    case ETM3_PKT_OOO_DATA: return "ooo_data";
    case ETM3_PKT_OOO_ADDR_PLC: return "ooo_addr_plc";
    case ETM3_PKT_NORM_DATA: return "norm_data";
    case ETM3_PKT_DATA_SUPPRESSED: return "data_suppressed";
    case ETM3_PKT_VAL_NOT_TRACED: return "val_not_traced";
    case ETM3_PKT_IGNORE: return "ignore";
    case ETM3_PKT_CONTEXT_ID: return "context_id";
    case ETM3_PKT_VMID: return "vmid";
    case ETM3_PKT_EXCEPTION_ENTRY: return "exception_entry";
    case ETM3_PKT_EXCEPTION_EXIT: return "exception_exit";
    case ETM3_PKT_TIMESTAMP: return "timestamp";
    case ETM3_PKT_BAD_SEQUENCE: return "bad_sequence";
    case ETM3_PKT_BAD_TRACEMODE: return "bad_tracemode";
    case ETM3_PKT_RESERVED: return "reserved";
    default: throw std::invalid_argument(formatMessage(MessageId::EtmV3PacketUnsupported));
  }
}

const char* EtmRecordMapper::name(ocsd_etmv4_i_pkt_type type)
{
  switch (type) {
    case ETM4_PKT_I_NOTSYNC: return "notsync";
    case ETM4_PKT_I_INCOMPLETE_EOT: return "incomplete_eot";
    case ETM4_PKT_I_BAD_SEQUENCE: return "bad_sequence";
    case ETM4_PKT_I_BAD_TRACEMODE: return "bad_tracemode";
    case ETM4_PKT_I_RESERVED: return "reserved";
    case ETM4_PKT_I_RESERVED_CFG: return "reserved_cfg";
    case ETM4_PKT_I_TRACE_INFO: return "trace_info";
    case ETM4_PKT_I_TIMESTAMP: return "timestamp";
    case ETM4_PKT_I_TRACE_ON: return "trace_on";
    case ETM4_PKT_I_FUNC_RET: return "func_ret";
    case ETM4_PKT_I_EXCEPT: return "exception";
    case ETM4_PKT_I_EXCEPT_RTN: return "exception_return";
    case ETM4_PKT_I_CCNT_F1: return "ccnt_f1";
    case ETM4_PKT_I_CCNT_F2: return "ccnt_f2";
    case ETM4_PKT_I_CCNT_F3: return "ccnt_f3";
    case ETM4_PKT_I_NUM_DS_MKR: return "num_ds_mkr";
    case ETM4_PKT_I_UNNUM_DS_MKR: return "unnum_ds_mkr";
    case ETM4_PKT_I_COMMIT: return "commit";
    case ETM4_PKT_I_CANCEL_F1: return "cancel_f1";
    case ETM4_PKT_I_CANCEL_F1_MISPRED: return "cancel_f1_mispred";
    case ETM4_PKT_I_MISPREDICT: return "mispredict";
    case ETM4_PKT_I_CANCEL_F2: return "cancel_f2";
    case ETM4_PKT_I_CANCEL_F3: return "cancel_f3";
    case ETM4_PKT_I_COND_I_F1: return "cond_i_f1";
    case ETM4_PKT_I_COND_I_F2: return "cond_i_f2";
    case ETM4_PKT_I_COND_I_F3: return "cond_i_f3";
    case ETM4_PKT_I_COND_FLUSH: return "cond_flush";
    case ETM4_PKT_I_COND_RES_F1: return "cond_res_f1";
    case ETM4_PKT_I_COND_RES_F2: return "cond_res_f2";
    case ETM4_PKT_I_COND_RES_F3: return "cond_res_f3";
    case ETM4_PKT_I_COND_RES_F4: return "cond_res_f4";
    case ETM4_PKT_I_IGNORE: return "ignore";
    case ETM4_PKT_I_EVENT: return "event";
    case ETM4_PKT_I_CTXT: return "context";
    case ETM4_PKT_I_ADDR_CTXT_L_32IS0: return "addr_ctxt_l_32is0";
    case ETM4_PKT_I_ADDR_CTXT_L_32IS1: return "addr_ctxt_l_32is1";
    case ETM4_PKT_I_ADDR_CTXT_L_64IS0: return "addr_ctxt_l_64is0";
    case ETM4_PKT_I_ADDR_CTXT_L_64IS1: return "addr_ctxt_l_64is1";
    case ETM4_PKT_I_TS_MARKER: return "ts_marker";
    case ETM4_PKT_I_ADDR_MATCH: return "addr_match";
    case ETM4_PKT_I_ADDR_S_IS0: return "addr_s_is0";
    case ETM4_PKT_I_ADDR_S_IS1: return "addr_s_is1";
    case ETM4_PKT_I_ADDR_L_32IS0: return "addr_l_32is0";
    case ETM4_PKT_I_ADDR_L_32IS1: return "addr_l_32is1";
    case ETM4_PKT_I_ADDR_L_64IS0: return "addr_l_64is0";
    case ETM4_PKT_I_ADDR_L_64IS1: return "addr_l_64is1";
    case ETM4_PKT_I_Q: return "q";
    case ETM4_PKT_I_ATOM_F1: return "atom_f1";
    case ETM4_PKT_I_ATOM_F2: return "atom_f2";
    case ETM4_PKT_I_ATOM_F3: return "atom_f3";
    case ETM4_PKT_I_ATOM_F4: return "atom_f4";
    case ETM4_PKT_I_ATOM_F5: return "atom_f5";
    case ETM4_PKT_I_ATOM_F6: return "atom_f6";
    case ETM4_PKT_I_ASYNC: return "async";
    case ETM4_PKT_I_DISCARD: return "discard";
    case ETM4_PKT_I_OVERFLOW: return "overflow";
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
  return event.packet == "notsync" || event.packet == "incomplete_eot" || event.packet == "bad_sequence" ||
         event.packet == "bad_tracemode" || event.packet == "reserved" || event.packet == "reserved_cfg";
}

bool EtmRecordMapper::isError(const EtmTraceEvent& event)
{
  return isStatus(event) && event.packet != "notsync";
}

bool EtmRecordMapper::synchronizes(const EtmTraceEvent& event)
{
  return event.packet == "i_sync" || event.packet == "i_sync_cycle" || event.packet == "trace_info";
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

EtmTraceEvent EtmRecordMapper::packet(EtmCore core, const ocsd_etmv3_pkt& value,
                                    std::uint32_t size, const std::uint8_t* bytes)
{
  auto event = raw(core, name(value.type), size, bytes);
  if (isStatus(event)) {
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
      if (value.ts_update_bits == 64U) {
        event.value = value.timestamp;
      } else {
        hexField(event, "packet.timestamp", value.timestamp);
      }
      field(event, "timestamp_complete", value.ts_update_bits == 64U ? "1" : "unknown");
      timing(event, true, "protocol");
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
                                    std::uint32_t size, const std::uint8_t* bytes)
{
  auto event = raw(core, name(value.type), size, bytes);
  if (isStatus(event)) {
    if (value.err_type != ETM4_PKT_I_NO_ERR_TYPE) {
      field(event, "packet.err_type", static_cast<std::uint32_t>(value.err_type));
    }
    if (event.packet != "notsync") {
      hexField(event, "packet.err_hdr_val", value.err_hdr_val);
    }
    return event;
  }
  switch (value.type) {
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
        if (value.ts.bits_changed == 64U) {
          event.value = value.ts.timestamp;
        } else {
          hexField(event, "packet.ts.timestamp", value.ts.timestamp);
        }
        field(event, "timestamp_complete", value.ts.bits_changed == 64U ? "1" : "unknown");
        timing(event, true, "protocol");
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
      hexField(event, "packet.event_val", value.event_val);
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
      event.packet = value.elem_type == OCSD_GEN_TRC_ELEM_NO_SYNC ? "no_sync" : "eo_trace";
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
      event.packet = "trace_on";
      switch (value.trace_on_reason) {
        case TRACE_ON_NORMAL: field(event, "reason", "normal"); break;
        case TRACE_ON_OVERFLOW: field(event, "reason", "overflow"); break;
        case TRACE_ON_EX_DEBUG: field(event, "reason", "debug_exit"); break;
        default: field(event, "reason", "unknown"); break;
      }
      break;
    case OCSD_GEN_TRC_ELEM_PE_CONTEXT:
      event.packet = "pe_context";
      context(event, value.context);
      break;
    case OCSD_GEN_TRC_ELEM_INSTR_RANGE:
    case OCSD_GEN_TRC_ELEM_I_RANGE_NOPATH:
      event.packet = value.elem_type == OCSD_GEN_TRC_ELEM_INSTR_RANGE ? "instr_range" : "i_range_nopath";
      event.pc = value.st_addr;
      event.address = value.en_addr;
      field(event, "element.num_instr_range", value.num_instr_range);
      if (value.elem_type == OCSD_GEN_TRC_ELEM_INSTR_RANGE) {
        field(event, "last_executed", value.last_instr_exec);
        field(event, "last_size", value.last_instr_sz);
        field(event, "last_conditional", value.last_instr_cond);
        field(event, "last_type", value.last_i_type);
        field(event, "last_subtype", value.last_i_subtype);
      }
      break;
    case OCSD_GEN_TRC_ELEM_ADDR_NACC:
      event.packet = "addr_nacc";
      event.address = value.st_addr;
      // ETMv3 uses the union member to describe the failed memory access, not an exception.
      if (core == EtmCore::CortexM4) {
        field(event, "element.exception_number", value.exception_number);
      }
      break;
    case OCSD_GEN_TRC_ELEM_EXCEPTION:
      event.packet = "exception";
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
      event.packet = "exception_ret";
      field(event, "return_marker", 1U);
      break;
    case OCSD_GEN_TRC_ELEM_TIMESTAMP:
      event.packet = "timestamp";
      event.value = value.timestamp;
      timing(event, true, "preceding_elements");
      break;
    case OCSD_GEN_TRC_ELEM_CYCLE_COUNT:
      event.packet = "cycle_count";
      event.value = value.cycle_count;
      timing(event, false, "preceding_instruction_range");
      break;
    case OCSD_GEN_TRC_ELEM_EVENT:
      event.packet = "event";
      field(event, "element.trace_event.ev_type", value.trace_event.ev_type);
      if (value.trace_event.ev_type == EVENT_NUMBERED) {
        field(event, "element.trace_event.ev_number", value.trace_event.ev_number);
      }
      break;
    case OCSD_GEN_TRC_ELEM_SYNC_MARKER:
      event.packet = "sync_marker";
      field(event, "element.sync_marker.type", value.sync_marker.type);
      field(event, "element.sync_marker.value", value.sync_marker.value);
      break;
    case OCSD_GEN_TRC_ELEM_ADDR_UNKNOWN:
      event.packet = "addr_unknown";
      field(event, "reason", "address_unknown");
      break;
    case OCSD_GEN_TRC_ELEM_UNKNOWN:
      event.packet = "unknown";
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
