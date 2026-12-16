/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "TraceDirectoryJob.h"

#include "DiagnosticMessages.h"
#include "CliOptions.h"
#include "DiagnosticSink.h"
#include "FileDecodeJob.h"
#include "TraceRunConfig.h"
#include "TraceRunConfigReader.h"
#include "TraceRunDiscovery.h"
#include "CtraceRunMeta.h"
#include "ctf/TraceCompassXmlOutput.h"

#include <exception>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

/** @brief Adds raw-input identity to every diagnostic without changing its severity or failure impact. */
class InputDiagnosticSink final : public DiagnosticSink {
public:
  /** @brief Binds diagnostics to one independently processed capture. */
  InputDiagnosticSink(DiagnosticSink& target, const TraceRunRawInput& input)
    : m_target(target),
      m_context{{"inputChannel", input.channel}, {"input", input.path.string()}}
  {
  }

protected:
  /** @brief Forwards the original diagnostic with the capture context prepended. */
  void write(const Event& event) override
  {
    auto contextual = event;
    contextual.context.insert(contextual.context.begin(), m_context.begin(), m_context.end());
    m_target.report(contextual);
  }

private:
  DiagnosticSink& m_target;
  std::vector<std::pair<std::string, std::string>> m_context;
};

/** @brief Builds diagnostic context for one trace-run reference. */
static std::vector<std::pair<std::string, std::string>> referenceContext(const TraceRunConfig& config,
                                                                         const TraceRunReference& reference)
{
  std::vector<std::pair<std::string, std::string>> context{
      {"config", config.path},
      {"ref", reference.ref},
      {"type", reference.type},
  };
  if (reference.processorName.has_value()) {
    context.emplace_back("pname", *reference.processorName);
  }
  if (reference.stream.has_value()) {
    context.emplace_back("stream", std::to_string(*reference.stream));
  }
  return context;
}

/** @brief Reports annotations from every reference retained by the trace-run reader. */
static void reportConsumedReferenceDiagnostics(const TraceRunConfig& config, DiagnosticSink& diagnostics)
{
  for (const auto& reference : config.references) {
    const auto report = [&](DiagnosticSink::Severity severity, const std::vector<std::string>& messages) {
      for (const auto& message : messages) {
        if (message.empty()) {
          continue;
        }
        diagnostics.report({
            severity,
            message,
            referenceContext(config, reference),
        });
      }
    };
    report(DiagnosticSink::Severity::Info, reference.info);
    report(DiagnosticSink::Severity::Warning, reference.warning);
    for (const auto& error : reference.error) {
      diagnostics.report({
          DiagnosticSink::Severity::Error,
          error.empty() ? formatMessage(MessageId::ReferenceDiagnosticMissing) : error,
          referenceContext(config, reference),
          DiagnosticSink::Impact::NonFailing,
      });
    }
  }
}

/** @brief Reports non-fatal inconsistencies ignored while normalizing trace-run metadata. */
static void reportTraceRunWarnings(const CtraceRunMeta& meta, DiagnosticSink& diagnostics)
{
  for (const auto& warning : meta.warnings()) {
    auto context = warning.context;
    context.insert(context.begin(), {"config", meta.configPath()});
    diagnostics.report({
        DiagnosticSink::Severity::Warning,
        warning.message,
        std::move(context),
    });
  }
}

/** @brief Reports a target-level XML failure without invalidating completed capture outputs. */
static void reportXmlFailure(DiagnosticSink& diagnostics, const std::filesystem::path& path,
                              const std::exception& error)
{
  diagnostics.report({DiagnosticSink::Severity::Error, error.what(),
                       {{"backend", "trace-compass"}, {"path", path.string()}}});
}

/** @brief Prepares the shared XML independently of all per-capture output backends. */
static std::unique_ptr<TraceCompassXmlOutput> prepareTraceCompassXml(OutputFormat format,
                                                                    const std::filesystem::path& path,
                                                                    DiagnosticSink& diagnostics)
{
  if (format != OutputFormat::Ctf && format != OutputFormat::All) {
    return nullptr;
  }
  try {
    auto xml = std::make_unique<TraceCompassXmlOutput>(path, diagnostics);
    xml->prepare();
    return xml;
  } catch (const std::exception& error) {
    reportXmlFailure(diagnostics, path, error);
    return nullptr;
  }
}

TraceDirectoryJob::TraceDirectoryJob(CliOptions options, DiagnosticSink& diagnostics,
                                     const TraceRunConfigReader& configReader)
  : m_options(std::move(options)),
    m_diagnostics(diagnostics),
    m_configReader(configReader)
{
}

void TraceDirectoryJob::run()
{
  std::vector<std::filesystem::path> configFiles;
  if (m_options.traceDir.has_value()) {
    configFiles = TraceRunDiscovery::selectConfigFiles(*m_options.traceDir, m_options.targetName);
  } else {
    throw std::runtime_error(formatMessage(MessageId::TraceDirectoryRequired));
  }

  if (m_options.crc.has_value() && configFiles.size() != 1U) {
    throw std::runtime_error(formatMessage(MessageId::EtmCrcSingleImage));
  }
  std::set<std::string> unmatchedChannels(m_options.channels.begin(), m_options.channels.end());
  for (const auto& configFile : configFiles) {
    processConfigFile(configFile, unmatchedChannels);
  }
  for (const auto& channel : unmatchedChannels) {
    std::vector<std::pair<std::string, std::string>> context{
        {"channel", channel}, {"traceDir", *m_options.traceDir}};
    if (m_options.targetName.has_value()) {
      context.emplace_back("target", *m_options.targetName);
    }
    m_diagnostics.report({DiagnosticSink::Severity::Error, missingChannelInputMessage(channel), std::move(context)});
  }
}

void TraceDirectoryJob::processConfigFile(const std::filesystem::path& configFile,
                                           std::set<std::string>& unmatchedChannels)
{
  const auto solutionSet = TraceRunDiscovery::solutionSetName(configFile);
  try {
    std::vector<TraceRunRawInput> inputs;
    if (!m_options.channels.empty()) {
      inputs = TraceRunDiscovery::selectInputs(configFile, m_options.channels);
      for (const auto& input : inputs) {
        unmatchedChannels.erase(input.channel);
      }
      if (inputs.empty()) {
        return;
      }
    }
    auto config = m_configReader.read(configFile.string());
    DiagnosticSink::Event selected{
        DiagnosticSink::Severity::Info,
        formatMessage(MessageId::SelectedTraceConfiguration),
        {
            {"solutionSet", solutionSet},
            {"path", config.path},
            {"references", std::to_string(config.references.size())},
            {"setups", std::to_string(config.setups.size())},
        },
    };
    selected.visibility = DiagnosticSink::Visibility::Verbose;
    m_diagnostics.report(selected);
    reportConsumedReferenceDiagnostics(config, m_diagnostics);
    if (m_options.channels.empty()) {
      inputs = TraceRunDiscovery::selectInputs(config.path, {}, [&](const auto& rawInput) {
        m_diagnostics.report({
            DiagnosticSink::Severity::Warning,
            formatMessage(MessageId::SkippingExcludedTraceChannel),
            {
                {"solutionSet", solutionSet},
                {"channel", rawInput.channel},
                {"path", rawInput.path.string()},
            },
        });
      });
    }
    processInputs(config, inputs, configFile.parent_path() / (solutionSet + ".traceanalysis.xml"));
  } catch (const std::exception& error) {
    m_diagnostics.report({
        DiagnosticSink::Severity::Error,
        error.what(),
        {
            {"solutionSet", solutionSet},
            {"config", configFile.string()},
        },
    });
  }
}

void TraceDirectoryJob::processInputs(const TraceRunConfig& config, const std::vector<TraceRunRawInput>& inputs,
                                       const std::filesystem::path& xmlPath)
{
  auto xml = prepareTraceCompassXml(m_options.outputFormat, xmlPath, m_diagnostics);
  std::vector<std::pair<std::string, CtfMetadataModel>> completed;
  for (const auto& rawInput : inputs) {
    auto metadata = processInput(config, rawInput);
    if (xml != nullptr && metadata.has_value()) {
      completed.emplace_back(rawInput.channel, std::move(*metadata));
    }
  }
  if (xml != nullptr) {
    try {
      for (const auto& [channel, metadata] : completed) {
        xml->add(channel, metadata);
      }
      xml->finish();
    } catch (const std::exception& error) {
      reportXmlFailure(m_diagnostics, xmlPath, error);
    }
  }
}

std::optional<CtfMetadataModel> TraceDirectoryJob::processInput(const TraceRunConfig& config,
                                                               const TraceRunRawInput& rawInput)
{
  InputDiagnosticSink diagnostics(m_diagnostics, rawInput);
  try {
    auto input = TraceRunDiscovery::resolveInput(config, rawInput);
    reportTraceRunWarnings(input.metadata(), diagnostics);
    FileDecodeJob fileJob(m_options, std::move(input), diagnostics);
    return fileJob.run();
  } catch (const std::exception& error) {
    diagnostics.report({DiagnosticSink::Severity::Error, error.what(), {{"config", config.path}}});
  }
  return std::nullopt;
}
