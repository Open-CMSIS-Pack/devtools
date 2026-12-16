/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#ifndef CTRACE_SRC_DECODE_ETMTRACEDECODER_H
#define CTRACE_SRC_DECODE_ETMTRACEDECODER_H

#include "CodeImageProvider.h"
#include "DiagnosticSink.h"
#include "EtmTraceConfig.h"
#include "EtmTraceEvent.h"
#include "EtmRecordStore.h"
#include "TraceEvent.h"
#include "TraceRoute.h"
#include "opencsd/ocsd_if_types.h"
#include "opencsd/trc_gen_elem_types.h"

#include <cstdint>
#include <exception>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

class OpenCsdErrorController;
struct OpenCsdErrorRecord;
class OpenCsdTreeSession;
class OcsdTraceElement;

/** @brief Binds one ETM source to its capture configuration and processor-local image. */
struct EtmDecodeSource {
  TraceRouteIdentity route;
  std::optional<std::string> processorName;
  EtmDecoderConfig decoder;
  std::shared_ptr<const CodeImageProvider> image;
  bool eventOnly = false;
  std::vector<std::string> haltRefs{};
};

/** @brief Collects and confirms ETM callbacks in a shared formatted DecodeTree. */
class EtmTraceDecoder final {
public:
  /** @brief Configures bounded retention and the owned spool used after the memory limit. */
  struct StorageOptions {
    std::size_t memoryLimit = 256U * 1024U;
    EtmRecordStore::StreamFactory streamFactory;
  };

  EtmTraceDecoder(std::vector<EtmDecodeSource> sources, EtmOutputMode mode,
                  TraceEventSink& output, DiagnosticSink& diagnostics);
  EtmTraceDecoder(std::vector<EtmDecodeSource> sources, EtmOutputMode mode,
                  TraceEventSink& output, DiagnosticSink& diagnostics, StorageOptions storage);
  ~EtmTraceDecoder();
  EtmTraceDecoder(const EtmTraceDecoder&) = delete;
  EtmTraceDecoder& operator=(const EtmTraceDecoder&) = delete;

  void createDecoders(OpenCsdTreeSession& tree, OpenCsdErrorController& errors,
                      const std::vector<TraceRouteIdentity>& routes = {});
  bool contains(std::uint8_t channel) const noexcept;
  ocsd_datapath_resp_t element(ocsd_trc_index_t index, std::uint8_t channel, const OcsdTraceElement& element);
  void receivedData(std::uint8_t channel, ocsd_trc_index_t index, std::uint32_t size);
  void beginOperation();
  ocsd_datapath_resp_t completeOperation(ocsd_datapath_resp_t response, bool endOfTrace = false);
  /** @brief Qualifies errors only for this source's supported protocol and observed packet status. */
  bool isRecoverableError(const OpenCsdErrorRecord& error) const noexcept;
  /** @brief Recognizes only the adapter's confirmed, source-local incomplete-packet EOF error. */
  bool isSourceEndError(const OpenCsdErrorRecord& error) const noexcept;
  /** @brief Invalidates source-local state before resetting its external decoder chain. */
  void resetRoute(std::uint8_t channel, ocsd_trc_index_t index);
  /** @brief Replays confirmed records; abort completion never calls the external decoder. */
  void finish(bool normalEnd);

private:
  struct Source;
  class V3Monitor;
  class V4Monitor;
  Source& source(std::uint8_t channel);
  void capturePacket(Source& source, std::uint64_t index, EtmTraceEvent packet,
                      std::uint8_t synchronization = 0U);
  void captureFailure() noexcept;
  static std::uint32_t readMemory(const void* context, ocsd_vaddr_t address, ocsd_mem_space_acc_t space,
                                  std::uint8_t channel, std::uint32_t size, std::uint8_t* bytes);
  void replay(Source& source);
  void emitCycles(Source& source, std::uint64_t origin, std::uint32_t delta);
  void emitPacket(Source& source, std::uint64_t origin, EtmTraceEvent packet, bool fallback);
  void emit(Source& source, std::uint64_t origin, EtmTraceEvent record);
  void report(Source& source, DiagnosticSink::Severity severity, std::string message);
  void issue(Source& source, std::uint64_t origin, TraceMessage message);

  EtmOutputMode m_mode;
  TraceEventSink& m_output;
  DiagnosticSink& m_diagnostics;
  StorageOptions m_storage;
  std::vector<std::unique_ptr<Source>> m_sources;
  std::set<std::uint8_t> m_itmChannels;
  OpenCsdErrorController* m_errors = nullptr;
  std::exception_ptr m_callbackFailure;
  bool m_finished = false;
  bool m_endOfTrace = false;
  bool m_sourceEndAllowed = false;
};

#endif // CTRACE_SRC_DECODE_ETMTRACEDECODER_H
