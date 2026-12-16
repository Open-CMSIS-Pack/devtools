/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#ifndef CTRACE_SRC_OUTPUT_TRACEOUTPUTCONFIG_H
#define CTRACE_SRC_OUTPUT_TRACEOUTPUTCONFIG_H

#include "ctf/CtfMetadataModel.h"
#include "EtmTraceEvent.h"
#include "TraceRoute.h"
#include "TraceSelection.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

/** @brief Stores the output formats and filters requested by the user. */
struct TraceOutputRequest {
  bool csv = false;
  bool ctf = false;
  TraceSelection selection;
  EtmOutputMode etmOutput = EtmOutputMode::Instructions;
};

/** @brief Configures one CSV output artifact. */
struct CsvOutputConfig {
  std::filesystem::path outputPath;
  TraceSelection selection;
  std::optional<EtmOutputMode> etmMode;
};

/** @brief Configures one independently decoded CTF bundle. */
struct CtfOutputConfig {
  /** @brief Creates a complete CTF output configuration. */
  CtfOutputConfig(std::filesystem::path outputDirectory, TraceSelection selection, CtfMetadataTopology metadata,
                  std::vector<TraceRouteIdentity> routes = {},
                  std::vector<TraceRouteIdentity> excludedEtmRoutes = {})
    : outputDirectory(std::move(outputDirectory)),
      selection(std::move(selection)),
      metadata(std::move(metadata)),
      routes(std::move(routes)),
      excludedEtmRoutes(std::move(excludedEtmRoutes))
  {
  }

  std::filesystem::path outputDirectory;
  TraceSelection selection;
  CtfMetadataTopology metadata;
  std::vector<TraceRouteIdentity> routes;
  /** @brief Known ETM routes excluded by output selection, including their route-local diagnostics. */
  std::vector<TraceRouteIdentity> excludedEtmRoutes;
};

#endif  // CTRACE_SRC_OUTPUT_TRACEOUTPUTCONFIG_H
