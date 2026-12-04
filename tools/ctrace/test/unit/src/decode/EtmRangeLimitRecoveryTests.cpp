/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "CtraceMain.h"
#include "FormattedTraceTestSupport.h"
#include "TestPath.h"
#include "TestPlatform.h"
#include "TestSupport.h"
#include "opencsd/etmv4/trc_pkt_decode_etmv4i.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

/** @brief Qualifies range-limit recovery through the real CLI, formatter, decoder and code images. */
class EtmRangeLimitRecoveryFixture final {
public:
  using Bytes = std::vector<std::uint8_t>;
  using Segment = FormattedTraceTestSupport::Segment;

  struct Result {
    int status;
    std::string output;
    std::string diagnostics;
    std::string csv;
  };

  EtmRangeLimitRecoveryFixture() : m_root("ctrace-etm-range-limit-test")
  {
    m_root.createDirectory();
    std::string config = "ctrace-run:\n  ctrace-disable:\n  ctrace-caps:\n";
    for (const auto id : {6U, 7U}) {
      config += "    - pname: CPU" + std::to_string(id) + "\n"
                "      core: CM7\n"
                "      regs:\n"
                "        - {name: ETMv4_TRCIDR0, value: 0x080006e1}\n"
                "        - {name: ETMv4_TRCIDR1, value: 0x4100f401}\n"
                "        - {name: ETMv4_TRCIDR2, value: 4}\n"
                "        - {name: ETMv4_TRCIDR8, value: 1}\n"
                "        - {name: ETMv4_TRCIDR9, value: 0}\n"
                "        - {name: ETMv4_TRCIDR10, value: 0}\n"
                "        - {name: ETMv4_TRCIDR11, value: 0}\n"
                "        - {name: ETMv4_TRCIDR12, value: 0}\n"
                "        - {name: ETMv4_TRCIDR13, value: 0}\n";
    }
    config += "  ctrace-images:\n";
    for (const auto id : {6U, 7U}) {
      config += "    - file: CPU" + std::to_string(id) + ".hex\n"
                "      type: hex\n"
                "      pname: CPU" + std::to_string(id) + "\n";
      std::string image;
      for (const auto address : {0x1000U, 0x1800U, 0x2000U, 0x3000U}) {
        // The damaged source has four non-waypoints before BX LR at 0x2008.
        // The healthy source has BX LR at the same address, using its own image.
        const Bytes code = id == 6U && address == 0x2000U
            ? Bytes{0U, 0xbfU, 0U, 0xbfU, 0U, 0xbfU, 0U, 0xbfU, 0x70U, 0x47U}
            : Bytes{0x70U, 0x47U};
        image += hexRecord(static_cast<std::uint16_t>(address), code);
      }
      writeTestFile(m_root.path() / ("CPU" + std::to_string(id) + ".hex"), image + ":00000001FF\n");
    }
    config += "  ctrace-refs:\n";
    for (const auto id : {6U, 7U}) {
      config += "    - ref: CPU" + std::to_string(id) + "/instructions\n"
                "      type: etmv4\n"
                "      pname: CPU" + std::to_string(id) + "\n"
                "      stream: " + std::to_string(id) + "\n"
                "      regs:\n"
                "        - {name: ETMv4_TRCCONFIGR, value: 1}\n"
                "        - {name: ETMv4_TRCTRACEIDR, value: " + std::to_string(id) + "}\n";
    }
    writeTestFile(m_root.path() / "capture.ctrace-run.yml", config);
  }

  static void append(Bytes& bytes, const Bytes& suffix)
  {
    bytes.insert(bytes.end(), suffix.begin(), suffix.end());
  }

  static Bytes address(std::uint32_t pc, bool context = true)
  {
    Bytes bytes{static_cast<std::uint8_t>(context ? 0x83U : 0x9bU),
                static_cast<std::uint8_t>(pc >> 1U), static_cast<std::uint8_t>(pc >> 8U),
                static_cast<std::uint8_t>(pc >> 16U), static_cast<std::uint8_t>(pc >> 24U)};
    if (context) {
      bytes.push_back(0x03U);
    }
    return bytes;
  }

  static Bytes execute() { return {0xf7U, 0x2dU, 0x01U}; }

  static Bytes synchronization()
  {
    Bytes bytes(11U, 0U);
    append(bytes, {0x80U, 0x01U, 0x01U, 0U}); // A-Sync and Trace Info.
    return bytes;
  }

  static Bytes trace(std::uint32_t pc)
  {
    auto bytes = synchronization();
    append(bytes, address(pc));
    append(bytes, execute());
    return bytes;
  }

  static Bytes fault(bool exception)
  {
    auto bytes = address(0x2000U);
    if (exception) {
      append(bytes, {0x06U, 0x02U}); // Exception 1 with preferred return address 0x2008.
      append(bytes, address(0x2008U, false));
      append(bytes, {0x2dU, 0x01U});
    } else {
      append(bytes, execute());
    }
    return bytes;
  }

  static Bytes incompleteSynchronization()
  {
    auto bytes = address(0x1800U);
    append(bytes, execute()); // Address/context without A-Sync cannot restore trust.
    append(bytes, synchronization());
    append(bytes, address(0x1800U, false));
    append(bytes, execute()); // A-Sync/Trace Info/address still lacks fresh context.
    return bytes;
  }

  Result run(const std::vector<Segment>& segments)
  {
    const auto raw = FormattedTraceTestSupport::memoryAlignedFrames(segments);
    writeTestFile(m_root.path() / "capture.TB.raw", std::string(raw.begin(), raw.end()));
    ConsoleCapture console;
    const auto status = CtraceMain({"ctrace", m_root.path().string(), "--csv", "--channel", "TB"});
    return {status, console.output.str(), console.diagnostics.str(),
            readTestTextFile(m_root.path() / "capture.TB.instructions.csv")};
  }

  static std::vector<std::string> instructionPcs(const std::string& csv, unsigned id)
  {
    std::istringstream input(csv);
    std::vector<std::string> pcs;
    const auto marker = "," + std::to_string(id) + ",ETMv4,INSTRUCTION,,";
    for (std::string line; std::getline(input, line);) {
      const auto row = line.find(marker);
      if (row != std::string::npos) {
        const auto opcodeEnd = line.find(',', row + marker.size());
        require(opcodeEnd != std::string::npos, "instruction CSV contains opcode and PC");
        const auto pcEnd = line.find(',', opcodeEnd + 1U);
        require(pcEnd != std::string::npos, "instruction CSV contains complete PC field");
        pcs.push_back(line.substr(opcodeEnd + 1U, pcEnd - opcodeEnd - 1U));
      }
    }
    return pcs;
  }

private:
  class ConsoleCapture final {
  public:
    ConsoleCapture() : m_stdout(std::cout.rdbuf(output.rdbuf())), m_stderr(std::cerr.rdbuf(diagnostics.rdbuf())) {}
    ~ConsoleCapture()
    {
      std::cout.rdbuf(m_stdout);
      std::cerr.rdbuf(m_stderr);
    }
    std::ostringstream output;
    std::ostringstream diagnostics;
  private:
    std::streambuf* m_stdout;
    std::streambuf* m_stderr;
  };

  static std::string hexRecord(std::uint16_t address, const Bytes& payload)
  {
    Bytes bytes{static_cast<std::uint8_t>(payload.size()), static_cast<std::uint8_t>(address >> 8U),
                static_cast<std::uint8_t>(address), 0U};
    append(bytes, payload);
    unsigned sum = 0U;
    for (const auto byte : bytes) {
      sum += byte;
    }
    bytes.push_back(static_cast<std::uint8_t>(0U - sum));
    std::ostringstream text;
    text << ':' << std::hex << std::setfill('0');
    for (const auto byte : bytes) {
      text << std::setw(2) << static_cast<unsigned>(byte);
    }
    return text.str() + '\n';
  }

  TemporaryTestPath m_root;
};

TEST(CtraceUnitTests, testEtmInstructionRangeLimitRecoveryRetainsPrefixAndHealthySourceButFailsCli)
{
  TestPlatform::withEnvironmentVariable(OCSD_ENV_INSTR_RANGE_LIMIT, "3", [] {
    using Fixture = EtmRangeLimitRecoveryFixture;
    for (const auto exception : {false, true}) {
      SCOPED_TRACE(exception);
      Fixture fixture;
      auto healthy = Fixture::address(0x2000U);
      Fixture::append(healthy, Fixture::execute());
      const auto result = fixture.run({{6U, Fixture::trace(0x1000U)}, {7U, Fixture::trace(0x1000U)},
          {6U, Fixture::fault(exception)}, {7U, healthy}, {6U, Fixture::incompleteSynchronization()},
          {6U, Fixture::trace(0x3000U)}});
      EXPECT_EQ(result.status, 1) << result.diagnostics;
      EXPECT_TRUE(result.output.empty());
      EXPECT_FALSE(result.diagnostics.empty());
      EXPECT_EQ(Fixture::instructionPcs(result.csv, 6U),
                (std::vector<std::string>{"0x00001000", "0x00003000"})) << result.csv;
      // No fresh A-Sync was sent on source 7: its pre-error context and decoder remain valid.
      EXPECT_EQ(Fixture::instructionPcs(result.csv, 7U),
                (std::vector<std::string>{"0x00001000", "0x00002000"})) << result.csv;
      EXPECT_EQ(result.csv.find(",0xbf00,"), std::string::npos) << result.csv;
    }
  });
}

TEST(CtraceUnitTests, testEtmInstructionRangeLimitWithoutResynchronizationStillPreservesOtherSource)
{
  TestPlatform::withEnvironmentVariable(OCSD_ENV_INSTR_RANGE_LIMIT, "3", [] {
    using Fixture = EtmRangeLimitRecoveryFixture;
    Fixture fixture;
    auto damaged = Fixture::trace(0x1000U);
    Fixture::append(damaged, Fixture::fault(false));
    const auto result = fixture.run({{6U, damaged}, {7U, Fixture::trace(0x2000U)}});
    EXPECT_EQ(result.status, 1) << result.diagnostics;
    EXPECT_EQ(Fixture::instructionPcs(result.csv, 6U), (std::vector<std::string>{"0x00001000"}));
    EXPECT_EQ(Fixture::instructionPcs(result.csv, 7U), (std::vector<std::string>{"0x00002000"}));
    EXPECT_EQ(result.csv.find(",0xbf00,"), std::string::npos);
  });
}
