/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "EtmTraceDecoder.h"

#include "EtmInstructionDecoder.h"
#include "EtmRecordMapper.h"
#include "EtmRecordStore.h"
#include "Messages.h"
#include "OpenCsdErrorController.h"
#include "OpenCsdTreeSession.h"
#include "common/trc_gen_elem.h"
#include "interfaces/trc_pkt_raw_in_i.h"
#include "opencsd/etmv3/trc_cmp_cfg_etmv3.h"
#include "opencsd/etmv3/trc_pkt_elem_etmv3.h"
#include "opencsd/etmv4/trc_cmp_cfg_etmv4.h"
#include "opencsd/etmv4/trc_pkt_elem_etmv4i.h"

#include <algorithm>
#include <limits>
#include <set>
#include <stdexcept>
#include <utility>

/** @brief Retains independently confirmed, bounded state for one configured Trace ID. */
struct EtmTraceDecoder::Source {
  Source(EtmDecodeSource config, const StorageOptions& storage)
    : config(std::move(config)), packets(storage.memoryLimit, storage.streamFactory),
      elements(storage.memoryLimit, storage.streamFactory) {}
  EtmDecodeSource config;
  EtmRecordMapper::TimestampState timestamp;
  std::unique_ptr<V3Monitor> v3;
  std::unique_ptr<V4Monitor> v4;
  EtmRecordStore packets;
  EtmRecordStore elements;
  std::unique_ptr<EtmRecordStore> packetTransaction;
  std::unique_ptr<EtmRecordStore> elementTransaction;
  std::optional<std::uint64_t> cutoff;
  std::set<std::uint64_t> malformedPackets;
  std::optional<std::uint64_t> recoveryStart;
  std::uint64_t lastOrigin = 0U;
  std::uint64_t bytesReceived = 0U;
  std::optional<ocsd_trc_index_t> lastInputIndex;
  std::uint64_t skippedBytes = 0U;
  bool synchronized = false;
  bool traceInfoSeen = false;
  bool addressSeen = false;
  bool contextSeen = false;
  bool packetError = false;
  bool gapReported = false;
  bool terminalDiscard = false;
  bool unresolved = false;
  bool incompletePacket = false;
  bool endFailed = false;
  std::string endErrorMessage;
};

/** @brief Copies ETMv3 packet fields and bytes before the callback storage changes. */
class EtmTraceDecoder::V3Monitor final : public IPktRawDataMon<EtmV3TrcPacket> {
public:
  V3Monitor(EtmTraceDecoder& owner, Source& source) : m_owner(owner), m_source(source) {}
  void RawPacketDataMon(ocsd_datapath_op_t operation, ocsd_trc_index_t index, const EtmV3TrcPacket* packet,
                         std::uint32_t size, const std::uint8_t* bytes) noexcept override
  {
    if (operation != OCSD_OP_DATA || packet == nullptr) {
      return;
    }
    try {
      const auto& data = static_cast<const ocsd_etmv3_pkt&>(*packet);
      const bool synchronized = (data.type == ETM3_PKT_I_SYNC || data.type == ETM3_PKT_I_SYNC_CYCLE) &&
                                 !data.isync_info.no_address && data.addr.valid_bits >= 32U;
      m_owner.capturePacket(m_source, index,
          EtmRecordMapper::packet(m_source.config.decoder.core, data, size, bytes, &m_source.timestamp),
          synchronized ? 7U : 0U);
    } catch (...) {
      m_owner.captureFailure();
    }
  }
private:
  EtmTraceDecoder& m_owner;
  Source& m_source;
};

/** @brief Copies ETMv4 packet fields and bytes before the callback storage changes. */
class EtmTraceDecoder::V4Monitor final : public IPktRawDataMon<EtmV4ITrcPacket> {
public:
  V4Monitor(EtmTraceDecoder& owner, Source& source) : m_owner(owner), m_source(source) {}
  void RawPacketDataMon(ocsd_datapath_op_t operation, ocsd_trc_index_t index, const EtmV4ITrcPacket* packet,
                         std::uint32_t size, const std::uint8_t* bytes) noexcept override
  {
    if (operation != OCSD_OP_DATA || packet == nullptr) {
      return;
    }
    try {
      const auto& data = static_cast<const ocsd_etmv4_i_pkt&>(*packet);
      std::uint8_t synchronization = data.type == ETM4_PKT_I_TRACE_INFO ? 1U : 0U;
      const bool address = (data.type >= ETM4_PKT_I_ADDR_CTXT_L_32IS0 &&
                            data.type <= ETM4_PKT_I_ADDR_CTXT_L_64IS1) ||
                           data.type == ETM4_PKT_I_ADDR_MATCH || data.type == ETM4_PKT_I_ADDR_S_IS0 ||
                           data.type == ETM4_PKT_I_ADDR_S_IS1 || data.type == ETM4_PKT_I_ADDR_L_32IS0 ||
                           data.type == ETM4_PKT_I_ADDR_L_32IS1 || data.type == ETM4_PKT_I_ADDR_L_64IS0 ||
                           data.type == ETM4_PKT_I_ADDR_L_64IS1;
      if (address && data.v_addr.valid_bits >= 32U) {
        synchronization |= 2U;
      }
      if ((data.type == ETM4_PKT_I_CTXT || (data.type >= ETM4_PKT_I_ADDR_CTXT_L_32IS0 &&
                                          data.type <= ETM4_PKT_I_ADDR_CTXT_L_64IS1)) &&
          data.pkt_valid.bits.context_valid) {
        synchronization |= 4U;
      }
      m_owner.capturePacket(m_source, index,
          EtmRecordMapper::packet(m_source.config.decoder.core, static_cast<const ocsd_etmv4_i_pkt&>(*packet),
                                  size, bytes, &m_source.timestamp), synchronization);
    } catch (...) {
      m_owner.captureFailure();
    }
  }
private:
  EtmTraceDecoder& m_owner;
  Source& m_source;
};

EtmTraceDecoder::EtmTraceDecoder(std::vector<EtmDecodeSource> sources, EtmOutputMode mode,
                                 TraceEventSink& output, DiagnosticSink& diagnostics)
  : EtmTraceDecoder(std::move(sources), mode, output, diagnostics, StorageOptions{})
{
}

EtmTraceDecoder::EtmTraceDecoder(std::vector<EtmDecodeSource> sources, EtmOutputMode mode,
                                 TraceEventSink& output, DiagnosticSink& diagnostics, StorageOptions storage)
  : m_mode(mode), m_output(output), m_diagnostics(diagnostics), m_storage(std::move(storage))
{
  for (auto& sourceConfig : sources) {
    if (!sourceConfig.route.traceBusId.has_value() || contains(*sourceConfig.route.traceBusId)) {
      throw std::invalid_argument(formatMessage(MessageId::EtmUniqueTraceIdsRequired));
    }
    m_sources.push_back(std::make_unique<Source>(std::move(sourceConfig), m_storage));
  }
}

EtmTraceDecoder::~EtmTraceDecoder() = default;

bool EtmTraceDecoder::contains(std::uint8_t channel) const noexcept
{
  return std::any_of(m_sources.begin(), m_sources.end(), [channel](const auto& source) {
    return source->config.route.traceBusId == channel;
  });
}

EtmTraceDecoder::Source& EtmTraceDecoder::source(std::uint8_t channel)
{
  for (auto& source : m_sources) {
    if (source->config.route.traceBusId == channel) {
      return *source;
    }
  }
  throw std::invalid_argument(formatMessage(MessageId::EtmSourceUnknown));
}

void EtmTraceDecoder::createDecoders(OpenCsdTreeSession& tree, OpenCsdErrorController& errors,
                                    const std::vector<TraceRouteIdentity>& routes)
{
  m_errors = &errors;
  for (const auto& route : routes) {
    if (route.traceBusId && !contains(*route.traceBusId)) {
      m_itmChannels.insert(*route.traceBusId);
    }
  }
  bool hasImages = false;
  for (auto& owned : m_sources) {
    auto& source = *owned;
    const auto& registers = source.config.decoder.registers;
    const auto channel = *source.config.route.traceBusId;
    const bool full = m_mode == EtmOutputMode::Instructions && source.config.image;
    const auto flags = (full ? OCSD_CREATE_FLG_FULL_DECODER | OCSD_OPFLG_PKTDEC_HALT_BAD_PKTS |
                                OCSD_OPFLG_PKTDEC_ERROR_BAD_PKTS : OCSD_CREATE_FLG_PACKET_PROC) |
                        OCSD_OPFLG_PKTPROC_ERR_BAD_PKTS | OCSD_OPFLG_PKTPROC_NOFWD_BAD_PKTS;
    hasImages = hasImages || full;
    if (source.config.decoder.core == EtmCore::CortexM4) {
      ocsd_etmv3_cfg config{};
      config.arch_ver = ARCH_V7;
      config.core_prof = profile_CortexM;
      config.reg_trc_id = channel;
      config.reg_idr = registers.at("ETMIDR");
      config.reg_ccer = registers.at("ETMCCER");
      config.reg_ctrl = registers.at("ETMCR");
      source.v3 = std::make_unique<V3Monitor>(*this, source);
      const EtmV3Config decoderConfig(&config);
      source.timestamp.width = decoderConfig.TSPkt64() ? 64U : 48U;
      tree.createDecoder(OCSD_BUILTIN_DCD_ETMV3, flags, decoderConfig);
      tree.attachDecoderCallbacks(channel, *source.v3);
    } else {
      ocsd_etmv4_cfg config{};
      config.arch_ver = ARCH_V7;
      config.core_prof = profile_CortexM;
      config.reg_traceidr = channel;
      config.reg_idr0 = registers.at("TRCIDR0");
      config.reg_idr1 = registers.at("TRCIDR1");
      config.reg_idr2 = registers.at("TRCIDR2");
      config.reg_idr8 = registers.at("TRCIDR8");
      config.reg_idr9 = registers.at("TRCIDR9");
      config.reg_idr10 = registers.at("TRCIDR10");
      config.reg_idr11 = registers.at("TRCIDR11");
      config.reg_idr12 = registers.at("TRCIDR12");
      config.reg_idr13 = registers.at("TRCIDR13");
      config.reg_configr = registers.at("TRCCONFIGR");
      source.v4 = std::make_unique<V4Monitor>(*this, source);
      const EtmV4Config decoderConfig(&config);
      source.timestamp.width = decoderConfig.TimeStampSize();
      tree.createDecoder(OCSD_BUILTIN_DCD_ETMV4I, flags, decoderConfig);
      tree.attachDecoderCallbacks(channel, *source.v4);
    }
  }
  if (hasImages) {
    tree.addTraceIdMemoryAccessor(&EtmTraceDecoder::readMemory, this);
  }
}

std::uint32_t EtmTraceDecoder::readMemory(const void* context, ocsd_vaddr_t address, ocsd_mem_space_acc_t,
                                         std::uint8_t channel, std::uint32_t size, std::uint8_t* bytes)
{
  const auto& decoder = *static_cast<const EtmTraceDecoder*>(context);
  for (const auto& source : decoder.m_sources) {
    if (source->config.route.traceBusId == channel && source->config.image) {
      return static_cast<std::uint32_t>(source->config.image->read(address, bytes, size));
    }
  }
  return 0U;
}

void EtmTraceDecoder::beginOperation()
{
  m_callbackFailure = nullptr;
  m_endOfTrace = false;
  m_sourceEndAllowed = false;
  for (auto& source : m_sources) {
    source->cutoff.reset();
    source->malformedPackets.clear();
    source->incompletePacket = false;
    source->endErrorMessage.clear();
    source->packetTransaction = std::make_unique<EtmRecordStore>(m_storage.memoryLimit, m_storage.streamFactory);
    source->elementTransaction = std::make_unique<EtmRecordStore>(m_storage.memoryLimit, m_storage.streamFactory);
  }
}

void EtmTraceDecoder::captureFailure() noexcept
{
  if (!m_callbackFailure) {
    m_callbackFailure = std::current_exception();
  }
}

void EtmTraceDecoder::capturePacket(Source& source, std::uint64_t index, EtmTraceEvent packet,
                                    std::uint8_t synchronization)
{
  source.lastOrigin = index;
  if (EtmRecordMapper::isError(packet)) {
    source.packetError = true;
    source.cutoff = source.cutoff.has_value() ? std::min(*source.cutoff, index) : index;
    if (packet.packet == "INCOMPLETE_EOT." || packet.packet == "I_INCOMPLETE_EOT") {
      source.incompletePacket = true;
    } else {
      source.malformedPackets.insert(index);
    }
  }
  EtmRecord record;
  record.origin = index;
  record.synchronization = synchronization;
  record.output = std::move(packet);
  source.packetTransaction->append(record);
}

ocsd_datapath_resp_t EtmTraceDecoder::element(ocsd_trc_index_t index, std::uint8_t channel,
                                             const OcsdTraceElement& element)
{
  auto& state = source(channel);
  EtmRecord record;
  const auto& data = static_cast<const ocsd_generic_trace_elem&>(element);
  record.origin = data.elem_type == OCSD_GEN_TRC_ELEM_EO_TRACE ? state.lastOrigin : index;
  if (data.elem_type == OCSD_GEN_TRC_ELEM_NO_SYNC && state.recoveryStart) {
    record.origin = std::max(record.origin, *state.recoveryStart);
  }
  // The instruction decoder reads range flags directly from the stored element.
  if (data.elem_type != OCSD_GEN_TRC_ELEM_INSTR_RANGE) {
    record.output = EtmRecordMapper::element(state.config.decoder.core, data);
  }
  record.element = data;
  record.element->ptr_extended_data = nullptr;
  record.element->extended_data = 0U;
  state.elementTransaction->append(record);
  return OCSD_RESP_CONT;
}

void EtmTraceDecoder::receivedData(std::uint8_t channel, ocsd_trc_index_t index, std::uint32_t size)
{
  auto& state = source(channel);
  if (state.lastInputIndex != index) {
    state.bytesReceived += size;
    state.lastInputIndex = index;
  }
}

bool EtmTraceDecoder::isRecoverableError(const OpenCsdErrorRecord& error) const noexcept
{
  if (m_endOfTrace || !error.channel || !error.hasIndex) {
    return false;
  }
  for (const auto& owned : m_sources) {
    const auto& state = *owned;
    if (state.config.route.traceBusId != error.channel) {
      continue;
    }
    switch (error.code) {
      case OCSD_ERR_BAD_PACKET_SEQ:
        // Q decoding is outside the qualified Cortex-M profile. OpenCSD uses
        // the same code for its missing-address error as ordinary packet loss.
        return error.message != "Address missing in Q packet.";
      case OCSD_ERR_INVALID_PCKT_HDR:
        return true;
      case OCSD_ERR_BAD_DECODE_PKT:
        // A matching parser status excludes the decoder's UNSET/EXTENSION
        // invariant failures, which share this native error code.
        return state.malformedPackets.count(error.index) != 0U;
      case OCSD_ERR_COMMIT_PKT_OVERRUN:
        return state.config.decoder.core == EtmCore::CortexM7 && m_mode == EtmOutputMode::Instructions &&
               state.config.image != nullptr;
      case OCSD_ERR_I_RANGE_LIMIT_OVERRUN: {
        const auto control = state.config.decoder.registers.find("TRCCONFIGR");
        return state.config.decoder.core == EtmCore::CortexM7 && m_mode == EtmOutputMode::Instructions && state.config.image &&
               control != state.config.decoder.registers.end() && (control->second & (3U << 13U)) == 0U;
      }
      case OCSD_ERR_RET_STACK_OVERFLOW: {
        const auto control = state.config.decoder.registers.find("TRCCONFIGR");
        return state.config.decoder.core == EtmCore::CortexM7 && m_mode == EtmOutputMode::Instructions && state.config.image &&
               control != state.config.decoder.registers.end() && (control->second & (1U << 12U)) != 0U;
      }
      default:
        return false;
    }
  }
  return false;
}

bool EtmTraceDecoder::isSourceEndError(const OpenCsdErrorRecord& error) const noexcept
{
  if (!m_endOfTrace || !m_sourceEndAllowed || error.code != OCSD_ERR_DATA_DECODE_FATAL ||
      !error.channel || !error.hasIndex) {
    return false;
  }
  for (const auto& state : m_sources) {
    if (state->config.route.traceBusId == error.channel) {
      return state->incompletePacket && error.index == state->lastOrigin && error.message == state->endErrorMessage;
    }
  }
  return false;
}

void EtmTraceDecoder::resetRoute(std::uint8_t channel, ocsd_trc_index_t index)
{
  auto& state = source(channel);
  if (!state.recoveryStart) {
    state.recoveryStart = index;
  }
  state.synchronized = false;
  state.timestamp.complete = false;
  state.traceInfoSeen = false;
  state.addressSeen = false;
  state.contextSeen = false;
  state.terminalDiscard = false;
  state.unresolved = false;
  EtmRecord boundary;
  boundary.origin = index;
  boundary.element.emplace();
  boundary.element->elem_type = OCSD_GEN_TRC_ELEM_NO_SYNC;
  boundary.element->unsync_eot_info = UNSYNC_BAD_PACKET;
  boundary.output = EtmRecordMapper::element(state.config.decoder.core, *boundary.element);
  state.elements.append(boundary);
}

ocsd_datapath_resp_t EtmTraceDecoder::completeOperation(ocsd_datapath_resp_t response, bool endOfTrace)
{
  m_endOfTrace = endOfTrace;
  m_sourceEndAllowed = !OCSD_DATA_RESP_IS_WAIT(response) &&
    (!OCSD_DATA_RESP_IS_FATAL(response) || response == OCSD_RESP_FATAL_INVALID_DATA) && !m_callbackFailure;
  auto decision = m_errors->decide(response);
  for (const auto& owned : m_sources) {
    auto& state = *owned;
    if (state.incompletePacket) {
      OpenCsdErrorRecord error;
      error.code = OCSD_ERR_DATA_DECODE_FATAL;
      error.channel = state.config.route.traceBusId;
      error.hasIndex = true;
      error.index = state.lastOrigin;
      error.message = formatMessage(MessageId::EtmInvalidPacket, MessageStyle::Detailed, {"incomplete_eot"});
      state.endErrorMessage = error.message;
      m_errors->recordError(std::move(error));
    }
    for (const auto origin : state.malformedPackets) {
      const bool reported = std::any_of(decision.errors.begin(), decision.errors.end(), [&](const auto& error) {
        return error.channel == state.config.route.traceBusId && error.hasIndex && error.index == origin &&
               (error.severity == OCSD_ERR_SEV_ERROR || error.severity == OCSD_ERR_SEV_WARN);
      });
      if (!reported) {
        OpenCsdErrorRecord error;
        error.code = OCSD_ERR_BAD_DECODE_PKT;
        error.channel = state.config.route.traceBusId;
        error.hasIndex = true;
        error.index = origin;
        error.message = formatMessage(MessageId::EtmMalformedPacketStatus);
        m_errors->recordError(std::move(error));
      }
    }
  }
  decision = m_errors->decide(response);
  bool fatal = (OCSD_DATA_RESP_IS_FATAL(response) && response != OCSD_RESP_FATAL_INVALID_DATA) ||
               m_callbackFailure != nullptr;
  bool recoverable = false;
  bool etmFailure = false;
  for (const auto& error : decision.errors) {
    const bool etm = error.channel.has_value() && contains(*error.channel);
    const bool relevant = error.severity == OCSD_ERR_SEV_ERROR ||
      (etm && error.severity == OCSD_ERR_SEV_WARN && error.code != OCSD_OK && error.code != OCSD_ERR_MEM_NACC);
    if (!relevant) {
      continue;
    }
    const bool qualified = etm ? isRecoverableError(error) || isSourceEndError(error)
                              : error.channel && m_itmChannels.count(*error.channel) != 0U &&
                                OpenCsdErrorController::isRecoverableStreamError(error.code);
    recoverable = recoverable || qualified;
    fatal = fatal || !qualified;
    if (etm) {
      auto& state = source(*error.channel);
      state.packetError = true;
      const auto cutoff = error.hasIndex ? error.index : 0U;
      state.cutoff = state.cutoff.has_value() ? std::min(*state.cutoff, cutoff) : cutoff;
      etmFailure = true;
    }
  }
  fatal = fatal || (OpenCsdErrorController::responseReportsError(response) && !recoverable);
  for (auto& owned : m_sources) {
    auto& state = *owned;
    state.endFailed = state.endFailed || (endOfTrace && state.incompletePacket);
    const bool recovering = state.recoveryStart.has_value();
    std::optional<std::uint64_t> resumeOrigin;
    EtmRecordStore operationDiagnostics(m_storage.memoryLimit, m_storage.streamFactory);
    state.packetTransaction->rewind();
    while (auto record = state.packetTransaction->next()) {
      if (EtmRecordMapper::isNotSync(record->output) && !state.synchronized && !state.recoveryStart) {
        state.skippedBytes += record->output.packetSize.value_or(0U);
      }
      if (!recovering && (m_mode == EtmOutputMode::Packets || !state.config.image) &&
          EtmRecordMapper::synchronizes(record->output)) {
        state.synchronized = true;
      }
      if (!fatal && (!state.cutoff.has_value() || record->origin < *state.cutoff)) {
        if ((record->synchronization & 1U) != 0U) {
          state.traceInfoSeen = true;
          state.addressSeen = false;
          state.contextSeen = false;
        }
        state.addressSeen = state.addressSeen || (record->synchronization & 2U) != 0U;
        state.contextSeen = state.contextSeen || (record->synchronization & 4U) != 0U;
        const bool aligned = state.config.eventOnly &&
            (record->output.packet == "A_SYNC" || record->output.packet == "I_ASYNC");
        if (aligned || (state.traceInfoSeen && state.addressSeen && state.contextSeen)) {
          // Context can remain speculative until a terminal DISCARD. Its complete
          // observed protocol state still proves that synchronization was reached.
          state.synchronized = true;
          if (state.recoveryStart) {
            record->recoveryStart = state.recoveryStart;
            state.recoveryStart.reset();
            resumeOrigin = record->origin;
          }
        }
      }
      if (record->output.packet != "IGNORE" && record->output.packet != "I_IGNORE" &&
          !EtmRecordMapper::isStatus(record->output)) {
        state.terminalDiscard = record->output.packet == "I_DISCARD";
      }
      if (EtmRecordMapper::isError(record->output)) {
        EtmRecord issueRecord;
        issueRecord.origin = record->origin;
        issueRecord.diagnosticError = true;
        issueRecord.output.packet = formatMessage(MessageId::EtmInvalidPacket, MessageStyle::Detailed, {record->output.packet});
        operationDiagnostics.append(issueRecord);
      }
      state.packets.append(*record);
    }
    state.packetTransaction->close();
    state.elementTransaction->rewind();
    while (auto record = state.elementTransaction->next()) {
      if (fatal || state.endFailed || (state.cutoff.has_value() && record->origin >= *state.cutoff)) {
        continue;
      }
      if (record->element.has_value()) {
        const auto type = record->element->elem_type;
        if (recovering && type == OCSD_GEN_TRC_ELEM_INSTR_RANGE &&
            (!resumeOrigin || record->origin < *resumeOrigin)) {
          continue;
        }
        if (type == OCSD_GEN_TRC_ELEM_PE_CONTEXT || type == OCSD_GEN_TRC_ELEM_INSTR_RANGE ||
            type == OCSD_GEN_TRC_ELEM_TRACE_ON) {
          state.synchronized = state.synchronized || !state.recoveryStart.has_value();
        }
      }
      for (const auto& field : record->output.fields) {
        if (field.first == "unresolved" && field.second == "1") {
          state.unresolved = true;
        }
      }
      state.elements.append(*record);
    }
    state.elementTransaction->close();
    operationDiagnostics.rewind();
    while (auto record = operationDiagnostics.next()) {
      state.elements.append(*record);
    }
    operationDiagnostics.close();
    etmFailure = etmFailure || state.cutoff.has_value();
  }
  if (m_callbackFailure) {
    std::rethrow_exception(m_callbackFailure);
  }
  if (OCSD_DATA_RESP_IS_FATAL(response) && response != OCSD_RESP_FATAL_INVALID_DATA) {
    return response;
  }
  return fatal || etmFailure ? OCSD_RESP_FATAL_INVALID_DATA : response;
}

void EtmTraceDecoder::emit(Source& source, std::uint64_t origin, EtmTraceEvent record)
{
  TraceEvent event(std::move(record));
  event.index = origin;
  event.route = source.config.route;
  m_output.append(event);
}

void EtmTraceDecoder::report(Source& source, DiagnosticSink::Severity severity, std::string message)
{
  std::vector<std::pair<std::string, std::string>> context;
  context.emplace_back("stream", std::to_string(*source.config.route.traceBusId));
  if (source.config.processorName.has_value()) {
    context.emplace_back("pname", *source.config.processorName);
  }
  m_diagnostics.report({severity, std::move(message), std::move(context)});
}

void EtmTraceDecoder::issue(Source& source, std::uint64_t origin, TraceMessage message)
{
  TraceIssueEvent payload;
  payload.code = std::holds_alternative<TraceRecovery>(message.data) ? TraceIssueCode::DataLoss
                                                                  : TraceIssueCode::OpenCsdDecodeError;
  payload.message = std::move(message);
  TraceEvent event(std::move(payload));
  event.index = origin;
  event.route = source.config.route;
  m_output.append(event);
}

void EtmTraceDecoder::emitCycles(Source& state, std::uint64_t origin, std::uint32_t delta)
{
  EtmTraceEvent cycles;
  cycles.core = state.config.decoder.core;
  cycles.packet = "CYCLE_COUNT";
  cycles.value = delta;
  emit(state, origin, std::move(cycles));
}

void EtmTraceDecoder::emitPacket(Source& state, std::uint64_t origin, EtmTraceEvent packet, bool fallback)
{
  const bool timestamp = packet.packet == "TIMESTAMP" || packet.packet == "I_TIMESTAMP";
  const auto ticks = timestamp ? packet.value : std::nullopt;
  const auto delta = packet.timestampCycles;
  const bool event = packet.packet == "I_EVENT";
  const auto mask = event ? packet.value.value_or(0U) : 0U;
  const bool halt = packet.packet == "TRIGGER" || (mask & 1U) != 0U;
  const bool sync = packet.packet == "I_SYNC" || packet.packet == "I_SYNC_CYCLE";
  const bool overflow = packet.packet == "I_OVERFLOW" || (sync && packet.index == iSync_TraceRestartAfterOverflow);
  const bool status = EtmRecordMapper::isStatus(packet);
  const bool packets = m_mode == EtmOutputMode::Packets || fallback;
  if (event && !packets) {
    packet.value.reset();
    packet.packetSize.reset();
    packet.packetBytes.clear();
    for (std::uint32_t bit = 0U; bit < 4U; ++bit) {
      if ((mask & (1U << bit)) != 0U) {
        packet.index = bit;
        emit(state, origin, packet);
      }
    }
  } else if (packets || status || timestamp || sync || halt || packet.packet == "I_TRACE_ON" ||
             EtmRecordMapper::cancels(packet)) {
    emit(state, origin, std::move(packet));
  }
  if (ticks) {
    TraceEvent global(GlobalTimestampTraceEvent{*ticks});
    global.route = state.config.route;
    global.index = origin;
    m_output.append(global);
  }
  if (delta && m_mode == EtmOutputMode::Instructions) {
    emitCycles(state, origin, *delta);
  }
  if (overflow) {
    TraceEvent loss(OverflowTraceEvent{});
    loss.route = state.config.route;
    loss.index = origin;
    m_output.append(loss);
  }
  if (halt && !state.config.haltRefs.empty()) {
    EtmTraceEvent trigger;
    trigger.core = state.config.decoder.core;
    trigger.trigger = true;
    if (state.config.haltRefs.size() == 1U) {
      trigger.fields.emplace_back("ref", state.config.haltRefs.front());
    }
    emit(state, origin, std::move(trigger));
  }
}

void EtmTraceDecoder::replay(Source& state)
{
  const bool hasImage = m_mode == EtmOutputMode::Instructions && state.config.image;
  std::unique_ptr<EtmInstructionDecoder> classifier;
  if (hasImage) {
    const auto control = state.config.decoder.registers.at(
        state.config.decoder.core == EtmCore::CortexM4 ? "ETMCR" : "TRCCONFIGR");
    classifier = std::make_unique<EtmInstructionDecoder>(state.config.decoder.core, *state.config.image, control);
  }
  state.packets.rewind();
  state.elements.rewind();
  auto packet = state.packets.next();
  auto element = state.elements.next();
  bool gap = false;
  std::optional<std::uint64_t> lastElementOrigin;
  while (packet.has_value() || element.has_value()) {
    const auto origin = packet.has_value() ? packet->origin : element->origin;
    const bool wasInGap = gap;
    bool gapAtOrigin = false;
    if (packet && packet->recoveryStart) {
      issue(state, packet->origin, TraceRecovery{TraceRecoveryKind::EtmResumed,
            *packet->recoveryStart, packet->origin, 0U});
    }
    while (element.has_value() && (!packet.has_value() || element->origin <= origin)) {
      if (lastElementOrigin.has_value() && element->origin < *lastElementOrigin) {
        throw std::runtime_error(formatMessage(MessageId::EtmRecordOrder));
      }
      lastElementOrigin = element->origin;
      if (element->diagnosticError.has_value()) {
        issue(state, element->origin, element->output.packet);
      } else if (element->element.has_value()) {
        const auto& generic = *element->element;
        if (generic.elem_type == OCSD_GEN_TRC_ELEM_INSTR_RANGE && classifier) {
          const auto result = classifier->expand(generic, [&](EtmTraceEvent instruction) {
            emit(state, element->origin, std::move(instruction));
          });
          if (result == EtmInstructionDecoder::ExpandResult::Complete) {
            gap = false;
          } else {
            gap = true;
            gapAtOrigin = gapAtOrigin || element->origin == origin;
          }
        } else {
          if (classifier) {
            classifier->observe(generic);
          }
          if (generic.elem_type == OCSD_GEN_TRC_ELEM_ADDR_NACC) {
            gap = true;
            gapAtOrigin = gapAtOrigin || element->origin == origin;
          } else if (generic.elem_type == OCSD_GEN_TRC_ELEM_NO_SYNC) {
            gap = false;
          }
          // Packet callbacks own events and timestamps, even when the generic decoder
          // delays their delivery. A wire trace-on replaces its generic notification.
          const bool traceOn = generic.elem_type == OCSD_GEN_TRC_ELEM_TRACE_ON && packet &&
              packet->origin == element->origin && packet->output.packet == "I_TRACE_ON";
          if (hasImage && generic.elem_type != OCSD_GEN_TRC_ELEM_EVENT &&
              generic.elem_type != OCSD_GEN_TRC_ELEM_TIMESTAMP &&
              generic.elem_type != OCSD_GEN_TRC_ELEM_I_RANGE_NOPATH && !traceOn) {
            emit(state, element->origin, std::move(element->output));
          }
        }
        if (hasImage && generic.has_cc && generic.elem_type != OCSD_GEN_TRC_ELEM_CYCLE_COUNT &&
            generic.elem_type != OCSD_GEN_TRC_ELEM_TIMESTAMP) {
          emitCycles(state, element->origin, generic.cycle_count);
        }
      }
      element = state.elements.next();
    }
    if (packet.has_value()) {
      const bool fallback = hasImage && (gap || gapAtOrigin);
      if (fallback && !wasInGap) {
        packet->output.fields.emplace_back("image_gap", "1");
      }
      if (fallback && !state.gapReported) {
        state.gapReported = true;
        report(state, DiagnosticSink::Severity::Warning, formatMessage(MessageId::EtmImageGap));
      }
      emitPacket(state, packet->origin, std::move(packet->output), fallback);
      packet = state.packets.next();
    }
  }
}

void EtmTraceDecoder::finish(bool normalEnd)
{
  if (m_finished) {
    return;
  }
  m_finished = true;
  std::exception_ptr firstFailure;
  for (auto& source : m_sources) {
    try {
      replay(*source);
      const bool sourceNormalEnd = normalEnd && !source->endFailed;
      if (sourceNormalEnd && source->recoveryStart) {
        issue(*source, source->lastOrigin, TraceRecovery{TraceRecoveryKind::EtmUnresolved,
            *source->recoveryStart, 0U, 0U});
      }
      if (sourceNormalEnd && source->bytesReceived != 0U && !source->synchronized && !source->packetError) {
        issue(*source, source->lastOrigin, formatMessage(MessageId::EtmNoSync));
      }
      if (source->skippedBytes != 0U && source->synchronized) {
        report(*source, DiagnosticSink::Severity::Info, formatMessage(MessageId::EtmInitialNotSync));
      }
      if (sourceNormalEnd && source->terminalDiscard && source->synchronized) {
        report(*source, DiagnosticSink::Severity::Info, formatMessage(MessageId::EtmTerminalDiscard));
      }
      if (sourceNormalEnd && source->unresolved) {
        report(*source, DiagnosticSink::Severity::Info, formatMessage(MessageId::EtmUnresolvedTail));
      }
    } catch (...) {
      if (!firstFailure) {
        firstFailure = std::current_exception();
      }
    }
    for (auto* store : {&source->packets, &source->elements}) {
      try {
        store->close();
      } catch (...) {
        if (!firstFailure) {
          firstFailure = std::current_exception();
        } else {
          try {
            report(*source, DiagnosticSink::Severity::Error, formatMessage(MessageId::EtmSpoolClose));
          } catch (...) {
            // A failing diagnostic writer must not replace the primary failure
            // or interrupt cleanup of the remaining sources.
          }
        }
      }
    }
  }
  if (firstFailure) {
    std::rethrow_exception(firstFailure);
  }
}
