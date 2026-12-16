/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "YmlTraceRunConfigReader.h"

#include "DiagnosticMessages.h"
#include "TraceRunConfig.h"
#include "yaml-cpp/exceptions.h"
#include "yaml-cpp/node/node.h"
#include "yaml-cpp/node/parse.h"
#include "yaml-cpp/node/type.h"
#include "yaml-cpp/yaml.h" // IWYU pragma: keep

#include <algorithm>
#include <array>
#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

using Node = YAML::Node;

/** @brief Converts a YAML mark to a one-based line number. */
static std::size_t lineNumber(const Node& node)
{
  return node.Mark().line >= 0 ? static_cast<std::size_t>(node.Mark().line + 1) : 0U;
}

/** @brief Formats a YAML validation error with file and line. */
static std::string errorMessage(const std::string& path, const Node& node, const std::string& message)
{
  return locatedDiagnosticMessage(path, lineNumber(node), message);
}

[[noreturn]] static void fail(const std::string& path, const Node& node, const std::string& message)
{
  throw std::runtime_error(errorMessage(path, node, message));
}

/** @brief Returns the child node for one scalar mapping key, if present. */
static Node childNode(const Node& element, const std::string_view& tag)
{
  for (const auto& entry : element) {
    if (!entry.first.IsScalar() || entry.first.Scalar() != tag) {
      continue;
    }
    return entry.second;
  }
  return Node(YAML::NodeType::Undefined);
}

/** @brief Returns a child mapping or sequence container, if present. */
static Node childContainer(const Node& element, const std::string_view& tag)
{
  const auto node = childNode(element, tag);
  return node && (node.IsMap() || node.IsSequence()) ? node : Node(YAML::NodeType::Undefined);
}

/** @brief Reads one optional scalar mapping value as text. */
static std::optional<std::string> optionalAttribute(const Node& element, const std::string_view& name)
{
  const auto node = childNode(element, name);
  if (!node || node.IsNull()) {
    return std::nullopt;
  }
  if (!node.IsScalar()) {
    return std::nullopt;
  }
  return node.Scalar();
}

/** @brief Reads an optional metadata string without interpreting its contents as a file name. */
static std::optional<std::string> optionalString(const std::string& path, const Node& element, std::string_view name)
{
  const auto node = childNode(element, name);
  if (!node || node.IsNull()) {
    return std::nullopt;
  }
  if (!node.IsScalar()) {
    fail(path, node, configFieldMessage(name, ConfigFieldProblem::ScalarString));
  }
  return node.Scalar();
}

/** @brief Reads and validates an optional processor name. */
static std::optional<std::string> processorNameAttribute(const std::string& path, const Node& element)
{
  return TraceRunSchema::normalizedProcessorName(optionalString(path, element, "pname"));
}

/** @brief Reads a processor name without making unrelated YAML fatal. */
static std::optional<std::string> bestEffortProcessorName(const Node& element)
{
  const auto node = childNode(element, "pname");
  if (!node || node.IsNull() || !node.IsScalar()) {
    return std::nullopt;
  }
  return TraceRunSchema::normalizedProcessorName(std::optional<std::string>(node.Scalar()));
}

/** @brief Parses and range-checks one required unsigned mapping value. */
static std::uint64_t unsignedValue(const std::string& path, const Node& element, const std::string_view& name,
                                   const std::string& value, std::uint64_t maximum)
{
  std::string_view digits(value);
  int base = 10;
  if (digits.size() >= 2U && digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'X')) {
    base = 16;
    digits.remove_prefix(2);
  }
  if (digits.empty()) {
    fail(path, element, configFieldMessage(name, ConfigFieldProblem::Unsigned));
  }

  std::uint64_t parsed = 0;
  const auto result = std::from_chars(digits.data(), digits.data() + digits.size(), parsed, base);
  if (result.ec != std::errc{} || result.ptr != digits.data() + digits.size() || parsed > maximum) {
    fail(path, element, configFieldMessage(name, ConfigFieldProblem::UnsignedRange));
  }
  return parsed;
}

/** @brief Parses and range-checks one optional unsigned mapping value. */
static std::optional<std::uint64_t> optionalUnsignedAttribute(const std::string& path, const Node& element,
                                                              const std::string_view& name, std::uint64_t maximum)
{
  const auto value = optionalAttribute(element, name);
  if (!value.has_value()) {
    return std::nullopt;
  }
  return unsignedValue(path, element, name, *value, maximum);
}

/** @brief Parses an optional unsigned value while deferring validation errors. */
static std::optional<std::uint64_t> deferredUnsignedAttribute(const std::string& path, const Node& element,
                                                              const std::string_view& name, std::uint64_t maximum,
                                                              std::optional<std::string>& error)
{
  try {
    return optionalUnsignedAttribute(path, element, name, maximum);
  } catch (const std::runtime_error& ex) {
    error = ex.what();
    return std::nullopt;
  }
}

/** @brief Parses an optional unsigned reference field and defers validation errors. */
static std::optional<std::uint64_t> deferredReferenceUnsignedAttribute(const std::string& path, const Node& element,
                                                                       const std::string_view& name,
                                                                       std::uint64_t maximum,
                                                                       std::optional<std::string>& error)
{
  const auto node = childNode(element, name);
  if (!node || node.IsNull()) {
    return std::nullopt;
  }
  if (!node.IsScalar()) {
    error = configFieldMessage(name, ConfigFieldProblem::ScalarUnsigned);
    return std::nullopt;
  }
  try {
    return unsignedValue(path, node, name, node.Scalar(), maximum);
  } catch (const std::runtime_error& ex) {
    error = ex.what();
    return std::nullopt;
  }
}

/** @brief Parses an optional scalar reference field and defers shape errors. */
static std::optional<std::string> deferredReferenceStringAttribute(const Node& element, const std::string_view& name,
                                                                   std::optional<std::string>& error)
{
  const auto node = childNode(element, name);
  if (!node || node.IsNull()) {
    return std::nullopt;
  }
  if (!node.IsScalar()) {
    error = configFieldMessage(name, ConfigFieldProblem::ScalarString);
    return std::nullopt;
  }
  return node.Scalar();
}

// ref identifies the originating ctrace.yml node. The data index links
// a generated DWT route to its copied ctrace-setup.data metadata.
/** @brief Extracts a DWT data setup index from a ctrace reference path. */
static std::optional<std::size_t> dwtDataIndex(const std::string_view& ref)
{
  constexpr std::string_view marker = "data#";
  const auto markerPosition = ref.rfind(marker);
  if (markerPosition == std::string_view::npos || (markerPosition != 0U && ref[markerPosition - 1U] != '/')) {
    return std::nullopt;
  }
  const auto value = ref.substr(markerPosition + marker.size());
  if (value.empty()) {
    return std::nullopt;
  }
  std::size_t index = 0U;
  const auto parsed = std::from_chars(value.data(), value.data() + value.size(), index);
  if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size()) {
    return std::nullopt;
  }
  return index;
}

/** @brief Resolves the processor named explicitly or by `[pname/]data#<index>`. */
static std::optional<std::string> dataReferenceProcessorName(const TraceRunReference& reference)
{
  const auto explicitName = TraceRunSchema::normalizedProcessorName(reference.processorName);
  if (explicitName.has_value() || !reference.dataSetupIndex.has_value()) {
    return explicitName;
  }
  const auto separator = reference.ref.find('/');
  if (separator == 0U || separator == std::string::npos || separator != reference.ref.rfind('/')) {
    return std::nullopt;
  }
  return reference.ref.substr(0U, separator);
}

/** @brief Collects data setup indices consumed by matching references. */
static std::set<std::size_t> referencedDataSetupIndices(const std::vector<TraceRunReference>& references,
                                                        const std::optional<std::string>& setupProcessorName)
{
  std::set<std::size_t> indices;
  for (const auto& reference : references) {
    if (reference.type != "dwt" || !TraceRunSchema::isUsableReference(reference)) {
      continue;
    }
    if (!TraceRunSchema::processorNamesMayBind(setupProcessorName, dataReferenceProcessorName(reference))) {
      continue;
    }
    const auto index = reference.dataSetupIndex;
    if (index.has_value()) {
      indices.insert(*index);
    }
  }
  return indices;
}

/** @brief Requires one YAML node to be a sequence. */
static void requireSequence(const std::string& path, const Node& element, const std::string_view& name)
{
  if (!element.IsSequence()) {
    fail(path, element, configFieldMessage(name, ConfigFieldProblem::Array));
  }
}

/** @brief Reads neutral ETM metadata without accessing declared image files. */
class TraceRunEtmReader final {
public:
  /** @brief Reads read-only capability metadata without selecting a decoder profile. */
  static std::vector<TraceRunCapabilities> capabilities(const std::string& path, const Node& root)
  {
    const auto node = childNode(root, "ctrace-caps");
    if (!node) {
      return {};
    }
    requireSequence(path, node, "ctrace-caps");
    std::vector<TraceRunCapabilities> result;
    for (const auto& item : node) {
      requireMap(path, item, "ctrace-caps");
      TraceRunCapabilities capability;
      capability.processorName = processorNameAttribute(path, item);
      capability.core = requiredScalar(path, item, "core");
      capability.registers = registers(path, item, true, true);
      capability.line = lineNumber(item);
      result.push_back(std::move(capability));
    }
    return result;
  }

  /** @brief Retains disable writes in their declared order; a childless node has no writes. */
  static std::vector<TraceRunRegisterGroup> disableRegisters(const std::string& path, const Node& root)
  {
    const auto node = childNode(root, "ctrace-disable");
    if (!node || node.IsNull()) {
      return {};
    }
    requireSequence(path, node, "ctrace-disable");
    std::vector<TraceRunRegisterGroup> result;
    for (const auto& item : node) {
      requireMap(path, item, "ctrace-disable");
      TraceRunRegisterGroup group;
      group.processorName = processorNameAttribute(path, item);
      group.registers = registers(path, item, true, false);
      group.line = lineNumber(item);
      result.push_back(std::move(group));
    }
    return result;
  }

  /** @brief Reads unsigned register values and optional write masks without applying them. */
  static std::vector<TraceRunRegister> registers(const std::string& path, const Node& owner,
                                                bool required, bool readOnly)
  {
    const auto regs = childNode(owner, "regs");
    if (!regs && !required) {
      return {};
    }
    requireSequence(path, regs ? regs : owner, "regs");
    std::vector<TraceRunRegister> result;
    for (const auto& item : regs) {
      requireMap(path, item, "regs");
      TraceRunRegister reg;
      reg.name = requiredScalar(path, item, "name");
      reg.value = registerValue(path, item, "value");
      reg.line = lineNumber(item);
      const auto mask = childNode(item, "mask");
      if (mask) {
        if (readOnly) {
          fail(path, mask, formatMessage(MessageId::TraceRunReadOnlyMaskForbidden));
        }
        reg.mask = registerValue(path, item, "mask");
      }
      result.push_back(std::move(reg));
    }
    return result;
  }

  /** @brief Retains the flat image inventory without opening files. */
  static std::vector<TraceCodeImage> images(const std::string& path, const Node& root)
  {
    const auto node = childNode(root, "ctrace-images");
    if (!node) {
      return {};
    }
    requireSequence(path, node, "ctrace-images");
    std::vector<TraceCodeImage> result;
    for (const auto& item : node) {
      requireMap(path, item, "ctrace-images");
      TraceCodeImage image;
      image.processorName = processorNameAttribute(path, item);
      image.file = requiredScalar(path, item, "file");
      image.type = requiredScalar(path, item, "type");
      image.line = lineNumber(item);
      if (image.type != "elf" && image.type != "hex") {
        fail(path, childNode(item, "type"),
             formatMessage(MessageId::TraceRunImageTypeUnsupported, MessageStyle::Detailed, {image.type}));
      }
      result.push_back(std::move(image));
    }
    return result;
  }

  /** @brief Reads protocol packet selectors as one name or a nonempty list of names. */
  static std::vector<std::string> packets(const std::string& path, const Node& reference)
  {
    const auto node = childNode(reference, "packet");
    if (!node) {
      return {};
    }
    if (node.IsScalar() && !node.Scalar().empty()) {
      return {node.Scalar()};
    }
    if (!node.IsSequence() || node.size() == 0U) {
      fail(path, node, configFieldMessage("packet", ConfigFieldProblem::StringOrList));
    }
    std::vector<std::string> result;
    for (const auto& item : node) {
      if (!item.IsScalar() || item.Scalar().empty()) {
        fail(path, item, configFieldMessage("packet", ConfigFieldProblem::StringEntry));
      }
      result.push_back(item.Scalar());
    }
    return result;
  }

private:
  /** @brief Requires a mapping entry in a metadata list. */
  static void requireMap(const std::string& path, const Node& node, const std::string_view name)
  {
    if (!node.IsMap()) {
      fail(path, node, configFieldMessage(name, ConfigFieldProblem::MapEntry));
    }
  }

  /** @brief Reads a required nonempty scalar field. */
  static std::string requiredScalar(const std::string& path, const Node& node, const std::string_view name)
  {
    const auto value = childNode(node, name);
    if (!value || !value.IsScalar() || value.Scalar().empty()) {
      fail(path, value ? value : node,
           formatMessage(MessageId::TraceRunRequiredScalar, MessageStyle::Detailed, {name}));
    }
    return value.Scalar();
  }

  /** @brief Reads one unsigned 32-bit register field, rejecting omitted or null values. */
  static std::uint32_t registerValue(const std::string& path, const Node& node, const std::string_view name)
  {
    const auto value = childNode(node, name);
    const auto field = std::string("regs.") + std::string(name);
    if (!value || !value.IsScalar()) {
      fail(path, value ? value : node, configFieldMessage(field, ConfigFieldProblem::ScalarUnsigned));
    }
    return static_cast<std::uint32_t>(unsignedValue(
        path, value, field, value.Scalar(), std::numeric_limits<std::uint32_t>::max()));
  }
};

/** @brief Locates and validates the root trace-run mapping. */
static Node traceRunRoot(const std::string& path, const Node& document)
{
  if (!document.IsMap()) {
    fail(path, document, formatMessage(MessageId::YamlRootMapRequired));
  }

  const auto root = childNode(document, "ctrace-run");
  if (!root) {
    fail(path, document, formatMessage(MessageId::YamlRootMissing));
  }
  if (!root.IsMap()) {
    fail(path, root, formatMessage(MessageId::YamlRootMapInvalid));
  }
  return root;
}

/** @brief Parses the optional trace byte-format declaration. */
static std::optional<TraceRunFormat> parseTraceFormat(const std::string& path, const Node& root)
{
  const auto node = childNode(root, "trace-format");
  if (!node || node.IsNull()) {
    return std::nullopt;
  }
  if (!node.IsScalar()) {
    fail(path, node, configFieldMessage("trace-format", ConfigFieldProblem::Scalar));
  }
  if (node.Scalar() == "unformatted") {
    return TraceRunFormat::Unformatted;
  }
  if (node.Scalar() == "formatted") {
    return TraceRunFormat::Formatted;
  }
  fail(path, node, formatMessage(MessageId::TraceFormatInvalid));
}

/** @brief Parses scalar or sequence channel, comparator or ETM selectors from one reference. */
static std::vector<std::uint32_t> parseIndices(const std::string& path, const Node& reference, bool strict)
{
  const auto indexNode = childNode(reference, "index");
  if (!indexNode) {
    return {};
  }
  if (strict && (indexNode.IsNull() || (indexNode.IsSequence() && indexNode.size() == 0U))) {
    fail(path, indexNode, formatMessage(MessageId::TraceRunIndexEmpty));
  }
  if (indexNode.IsNull()) {
    return {};
  }
  if (indexNode.IsScalar()) {
    return {static_cast<std::uint32_t>(
        unsignedValue(path, indexNode, "index", indexNode.Scalar(), std::numeric_limits<std::uint32_t>::max()))};
  }

  requireSequence(path, indexNode, "index");
  std::vector<std::uint32_t> indices;
  for (const auto& item : indexNode) {
    if (!strict && item.IsNull()) {
      continue;
    }
    if (!item.IsScalar() || item.Scalar().empty()) {
      fail(path, item, configFieldMessage("index", ConfigFieldProblem::UnsignedEntry));
    }
    const auto index = static_cast<std::uint32_t>(
        unsignedValue(path, item, "index", item.Scalar(), std::numeric_limits<std::uint32_t>::max()));
    indices.push_back(index);
  }
  return indices;
}

/** @brief Stores diagnostics copied from one parsed trace reference. */
struct ReferenceDiagnostics {
  std::vector<std::string> info;
  std::vector<std::string> warning;
  std::vector<std::string> error;
};

/** @brief Parses optional informational diagnostics attached to a reference. */
static ReferenceDiagnostics parseReferenceDiagnostics(const std::string& path, const Node& element)
{
  const auto messages = [&](const std::string_view& name) {
    const auto node = childNode(element, name);
    if (!node || node.IsNull()) {
      return std::vector<std::string>{};
    }
    if (node.IsScalar()) {
      return std::vector<std::string>{node.Scalar()};
    }
    if (!node.IsSequence()) {
      fail(path, node, configFieldMessage(name, ConfigFieldProblem::StringOrList));
    }
    std::vector<std::string> result;
    for (const auto& item : node) {
      if (item.IsNull()) {
        continue;
      }
      if (!item.IsScalar()) {
        fail(path, item, configFieldMessage(name, ConfigFieldProblem::StringEntry));
      }
      result.push_back(item.Scalar());
    }
    return result;
  };
  return {
      messages("info"),
      messages("warning"),
      messages("error"),
  };
}

/** @brief Parses one relevant trace-run reference. */
static std::optional<TraceRunReference> parseReference(const std::string& path, const Node& element)
{
  if (element.IsNull()) {
    return std::nullopt;
  }
  if (!element.IsMap()) {
    fail(path, element, configFieldMessage("ctrace-refs", ConfigFieldProblem::MapEntry));
  }

  const auto requiredScalar = [&](const std::string_view& name) {
    const auto node = childNode(element, name);
    if (!node || !node.IsScalar() || node.Scalar().empty()) {
      fail(path, node ? node : element, configFieldMessage(name, ConfigFieldProblem::RequiredReferenceScalar));
    }
    return node.Scalar();
  };

  TraceRunReference reference;
  reference.type = requiredScalar("type");
  if (!TraceRunSchema::consumesReferenceMetadata(reference.type)) {
    return std::nullopt;
  }
  reference.ref = requiredScalar("ref");
  reference.line = lineNumber(element);
  if (reference.type == "dwt") {
    reference.dataSetupIndex = dwtDataIndex(reference.ref);
  }

  const auto diagnostics = parseReferenceDiagnostics(path, element);
  reference.info = diagnostics.info;
  reference.warning = diagnostics.warning;
  reference.error = diagnostics.error;

  const auto parseStream = [&]() -> std::optional<std::uint32_t> {
    if (childContainer(element, "stream")) {
      fail(path, element, configFieldMessage("stream", ConfigFieldProblem::ScalarUnsigned));
    }
    const auto stream = optionalUnsignedAttribute(path, element, "stream", std::numeric_limits<std::uint32_t>::max());
    if (!stream.has_value()) {
      return std::nullopt;
    }
    return static_cast<std::uint32_t>(*stream);
  };

  reference.processorName = processorNameAttribute(path, element);
  reference.symbolFile = optionalString(path, element, "symbol-file");
  reference.stream = parseStream();
  if (TraceRunSchema::isEtmType(reference.type)) {
    if (!reference.stream.has_value()) {
      fail(path, element, formatMessage(MessageId::EtmStreamRequired));
    }
    reference.packets = TraceRunEtmReader::packets(path, element);
    reference.indices = parseIndices(path, element, true);
  } else if (reference.type == "trigger") {
    reference.indices = parseIndices(path, element, true);
  } else if (TraceRunSchema::supportsSource(reference.type)) {
    try {
      reference.indices = parseIndices(path, element, TraceRunSchema::isDwtConditionReference(reference));
    } catch (const std::runtime_error&) {
      if (diagnostics.error.empty()) {
        throw;
      }
    }
  }
  if (!TraceRunSchema::isEtmType(reference.type) && childNode(element, "packet")) {
    fail(path, childNode(element, "packet"), formatMessage(MessageId::TraceRunPacketUnsupportedType));
  }
  reference.validateSelectors(path);
  reference.registers = TraceRunEtmReader::registers(path, element, false, false);
  if (!TraceRunSchema::isUsableReference(reference) && !TraceRunSchema::isDwtConditionReference(reference)) {
    if (reference.type == "trigger") {
      reference.label = optionalAttribute(element, "label");
    }
    return reference;
  }
  if (reference.type == "dwt") {
    reference.address = deferredReferenceUnsignedAttribute(
        path, element, "address", std::numeric_limits<std::uint64_t>::max(), reference.addressError);
    reference.dataType = deferredReferenceStringAttribute(element, "data-type", reference.dataTypeError);
    reference.dataSize = deferredReferenceUnsignedAttribute(
        path, element, "size", std::numeric_limits<std::uint64_t>::max(), reference.dataSizeError);
  }
  reference.label = optionalAttribute(element, "label");
  return reference;
}

/** @brief Parses every consumed reference from the trace-run root. */
static std::vector<TraceRunReference> parseReferences(const std::string& path, const Node& root)
{
  const auto referencesNode = childNode(root, "ctrace-refs");
  if (!referencesNode) {
    fail(path, root, formatMessage(MessageId::ReferenceArrayMissing));
  }
  if (referencesNode.IsNull()) {
    return {};
  }
  requireSequence(path, referencesNode, "ctrace-refs");

  std::vector<TraceRunReference> references;
  for (const auto& item : referencesNode) {
    auto reference = parseReference(path, item);
    if (reference.has_value()) {
      references.push_back(std::move(*reference));
    }
  }
  return references;
}

/** @brief Parses timestamp metadata from one consumed setup. */
static std::optional<TraceRunTimestampSetup> parseTimestampSetup(const std::string& path, const Node& element)
{
  const auto timestampsNode = childNode(element, "timestamps");
  if (!timestampsNode) {
    return std::nullopt;
  }
  if (timestampsNode.IsScalar() || timestampsNode.IsNull()) {
    TraceRunTimestampSetup timestamps;
    timestamps.line = lineNumber(timestampsNode);
    if (timestampsNode.IsScalar() && !timestampsNode.Scalar().empty()) {
      timestamps.clockError = formatMessage(MessageId::TimestampsMapRequired);
    }
    return timestamps;
  }
  if (!timestampsNode.IsMap()) {
    TraceRunTimestampSetup timestamps;
    timestamps.line = lineNumber(timestampsNode);
    timestamps.clockError = formatMessage(MessageId::TimestampsMapRequired);
    return timestamps;
  }

  TraceRunTimestampSetup timestamps;
  timestamps.line = lineNumber(timestampsNode);
  const auto clock = childNode(timestampsNode, "clock");
  if (clock && !clock.IsScalar() && !clock.IsNull()) {
    timestamps.clockError = configFieldMessage("timestamps.clock", ConfigFieldProblem::ScalarUnsigned);
  } else {
    timestamps.clockHz = deferredUnsignedAttribute(path, timestampsNode, "clock",
                                                   std::numeric_limits<std::uint64_t>::max(), timestamps.clockError);
  }
  if (childContainer(timestampsNode, "itm-prescaler")) {
    timestamps.prescalerError =
        errorMessage(path, timestampsNode,
                     configFieldMessage("timestamps.itm-prescaler", ConfigFieldProblem::ScalarUnsigned));
  } else {
    const auto prescaler = deferredUnsignedAttribute(path, timestampsNode, "itm-prescaler",
                                                     std::numeric_limits<std::uint32_t>::max(),
                                                     timestamps.prescalerError);
    if (prescaler.has_value()) {
      timestamps.timestampPrescaler = static_cast<std::uint32_t>(*prescaler);
    }
  }
  return timestamps;
}

/** @brief Parses ITM enable-mask metadata from one consumed setup, if available. */
static std::optional<TraceRunItmSetup> parseItmSetup(const std::string& path, const Node& element)
{
  const auto itmNode = childNode(element, "itm");
  if (!itmNode || itmNode.IsNull()) {
    return std::nullopt;
  }
  if (!itmNode.IsMap()) {
    TraceRunItmSetup setup;
    setup.enableError = errorMessage(path, itmNode, formatMessage(MessageId::ItmEnableMapRequired));
    return setup;
  }
  const auto enableNode = childNode(itmNode, "enable");
  if (!enableNode || enableNode.IsNull()) {
    return std::nullopt;
  }
  if (!enableNode.IsScalar() || enableNode.Scalar().empty()) {
    TraceRunItmSetup setup;
    setup.enableError =
        errorMessage(path, enableNode, configFieldMessage("itm.enable", ConfigFieldProblem::ScalarUnsigned));
    return setup;
  }
  TraceRunItmSetup setup;
  try {
    setup.enableMask = static_cast<std::uint32_t>(
        unsignedValue(path, enableNode, "itm.enable", enableNode.Scalar(), std::numeric_limits<std::uint32_t>::max()));
  } catch (const std::runtime_error& error) {
    setup.enableError = error.what();
  }
  return setup;
}

/** @brief Parses only DWT data setups referenced by consumed routes. */
static std::vector<TraceRunDataSetup> parseReferencedDataSetups(const std::string& path, const Node& element,
                                                                const std::set<std::size_t>& referencedIndices,
                                                                std::optional<std::string>& dataError)
{
  const auto dataNode = referencedIndices.empty() ? Node(YAML::NodeType::Undefined) : childNode(element, "data");
  if (!dataNode || dataNode.IsNull()) {
    return {};
  }
  if (!dataNode.IsSequence()) {
    dataError = configFieldMessage("data", ConfigFieldProblem::Array);
    return {};
  }

  std::vector<TraceRunDataSetup> dataSetups;
  std::size_t index = 0U;
  bool foundReferencedEntry = false;
  for (const auto& item : dataNode) {
    if (referencedIndices.find(index++) == referencedIndices.end()) {
      TraceRunDataSetup data;
      data.present = false;
      dataSetups.push_back(std::move(data));
      continue;
    }
    TraceRunDataSetup data;
    if (item.IsNull()) {
      data.present = false;
      dataSetups.push_back(std::move(data));
      continue;
    }
    foundReferencedEntry = true;
    if (!item.IsMap()) {
      data.sizeError = configFieldMessage("data", ConfigFieldProblem::MapEntry);
      dataSetups.push_back(std::move(data));
      continue;
    }
    const auto size = childNode(item, "size");
    if (size && !size.IsScalar() && !size.IsNull()) {
      data.sizeError = configFieldMessage("data.size", ConfigFieldProblem::ScalarUnsigned);
    } else if (size && !size.IsNull()) {
      data.size =
          deferredUnsignedAttribute(path, item, "size", std::numeric_limits<std::uint64_t>::max(), data.sizeError);
    }
    dataSetups.push_back(std::move(data));
  }
  return foundReferencedEntry ? dataSetups : std::vector<TraceRunDataSetup>{};
}

/** @brief Returns the generated reference paths represented by one setup fragment. */
static std::vector<std::string> setupFeaturePaths(const Node& element, const std::optional<std::string>& processorName)
{
  struct Feature {
    std::string_view name;
    bool repeated;
  };
  constexpr std::array<Feature, 10U> features{{
      {"timestamps", false},
      {"timesync", false},
      {"data", true},
      {"exceptions", false},
      {"events", true},
      {"itm", false},
      {"pcsampling", false},
      {"synchronization", false},
      {"instructions", false},
      {"tracehalt", false},
  }};

  const auto prefix = processorName.has_value() ? *processorName + "/" : std::string{};
  std::vector<std::string> paths;
  for (const auto& feature : features) {
    const auto node = childNode(element, feature.name);
    if (!node || ((feature.name == "data" || feature.name == "itm") && node.IsNull())) {
      continue;
    }
    if (feature.repeated && node.IsSequence()) {
      for (std::size_t index = 0U; index < node.size(); ++index) {
        if (node[index].IsNull()) {
          continue;
        }
        paths.push_back(prefix + std::string(feature.name) + "#" + std::to_string(index));
      }
      continue;
    }
    paths.push_back(prefix + std::string(feature.name));
  }
  return paths;
}

/** @brief Tests whether an active setup contains metadata or a feature reference consumed by ctrace. */
static bool hasRelevantSetupContent(const Node& element, const std::vector<TraceRunReference>& references)
{
  if (childNode(element, "timestamps")) {
    return true;
  }
  const auto itm = childNode(element, "itm");
  const auto itmEnable = itm && itm.IsMap() ? childNode(itm, "enable") : Node(YAML::NodeType::Undefined);
  if (itm && !itm.IsNull() && (!itm.IsMap() || (itmEnable && !itmEnable.IsNull()))) {
    return true;
  }

  const auto featurePaths = setupFeaturePaths(element, std::nullopt);
  const auto matches = [](const std::string_view featurePath, std::string_view referencePath) {
    const auto processorSeparator = referencePath.find('/');
    if (processorSeparator != std::string_view::npos) {
      referencePath.remove_prefix(processorSeparator + 1U);
    }
    return referencePath == featurePath ||
           (referencePath.size() > featurePath.size() && referencePath.substr(0U, featurePath.size()) == featurePath &&
            (referencePath[featurePath.size()] == '/' || referencePath[featurePath.size()] == '#' ||
             referencePath[featurePath.size()] == ':'));
  };
  return std::any_of(featurePaths.begin(), featurePaths.end(), [&](const std::string& featurePath) {
    return std::any_of(references.begin(), references.end(), [&](const TraceRunReference& reference) {
      return TraceRunSchema::consumesReferenceMetadata(reference.type) && matches(featurePath, reference.ref);
    });
  });
}

/** @brief Parses one trace setup and its consumed metadata groups. */
static TraceRunSetup parseSetup(const std::string& path, const Node& element,
                                const std::vector<TraceRunReference>& references, std::size_t ordinal)
{
  TraceRunSetup setup;
  setup.line = lineNumber(element);
  setup.ordinal = ordinal;
  setup.processorName = processorNameAttribute(path, element);
  setup.featurePaths = setupFeaturePaths(element, setup.processorName);
  const auto referencedDataIndices = referencedDataSetupIndices(references, setup.processorName);
  setup.timestamps = parseTimestampSetup(path, element);
  setup.itm = parseItmSetup(path, element);
  setup.data = parseReferencedDataSetups(path, element, referencedDataIndices, setup.dataError);
  return setup;
}

/** @brief Parses all trace setups referenced by relevant routes. */
static std::vector<TraceRunSetup> parseSetups(const std::string& path, const Node& root,
                                              const std::vector<TraceRunReference>& references,
                                              bool preserveProcessorIdentity)
{
  const auto setupNode = childNode(root, "ctrace-setup");
  if (!setupNode || setupNode.IsNull()) {
    return {};
  }
  requireSequence(path, setupNode, "ctrace-setup");

  std::vector<TraceRunSetup> setups;
  std::size_t ordinal = 0U;
  for (const auto& item : setupNode) {
    const auto currentOrdinal = ordinal++;
    if (item.IsNull()) {
      continue;
    }
    if (!item.IsMap()) {
      fail(path, item, configFieldMessage("ctrace-setup", ConfigFieldProblem::MapEntry));
    }
    // The copied ctrace.yml setup semantics define the presence of
    // 'disable' itself as sufficient to ignore the complete list entry.
    // Its value therefore has no schema that ctrace needs to validate.
    const auto disable = childNode(item, "disable");
    if (disable) {
      TraceRunSetup setup;
      setup.line = lineNumber(item);
      setup.disabled = true;
      setup.ordinal = currentOrdinal;
      setup.processorName = bestEffortProcessorName(item);
      setup.featurePaths = setupFeaturePaths(item, setup.processorName);
      setups.push_back(std::move(setup));
      continue;
    }
    if (!hasRelevantSetupContent(item, references)) {
      if (preserveProcessorIdentity) {
        // Unconsumed features still identify processors in the generated system.
        // Retain that identity without validating their unrelated settings.
        TraceRunSetup setup;
        setup.line = lineNumber(item);
        setup.ordinal = currentOrdinal;
        setup.processorName = processorNameAttribute(path, item);
        // An instruction setup without a matching ref prevents event-only classification.
        if (childNode(item, "instructions")) {
          setup.featurePaths.push_back(setup.processorName ? *setup.processorName + "/instructions" : "instructions");
        }
        setups.push_back(std::move(setup));
      }
      continue;
    }
    auto setup = parseSetup(path, item, references, currentOrdinal);
    setups.push_back(std::move(setup));
  }
  return setups;
}

TraceRunConfig YmlTraceRunConfigReader::read(const std::string& path) const
{
  if (path.empty()) {
    throw std::runtime_error(formatMessage(MessageId::TraceConfigurationPathEmpty));
  }

  std::vector<Node> documents;
  try {
    documents = YAML::LoadAllFromFile(path);
  } catch (const YAML::Exception& error) {
    const auto line = error.mark.line >= 0 ? std::optional<std::size_t>(error.mark.line + 1) : std::nullopt;
    const auto column = error.mark.column >= 0 ? std::optional<std::size_t>(error.mark.column + 1) : std::nullopt;
    throw std::runtime_error(yamlParseMessage(path, line, column, error.msg));
  }
  if (documents.size() != 1U) {
    const auto location = documents.size() > 1U ? documents[1] : Node(YAML::NodeType::Undefined);
    fail(path, location, formatMessage(MessageId::YamlDocumentCount));
  }

  const auto root = traceRunRoot(path, documents.front());

  TraceRunConfig config;
  config.path = path;
  config.generatedBy = optionalString(path, root, "generated-by");
  config.traceFormat = parseTraceFormat(path, root);
  config.capabilities = TraceRunEtmReader::capabilities(path, root);
  config.disableRegisters = TraceRunEtmReader::disableRegisters(path, root);
  config.images = TraceRunEtmReader::images(path, root);
  config.references = parseReferences(path, root);
  const bool hasEtm = std::any_of(config.references.begin(), config.references.end(), [](const auto& reference) {
    return TraceRunSchema::isEtmType(reference.type) || reference.type == "trigger";
  });
  // Legacy ITM and SWO run files predate the required disable section.
  if (hasEtm && !childNode(root, "ctrace-disable")) {
    fail(path, root, formatMessage(MessageId::TraceRunDisableMissing));
  }
  const bool preserveProcessorIdentity = hasEtm || !config.capabilities.empty() || !config.images.empty();
  config.setups = parseSetups(path, root, config.references, preserveProcessorIdentity);
  return config;
}
