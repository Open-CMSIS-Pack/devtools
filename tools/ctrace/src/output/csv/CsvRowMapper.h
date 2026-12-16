/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#ifndef CTRACE_SRC_OUTPUT_CSV_CSVROWMAPPER_H
#define CTRACE_SRC_OUTPUT_CSV_CSVROWMAPPER_H

#include "EtmTraceEvent.h"

#include <optional>
#include <string>

struct TraceEvent;
struct TraceByteSkip;
struct TraceRawTail;
struct TraceDecodeAbort;

/** @brief Maps semantic trace events to the stable CSV representation. */
class CsvRowMapper final {
public:
  /** @brief Returns the stable CSV header row. */
  static std::string header(std::optional<EtmOutputMode> etmMode = std::nullopt);
  /** @brief Returns one CSV row for a semantic trace event. */
  static std::string row(const TraceEvent& event, std::optional<EtmOutputMode> etmMode = std::nullopt);
  /** @brief Returns a skipped-byte info row with the observed ID, if any, and no timestamp. */
  static std::string byteSkipRow(const TraceByteSkip& skipped, std::optional<EtmOutputMode> etmMode = std::nullopt);
  /** @brief Returns an incomplete-frame error row without a synthetic route or timestamp. */
  static std::string rawTailRow(const TraceRawTail& tail, std::optional<EtmOutputMode> etmMode = std::nullopt);
  /** @brief Returns a global error row marking partial output, without a synthetic route or timestamp. */
  static std::string decodeAbortRow(const TraceDecodeAbort& failure, std::optional<EtmOutputMode> etmMode = std::nullopt);

private:
  /** @brief Prevents construction of this stateless mapping utility. */
  CsvRowMapper() = delete;
};

#endif  // CTRACE_SRC_OUTPUT_CSV_CSVROWMAPPER_H
