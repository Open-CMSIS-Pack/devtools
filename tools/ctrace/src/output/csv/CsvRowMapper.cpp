/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "CsvRowMapper.h"

#include "CsvField.h"
#include "DiagnosticMessages.h"
#include "TraceEvent.h"
#include "TraceMessages.h"
#include "TraceSelection.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

/** @brief Identifies columns in the stable ctrace CSV schema. */
enum class CsvColumn : std::size_t {
  Cycles,
  Stream,
  Type,
  Index,
  Value,
  Pc,
  Address,
  Note,
  Count,
};

constexpr std::array<std::string_view, static_cast<std::size_t>(CsvColumn::Count)> kCsvColumnNames{{
    "cycles",
    "stream",
    "type",
    "index",
    "value",
    "pc",
    "address",
    "note",
}};

using CsvRow = std::array<std::string, static_cast<std::size_t>(CsvColumn::Count)>;

template <typename Columns> static std::string joinColumns(const Columns& columns)
{
  std::ostringstream out;
  for (std::size_t index = 0; index < columns.size(); ++index) {
    if (index != 0U) {
      out << ",";
    }
    out << columns[index];
  }
  return out.str();
}

/** @brief Converts a CSV column identifier to its array index. */
static std::size_t column(CsvColumn value)
{
  return static_cast<std::size_t>(value);
}

/** @brief Joins escaped fields into one CSV row. */
static std::string renderCsvRow(const CsvRow& fields)
{
  std::ostringstream out;
  for (std::size_t index = 0; index < fields.size(); ++index) {
    if (index != 0U) {
      out << ",";
    }
    out << Csv::escapeField(fields[index]);
  }
  return out.str();
}

/** @brief Formats an integer as a zero-padded hexadecimal CSV field. */
static std::string hexValue(std::uint64_t value, std::uint32_t widthBytes)
{
  static constexpr char digits[] = "0123456789abcdef";
  const auto width = std::max<std::uint32_t>(2U, widthBytes * 2U);
  std::string out(width, '0');
  for (std::uint32_t index = 0; index < width; ++index) {
    out[width - 1U - index] = digits[value & 0x0fU];
    value >>= 4U;
  }
  return "0x" + out;
}

/** @brief Renders the configured ETM schema while retaining legacy payload column meanings. */
class EtmCsvRow final {
public:
  static std::string render(const CsvRow& fields, std::optional<EtmOutputMode> mode,
                            const EtmTraceEvent* event = nullptr)
  {
    if (!mode.has_value()) {
      if (event != nullptr) {
        throw std::runtime_error(formatMessage(MessageId::CsvEtmModeRequired));
      }
      return renderCsvRow(fields);
    }
    std::vector<std::string> columns(fields.begin(), fields.end() - 1);
    columns.insert(columns.begin() + Packet, "");
    columns.resize(*mode == EtmOutputMode::Instructions ? 9U : 10U);
    columns.push_back(fields.back());
    if (event != nullptr) {
      apply(columns, *event, *mode);
    }
    for (auto& field : columns) {
      field = Csv::escapeField(field);
    }
    return joinColumns(columns);
  }

private:
  enum Column : std::size_t { Type = 2U, Packet, Index, Value, Pc, Address, ExecutionOrSize, PacketBytes };

  static std::string compactHex(std::uint64_t value)
  {
    std::ostringstream result;
    result << "0x" << std::hex << value;
    return result.str();
  }

  static std::string packetBytes(const std::vector<std::uint8_t>& bytes)
  {
    std::string result;
    for (const auto byte : bytes) {
      if (!result.empty()) {
        result += ' ';
      }
      result += hexValue(byte, 1U).substr(2U);
    }
    return result;
  }

  static std::string escapeNote(std::string_view value)
  {
    std::string result;
    for (const auto character : value) {
      switch (character) {
      case '\\': result += "\\\\"; break;
      case ';': result += "\\;"; break;
      case '\r': result += "\\r"; break;
      case '\n': result += "\\n"; break;
      default: result += character; break;
      }
    }
    return result;
  }

  static std::string note(const EtmTraceEvent& event, EtmOutputMode mode)
  {
    std::string result;
    const auto append = [&](std::string_view key, std::string_view value) {
      if (!result.empty()) {
        result += ';';
      }
      result += escapeNote(key) + '=' + escapeNote(value);
    };
    bool hasSize = false;
    bool hasBytes = false;
    for (const auto& [key, value] : event.fields) {
      append(key, value);
      hasSize = hasSize || key == "packet_size";
      hasBytes = hasBytes || key == "packet_bytes";
    }
    if (mode == EtmOutputMode::Instructions) {
      if (event.packetSize.has_value() && !hasSize) {
        append("packet_size", std::to_string(*event.packetSize));
      }
      if (!event.packetBytes.empty() && !hasBytes) {
        append("packet_bytes", packetBytes(event.packetBytes));
      }
    }
    return result;
  }

  static void apply(std::vector<std::string>& columns, const EtmTraceEvent& event, EtmOutputMode mode)
  {
    columns[Type] = event.core == EtmCore::CortexM4 ? "ETMv3" : "ETMv4";
    columns[Packet] = event.packet;
    if (event.exception.has_value()) {
      columns[Index] = std::to_string(*event.exception);
    }
    if (event.value.has_value()) {
      columns[Value] = event.opcodeBytes == 0U ? compactHex(*event.value) : hexValue(*event.value, event.opcodeBytes);
    }
    if (event.pc.has_value()) {
      columns[Pc] = hexValue(*event.pc, *event.pc > 0xffffffffU ? 8U : 4U);
    }
    if (event.address.has_value()) {
      columns[Address] = hexValue(*event.address, *event.address > 0xffffffffU ? 8U : 4U);
    }
    if (mode == EtmOutputMode::Instructions) {
      columns[ExecutionOrSize] = event.execution;
    } else {
      if (event.packetSize.has_value()) {
        columns[ExecutionOrSize] = std::to_string(*event.packetSize);
      }
      columns[PacketBytes] = packetBytes(event.packetBytes);
    }
    columns.back() = note(event, mode);
  }
};

/** @brief Writes one optional raw DWT address fragment using its original width. */
static void writeDwtAddressFragment(CsvRow& row, CsvColumn target,
                                    const std::optional<DwtAddressFragment>& fragment)
{
  if (fragment.has_value()) {
    row[column(target)] = hexValue(fragment->value, fragment->size);
  }
}

/** @brief Maps a semantic exception action to its CSV value. */
static std::string_view exceptionActionCsvValue(ExceptionAction action)
{
  switch (action) {
  case ExceptionAction::Entered:
    return "0x1";
  case ExceptionAction::Exited:
    return "0x2";
  case ExceptionAction::Returned:
    return "0x3";
  case ExceptionAction::Unknown:
    return {};
  }
  return "0x0";
}

/** @brief Writes one ITM software packet to the CSV event columns. */
static void writePayloadColumns(CsvRow& row, const SoftwareTraceEvent& event)
{
  row[column(CsvColumn::Index)] = std::to_string(event.channel);
  row[column(CsvColumn::Value)] = hexValue(event.value, event.size);
}

/** @brief Writes one DWT data packet to the CSV event columns. */
static void writePayloadColumns(CsvRow& row, const DwtDataTraceEvent& event)
{
  row[column(CsvColumn::Index)] = std::to_string(event.comparator);
  row[column(CsvColumn::Value)] = hexValue(event.value, event.size);
  writeDwtAddressFragment(row, CsvColumn::Pc, event.pc);
  writeDwtAddressFragment(row, CsvColumn::Address, event.address);
}

/** @brief Writes one DWT address packet to the CSV event columns. */
static void writePayloadColumns(CsvRow& row, const DwtAddressTraceEvent& event)
{
  row[column(CsvColumn::Index)] = std::to_string(event.comparator);
  writeDwtAddressFragment(row, CsvColumn::Pc, dwtAddressPc(event));
  writeDwtAddressFragment(row, CsvColumn::Address, dwtDataAddress(event));
}

/** @brief Writes one comparator-only DWT match to the CSV event columns. */
static void writePayloadColumns(CsvRow& row, const DwtMatchTraceEvent& event)
{
  row[column(CsvColumn::Index)] = std::to_string(event.comparator);
}

/** @brief Writes one exception transition to the CSV event columns. */
static void writePayloadColumns(CsvRow& row, const ExceptionTraceEvent& event)
{
  row[column(CsvColumn::Index)] = std::to_string(event.number);
  row[column(CsvColumn::Value)] = exceptionActionCsvValue(event.action);
}

/** @brief Writes one DWT event-counter packet to the CSV event columns. */
static void writePayloadColumns(CsvRow& row, const DwtEventTraceEvent& event)
{
  row[column(CsvColumn::Index)] = "0";
  row[column(CsvColumn::Value)] = hexValue(event.counterMask, 1U);
}

/** @brief Writes one PMU trace-on-overflow packet to the CSV event columns. */
static void writePayloadColumns(CsvRow& row, const PmuTraceEvent& event)
{
  row[column(CsvColumn::Index)] = "3";
  row[column(CsvColumn::Value)] = hexValue(event.overflowMask, 1U);
}

/** @brief Writes one periodic PC sample to the CSV event columns. */
static void writePayloadColumns(CsvRow& row, const PcSampleTraceEvent& event)
{
  switch (event.kind) {
  case PcSampleKind::Pc:
    row[column(CsvColumn::Pc)] = hexValue(event.pc, 4U);
    break;
  case PcSampleKind::Sleep:
    row[column(CsvColumn::Note)] = "CPU Sleeping";
    break;
  case PcSampleKind::TraceProhibited:
    row[column(CsvColumn::Note)] = "Trace prohibited";
    break;
  }
}

/** @brief Leaves local timestamp control packets without payload-specific CSV columns. */
static void writePayloadColumns(CsvRow&, const LocalTimestampTraceEvent&)
{
}

/** @brief Writes one global timestamp to the CSV cycle column. */
static void writePayloadColumns(CsvRow& row, const GlobalTimestampTraceEvent& event)
{
  row[column(CsvColumn::Cycles)] = std::to_string(event.value);
}

/** @brief Writes one overflow diagnostic to the CSV note column. */
static void writePayloadColumns(CsvRow& row, const OverflowTraceEvent& event)
{
  row[column(CsvColumn::Note)] = formatTraceMessage(event, TraceMessageStyle::Compact);
}

/** @brief Leaves synchronization control packets without payload-specific CSV columns. */
static void writePayloadColumns(CsvRow&, const SyncTraceEvent&)
{
}

/** @brief Defers issue text until the enclosing event supplies its raw position. */
static void writePayloadColumns(CsvRow&, const TraceIssueEvent&)
{
}

/** @brief Defers ETM payload mapping until the configured schema is available. */
static void writePayloadColumns(CsvRow&, const EtmTraceEvent&)
{
}

/** @brief Maps one semantic trace event to all CSV columns. */
static CsvRow eventToCsvRow(const TraceEvent& event)
{
  CsvRow row{};
  if (event.tcyc.has_value()) {
    row[column(CsvColumn::Cycles)] = std::to_string(*event.tcyc);
  }
  if (event.route.traceBusId.has_value()) {
    row[column(CsvColumn::Stream)] = std::to_string(*event.route.traceBusId);
  }
  if (const auto type = traceEventType(event)) {
    row[column(CsvColumn::Type)] = traceEventTypeName(*type);
  }

  std::visit([&row](const auto& payload) { writePayloadColumns(row, payload); }, event.payload);
  if (const auto* issue = traceEventPayload<TraceIssueEvent>(event)) {
    row[column(CsvColumn::Note)] = formatTraceIssue(*issue, event.index, TraceMessageStyle::Compact);
  }

  return row;
}

std::string CsvRowMapper::header(std::optional<EtmOutputMode> etmMode)
{
  if (etmMode.has_value()) {
    return *etmMode == EtmOutputMode::Instructions
        ? "cycles,stream,type,packet,index,value,pc,address,execution,note"
        : "cycles,stream,type,packet,index,value,pc,address,packet_size,packet_bytes,note";
  }
  return joinColumns(kCsvColumnNames);
}

std::string CsvRowMapper::row(const TraceEvent& event, std::optional<EtmOutputMode> etmMode)
{
  return EtmCsvRow::render(eventToCsvRow(event), etmMode, traceEventPayload<EtmTraceEvent>(event));
}

std::string CsvRowMapper::byteSkipRow(const TraceByteSkip& skipped, std::optional<EtmOutputMode> etmMode)
{
  CsvRow row{};
  if (skipped.traceId.has_value()) {
    row[column(CsvColumn::Stream)] = std::to_string(*skipped.traceId);
  }
  row[column(CsvColumn::Type)] = "info";
  row[column(CsvColumn::Note)] = formatTraceMessage(skipped, TraceMessageStyle::Compact);
  return EtmCsvRow::render(row, etmMode);
}

std::string CsvRowMapper::rawTailRow(const TraceRawTail& tail, std::optional<EtmOutputMode> etmMode)
{
  CsvRow row{};
  row[column(CsvColumn::Type)] = "error";
  row[column(CsvColumn::Note)] = formatTraceMessage(tail, TraceMessageStyle::Compact);
  return EtmCsvRow::render(row, etmMode);
}

std::string CsvRowMapper::decodeAbortRow(const TraceDecodeAbort& failure, std::optional<EtmOutputMode> etmMode)
{
  CsvRow row{};
  row[column(CsvColumn::Type)] = "error";
  row[column(CsvColumn::Note)] = formatTraceMessage(failure, TraceMessageStyle::Compact);
  return EtmCsvRow::render(row, etmMode);
}
