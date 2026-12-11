/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#ifndef CTRACE_SRC_MODEL_ETMTRACECONFIG_H
#define CTRACE_SRC_MODEL_ETMTRACECONFIG_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

/** @brief Identifies a supported Cortex-M instruction-trace decoder profile. */
enum class EtmCore {
  CortexM4,
  CortexM7,
};

/** @brief Owns capture-time ETM metadata independently of a decoder library. */
struct EtmDecoderConfig {
  EtmCore core = EtmCore::CortexM4;
  std::map<std::string, std::uint32_t> registers;

  /** @brief Returns the first absent profile register, retaining zero as a valid supplied value. */
  std::optional<std::string_view> missingRegister() const
  {
    constexpr std::array<std::string_view, 3U> m4{{"ETMIDR", "ETMCCER", "ETMCR"}};
    constexpr std::array<std::string_view, 10U> m7{{
        "TRCIDR0", "TRCIDR1", "TRCIDR2", "TRCIDR8", "TRCIDR9", "TRCIDR10", "TRCIDR11", "TRCIDR12", "TRCIDR13", "TRCCONFIGR"}};
    if (core == EtmCore::CortexM4) {
      return firstMissingRegister(m4);
    }
    return firstMissingRegister(m7);
  }

private:
  /** @brief Checks named register presence without prescribing hardware values. */
  template <std::size_t Size>
  std::optional<std::string_view> firstMissingRegister(const std::array<std::string_view, Size>& names) const
  {
    for (const auto name : names) {
      if (registers.find(std::string(name)) == registers.end()) {
        return name;
      }
    }
    return std::nullopt;
  }
};

/** @brief Declares one processor's code image without opening the file. */
struct TraceCodeImage {
  std::optional<std::string> processorName;
  // The path remains relative to the trace-run YAML.
  std::string file;
  std::string type;
  std::size_t line = 0U;
};

#endif // CTRACE_SRC_MODEL_ETMTRACECONFIG_H
