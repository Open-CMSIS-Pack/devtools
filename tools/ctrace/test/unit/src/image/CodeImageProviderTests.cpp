/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "CodeImageProvider.h"
#include "TestPath.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

/** @brief Builds small independent image files with explicit bytes and execution addresses. */
class CodeImageFixture {
public:
  using Bytes = std::vector<std::uint8_t>;

  struct Section {
    std::string name;
    std::uint32_t address;
    Bytes bytes;
    std::uint32_t type = 1U;
    std::uint32_t flags = 6U;
    std::uint32_t memorySize = 0U;
  };

  CodeImageFixture()
    : m_root("ctrace-code-image-test")
  {
    m_root.createDirectory();
  }

  std::filesystem::path write(const Bytes& bytes)
  {
    const auto path = m_root.path() / ("image-" + std::to_string(m_nextFile++) + ".input");
    std::ofstream stream(path, std::ios::binary);
    stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    stream.close();
    if (!stream) {
      throw std::runtime_error("cannot write code-image fixture");
    }
    return path;
  }

  std::filesystem::path write(const std::string& text)
  {
    return write(Bytes(text.begin(), text.end()));
  }

  static std::string record(std::uint8_t type, std::uint16_t address, const Bytes& data)
  {
    Bytes bytes{static_cast<std::uint8_t>(data.size()), static_cast<std::uint8_t>(address >> 8U),
                static_cast<std::uint8_t>(address & 0xffU), type};
    bytes.insert(bytes.end(), data.begin(), data.end());
    std::uint32_t sum = 0U;
    for (const auto byte : bytes) {
      sum += byte;
    }
    bytes.push_back(static_cast<std::uint8_t>((0U - sum) & 0xffU));
    std::ostringstream text;
    text << ':' << std::hex << std::uppercase << std::setfill('0');
    for (const auto byte : bytes) {
      text << std::setw(2) << static_cast<unsigned>(byte);
    }
    return text.str() + '\n';
  }

  static std::string hex(std::uint16_t address, const Bytes& bytes)
  {
    return record(0U, address, bytes) + record(1U, 0U, {});
  }

  static void put16(Bytes& bytes, std::size_t offset, std::uint16_t value)
  {
    bytes.at(offset) = static_cast<std::uint8_t>(value & 0xffU);
    bytes.at(offset + 1U) = static_cast<std::uint8_t>(value >> 8U);
  }

  static void put32(Bytes& bytes, std::size_t offset, std::uint32_t value)
  {
    for (unsigned index = 0U; index < 4U; ++index) {
      bytes.at(offset + index) = static_cast<std::uint8_t>((value >> (8U * index)) & 0xffU);
    }
  }

  static std::uint32_t get32(const Bytes& bytes, std::size_t offset)
  {
    return static_cast<std::uint32_t>(bytes.at(offset)) |
           (static_cast<std::uint32_t>(bytes.at(offset + 1U)) << 8U) |
           (static_cast<std::uint32_t>(bytes.at(offset + 2U)) << 16U) |
           (static_cast<std::uint32_t>(bytes.at(offset + 3U)) << 24U);
  }

  static Bytes elf(const std::vector<Section>& sections, bool programHeader = false)
  {
    Bytes bytes(0x100U, 0U);
    bytes[0] = 0x7fU;
    bytes[1] = 'E';
    bytes[2] = 'L';
    bytes[3] = 'F';
    bytes[4] = 1U;
    bytes[5] = 1U;
    bytes[6] = 1U;
    put16(bytes, 16U, 2U);
    put16(bytes, 18U, 40U);
    put32(bytes, 20U, 1U);
    put16(bytes, 40U, 52U);
    put16(bytes, 46U, 40U);
    put16(bytes, 48U, static_cast<std::uint16_t>(sections.size() + 2U));
    put16(bytes, 50U, static_cast<std::uint16_t>(sections.size() + 1U));

    Bytes names{0U};
    std::vector<std::uint32_t> nameOffsets;
    std::vector<std::uint32_t> dataOffsets;
    for (const auto& entry : sections) {
      nameOffsets.push_back(static_cast<std::uint32_t>(names.size()));
      names.insert(names.end(), entry.name.begin(), entry.name.end());
      names.push_back(0U);
      dataOffsets.push_back(static_cast<std::uint32_t>(bytes.size()));
      if (entry.type != 8U) {
        bytes.insert(bytes.end(), entry.bytes.begin(), entry.bytes.end());
      }
    }
    const auto stringTableName = static_cast<std::uint32_t>(names.size());
    const std::string stringTableLabel = ".shstrtab";
    names.insert(names.end(), stringTableLabel.begin(), stringTableLabel.end());
    names.push_back(0U);
    const auto stringTableOffset = static_cast<std::uint32_t>(bytes.size());
    bytes.insert(bytes.end(), names.begin(), names.end());
    while (bytes.size() % 4U != 0U) {
      bytes.push_back(0U);
    }
    const auto table = static_cast<std::uint32_t>(bytes.size());
    put32(bytes, 32U, table);
    bytes.resize(bytes.size() + (sections.size() + 2U) * 40U, 0U);
    for (std::size_t index = 0U; index < sections.size(); ++index) {
      const auto& entry = sections[index];
      const auto header = table + (index + 1U) * 40U;
      put32(bytes, header, nameOffsets[index]);
      put32(bytes, header + 4U, entry.type);
      put32(bytes, header + 8U, entry.flags);
      put32(bytes, header + 12U, entry.address);
      put32(bytes, header + 16U, dataOffsets[index]);
      put32(bytes, header + 20U, entry.type == 8U ? entry.memorySize : static_cast<std::uint32_t>(entry.bytes.size()));
      put32(bytes, header + 32U, 1U);
    }
    const auto namesHeader = table + (sections.size() + 1U) * 40U;
    put32(bytes, namesHeader, stringTableName);
    put32(bytes, namesHeader + 4U, 3U);
    put32(bytes, namesHeader + 16U, stringTableOffset);
    put32(bytes, namesHeader + 20U, static_cast<std::uint32_t>(names.size()));
    put32(bytes, namesHeader + 32U, 1U);

    if (programHeader) {
      put32(bytes, 28U, 52U);
      put16(bytes, 42U, 32U);
      put16(bytes, 44U, 1U);
      put32(bytes, 52U, 1U);
      put32(bytes, 56U, dataOffsets.at(0U));
      put32(bytes, 60U, sections.at(0U).address);
      put32(bytes, 64U, 0x08000000U); // Deliberately different load/physical address.
      put32(bytes, 68U, static_cast<std::uint32_t>(sections.at(0U).bytes.size()));
      put32(bytes, 72U, static_cast<std::uint32_t>(sections.at(0U).bytes.size()));
      put32(bytes, 76U, 5U);
      put32(bytes, 80U, 1U);
    }
    return bytes;
  }

  static Bytes read(const CodeImageProvider& provider, std::uint64_t address, std::size_t size)
  {
    Bytes bytes(size, 0xffU);
    bytes.resize(provider.read(address, bytes.data(), bytes.size()));
    return bytes;
  }

  static std::string failure(const std::function<void()>& operation)
  {
    try {
      operation();
    } catch (const std::exception& error) {
      return error.what();
    }
    return {};
  }

private:
  TemporaryTestPath m_root;
  unsigned m_nextFile = 0U;
};

/** @brief Injects deterministic seek, short-read and post-size-check growth failures. */
class CodeImageFaultStream final : public std::istream {
public:
  enum class Fault { None, Seek, ShortRead, Growth };

  CodeImageFaultStream(const std::string& contents, Fault fault)
    : std::istream(nullptr), m_buffer(contents, fault)
  {
    rdbuf(&m_buffer);
  }

private:
  class Buffer final : public std::stringbuf {
  public:
    Buffer(const std::string& contents, Fault fault)
      : std::stringbuf(contents + (fault == Fault::Growth ? "x" : ""), std::ios::in), m_fault(fault)
    {
    }

  protected:
    pos_type seekoff(off_type offset, std::ios::seekdir direction, std::ios::openmode mode) override
    {
      if (direction == std::ios::end && m_fault == Fault::Seek) {
        return pos_type(off_type(-1));
      }
      if (direction == std::ios::end && m_fault == Fault::Growth) {
        // The extra byte appears after the size check's end position was obtained.
        return std::stringbuf::seekoff(offset - off_type(1), direction, mode);
      }
      return std::stringbuf::seekoff(offset, direction, mode);
    }

    std::streamsize xsgetn(char* output, std::streamsize count) override
    {
      return std::stringbuf::xsgetn(output, m_fault == Fault::ShortRead && count > 0 ? count - 1 : count);
    }

  private:
    Fault m_fault;
  };

  Buffer m_buffer;
};

TEST(CtraceUnitTests, testCodeImageCrc32MatchesZlibCheckValues)
{
  const std::string check = "123456789";
  EXPECT_EQ(CodeImageProvider::crc32({check.begin(), check.end()}), 0xcbf43926U);
  EXPECT_EQ(CodeImageProvider::crc32({}), 0U);
  EXPECT_EQ(CodeImageProvider::crc32({0U}), 0xd202ef8dU);
}

TEST(CtraceUnitTests, testCodeImageHexExtendedAddressesAndStartRecords)
{
  CodeImageFixture file;
  const auto path = file.write(CodeImageFixture::record(4U, 0U, {0x08U, 0U}) +
                               CodeImageFixture::record(0U, 0x100U, {1U, 2U}) +
                               CodeImageFixture::record(3U, 0U, {0x10U, 0U, 0x20U, 0U}) +
                               CodeImageFixture::record(5U, 0U, {0xdeU, 0xadU, 0xbeU, 0xefU}) +
                               CodeImageFixture::record(0U, 0x102U, {3U, 4U}) +
                               CodeImageFixture::record(2U, 0U, {0x20U, 0U}) +
                               CodeImageFixture::record(0U, 0x20U, {5U, 6U}) +
                               CodeImageFixture::record(1U, 0U, {}));
  CodeImageProvider provider;
  provider.load(path, CodeImageFormat::IntelHex);
  EXPECT_EQ(CodeImageFixture::read(provider, 0x08000100U, 8U), (CodeImageFixture::Bytes{1U, 2U, 3U, 4U}));
  EXPECT_EQ(CodeImageFixture::read(provider, 0x20020U, 8U), (CodeImageFixture::Bytes{5U, 6U}));
  EXPECT_TRUE(CodeImageFixture::read(provider, 0xdeadbeefU, 4U).empty());
  ASSERT_EQ(provider.regions().size(), 2U);
  EXPECT_EQ(provider.regions()[0].address, 0x20020U);
}

TEST(CtraceUnitTests, testCodeImageHexAcceptsLineEndingVariantsAndLowercase)
{
  CodeImageFixture file;
  std::string original = CodeImageFixture::hex(0x1000U, {0xabU, 0xcdU});
  for (const auto& ending : {std::string("\n"), std::string("\r\n"), std::string("\r")}) {
    SCOPED_TRACE(ending);
    std::string text;
    for (auto character : original) {
      if (character == '\n') {
        text += ending;
      } else {
        if (character >= 'A' && character <= 'F') {
          character = static_cast<char>(character - 'A' + 'a');
        }
        text += character;
      }
    }
    CodeImageProvider provider;
    provider.load(file.write(text), CodeImageFormat::IntelHex);
    EXPECT_EQ(CodeImageFixture::read(provider, 0x1000U, 3U), (CodeImageFixture::Bytes{0xabU, 0xcdU}));
  }
  original.pop_back();
  CodeImageProvider provider;
  provider.load(file.write(original), CodeImageFormat::IntelHex);
  EXPECT_FALSE(provider.empty());
}

TEST(CtraceUnitTests, testCodeImageReadPreservesHolesAndReturnsExactAvailableBytes)
{
  CodeImageFixture file;
  CodeImageProvider provider;
  provider.load(file.write(CodeImageFixture::record(0U, 0x1000U, {0U, 0xf0U}) +
                           CodeImageFixture::record(0U, 0x1004U, {0xfeU, 0xe7U}) +
                           CodeImageFixture::record(1U, 0U, {})), CodeImageFormat::IntelHex);
  std::array<std::uint8_t, 8> destination{};
  destination.fill(0xa5U);
  EXPECT_EQ(provider.read(0x1000U, destination.data(), destination.size()), 2U);
  EXPECT_EQ(destination[0], 0U);
  EXPECT_EQ(destination[1], 0xf0U); // An incomplete Thumb-32 opcode stays a two-byte read.
  EXPECT_TRUE(std::all_of(destination.begin() + 2, destination.end(), [](auto byte) { return byte == 0xa5U; }));
  EXPECT_EQ(provider.read(0x1002U, destination.data(), destination.size()), 0U);
  EXPECT_EQ(provider.read(0x0fffU, destination.data(), destination.size()), 0U);
  EXPECT_EQ(provider.read(0x1004U, destination.data(), destination.size()), 2U);
  EXPECT_EQ(provider.read(0x1006U, destination.data(), destination.size()), 0U);
  EXPECT_EQ(provider.read(0x1000U, nullptr, 0U), 0U);
  EXPECT_THROW(provider.read(0x1000U, nullptr, 1U), std::invalid_argument);
}

TEST(CtraceUnitTests, testCodeImageMergesAdjacentAndIdenticalOverlappingFiles)
{
  CodeImageFixture file;
  CodeImageProvider provider;
  provider.load(file.write(CodeImageFixture::hex(0x1002U, {3U, 4U})), CodeImageFormat::IntelHex);
  provider.load(file.write(CodeImageFixture::hex(0x1000U, {1U, 2U, 3U})), CodeImageFormat::IntelHex);
  provider.load(file.write(CodeImageFixture::hex(0x1001U, {2U})), CodeImageFormat::IntelHex);
  provider.load(file.write(CodeImageFixture::hex(0x1004U, {5U, 6U})), CodeImageFormat::IntelHex);
  ASSERT_EQ(provider.regions().size(), 1U);
  EXPECT_EQ(provider.regions().front().address, 0x1000U);
  EXPECT_EQ(CodeImageFixture::read(provider, 0x1001U, 20U), (CodeImageFixture::Bytes{2U, 3U, 4U, 5U, 6U}));
}

TEST(CtraceUnitTests, testCodeImageRejectsConflictingOverlapsAtomically)
{
  CodeImageFixture file;
  CodeImageProvider provider;
  provider.load(file.write(CodeImageFixture::hex(0x1000U, {1U, 2U, 3U})), CodeImageFormat::IntelHex);
  const auto conflicting = file.write(CodeImageFixture::record(0U, 0x2000U, {4U}) +
                                      CodeImageFixture::record(0U, 0x1002U, {9U}) +
                                      CodeImageFixture::record(1U, 0U, {}));
  EXPECT_THROW(provider.load(conflicting, CodeImageFormat::IntelHex), std::runtime_error);
  EXPECT_EQ(CodeImageFixture::read(provider, 0x1000U, 4U), (CodeImageFixture::Bytes{1U, 2U, 3U}));
  EXPECT_TRUE(CodeImageFixture::read(provider, 0x2000U, 1U).empty());

  CodeImageProvider empty;
  EXPECT_THROW(empty.load(file.write(CodeImageFixture::record(0U, 0x1000U, {1U, 2U}) +
                                     CodeImageFixture::record(0U, 0x1001U, {3U}) +
                                     CodeImageFixture::record(1U, 0U, {})), CodeImageFormat::IntelHex), std::runtime_error);
  EXPECT_TRUE(empty.empty());
}

TEST(CtraceUnitTests, testCodeImageHexAddressBoundsDoNotWrap)
{
  CodeImageFixture file;
  const auto highBase = CodeImageFixture::record(4U, 0U, {0xffU, 0xffU});
  CodeImageProvider provider;
  provider.load(file.write(highBase + CodeImageFixture::hex(0xffffU, {0xa5U})), CodeImageFormat::IntelHex);
  EXPECT_EQ(CodeImageFixture::read(provider, 0xffffffffU, 4U), (CodeImageFixture::Bytes{0xa5U}));
  EXPECT_TRUE(CodeImageFixture::read(provider, 0x100000000ULL, 4U).empty());
  EXPECT_TRUE(CodeImageFixture::read(provider, std::numeric_limits<std::uint64_t>::max(), 4U).empty());
  EXPECT_THROW(provider.load(file.write(highBase + CodeImageFixture::hex(0xffffU, {1U, 2U})),
                             CodeImageFormat::IntelHex), std::runtime_error);
  EXPECT_EQ(CodeImageFixture::read(provider, 0xffffffffU, 4U), (CodeImageFixture::Bytes{0xa5U}));
}

TEST(CtraceUnitTests, testCodeImageHexRejectsMalformedRecords)
{
  CodeImageFixture file;
  const auto eof = CodeImageFixture::record(1U, 0U, {});
  auto wrongCount = CodeImageFixture::record(0U, 0x1000U, {1U, 2U});
  wrongCount[2] = '3';
  auto wrongChecksum = CodeImageFixture::record(0U, 0x1000U, {1U, 2U});
  wrongChecksum[wrongChecksum.size() - 2U] = wrongChecksum[wrongChecksum.size() - 2U] == '0' ? '1' : '0';
  const std::vector<std::string> invalid = {
      "", ":", "not HEX\n" + eof, ":00000001FG\n", ":00000001FF0\n", wrongCount + eof,
      wrongChecksum + eof, CodeImageFixture::record(0U, 0U, {1U}), eof + eof,
      eof + CodeImageFixture::record(0U, 0U, {1U}), CodeImageFixture::record(1U, 1U, {}),
      CodeImageFixture::record(1U, 0U, {0U}), CodeImageFixture::record(2U, 0U, {0U}) + eof,
      CodeImageFixture::record(4U, 1U, {0U, 1U}) + eof, CodeImageFixture::record(4U, 0U, {0U, 1U, 2U}) + eof,
      CodeImageFixture::record(3U, 0U, {0U, 1U}) + eof, CodeImageFixture::record(5U, 0U, {0U, 1U}) + eof,
      CodeImageFixture::record(6U, 0U, {}) + eof};
  for (const auto& text : invalid) {
    SCOPED_TRACE(text);
    CodeImageProvider provider;
    EXPECT_THROW(provider.load(file.write(text), CodeImageFormat::IntelHex), std::runtime_error);
    EXPECT_TRUE(provider.empty());
  }
}

TEST(CtraceUnitTests, testCodeImageOptionalCrcChecksCompleteOriginalFile)
{
  CodeImageFixture file;
  const auto text = CodeImageFixture::hex(0x1000U, {1U, 2U});
  const CodeImageFixture::Bytes bytes(text.begin(), text.end());
  const auto expected = CodeImageProvider::crc32(bytes);
  CodeImageProvider provider;
  provider.load(file.write(bytes), CodeImageFormat::IntelHex, expected);
  const auto changed = file.write(text + '\n'); // Identical mapped code, different original file bytes.
  EXPECT_NE(CodeImageFixture::failure([&] { provider.load(changed, CodeImageFormat::IntelHex, expected); }).find("CRC32"),
            std::string::npos);
  provider.load(changed, CodeImageFormat::IntelHex); // Verification remains opt-in.
  EXPECT_EQ(CodeImageFixture::read(provider, 0x1000U, 4U), (CodeImageFixture::Bytes{1U, 2U}));

  const CodeImageFixture::Bytes invalid{'b', 'a', 'd'};
  const auto invalidPath = file.write(invalid);
  EXPECT_NE(CodeImageFixture::failure([&] { provider.load(invalidPath, CodeImageFormat::Elf, 0U); }).find("CRC32"),
            std::string::npos);
  EXPECT_THROW(provider.load(invalidPath, CodeImageFormat::Elf, CodeImageProvider::crc32(invalid)), std::runtime_error);
  EXPECT_EQ(provider.regions().size(), 1U);
}

TEST(CtraceUnitTests, testCodeImageInputFailuresPreservePreviouslyLoadedBytes)
{
  const auto text = CodeImageFixture::hex(0x1000U, {0x70U, 0x47U});
  const std::filesystem::path path("controlled-image.hex");
  for (const auto fault : {CodeImageFaultStream::Fault::Seek, CodeImageFaultStream::Fault::ShortRead,
                           CodeImageFaultStream::Fault::Growth}) {
    SCOPED_TRACE(static_cast<unsigned>(fault));
    auto selected = CodeImageFaultStream::Fault::None;
    unsigned opens = 0U;
    CodeImageProvider provider([&](const std::filesystem::path& requested) {
      EXPECT_EQ(requested, path);
      ++opens;
      return std::make_unique<CodeImageFaultStream>(text, selected);
    });
    provider.load(path, CodeImageFormat::IntelHex);
    selected = fault;
    const auto message = CodeImageFixture::failure([&] { provider.load(path, CodeImageFormat::IntelHex); });
    const auto expected = fault == CodeImageFaultStream::Fault::Seek ? "Cannot determine a supported size" :
      fault == CodeImageFaultStream::Fault::ShortRead ? "Cannot read complete code image" : "changed size while reading";
    EXPECT_NE(message.find(expected), std::string::npos);
    EXPECT_EQ(opens, 2U); // Exactly one stream supplies each load, including its size/CRC/read checks.
    EXPECT_EQ(CodeImageFixture::read(provider, 0x1000U, 4U), (CodeImageFixture::Bytes{0x70U, 0x47U}));
  }
}

TEST(CtraceUnitTests, testCodeImageMissingControlledStreamIsAnOpenFailure)
{
  CodeImageProvider provider([](const std::filesystem::path&) { return std::unique_ptr<std::istream>{}; });
  EXPECT_THROW(provider.load("missing.hex", CodeImageFormat::IntelHex), std::runtime_error);
  EXPECT_TRUE(provider.empty());
}

TEST(CtraceUnitTests, testCodeImageElfMapsExecutableSectionsAtExecutionAddresses)
{
  CodeImageFixture file;
  const auto bytes = CodeImageFixture::elf({{"arbitrary RAM code name", 0x20000000U, {0xfeU, 0xe7U}},
                                          {".data", 0x20000010U, {1U, 2U}, 1U, 3U},
                                          {".bss", 0x20000020U, {}, 8U, 3U, 32U},
                                          {"nonallocated code", 0x20000040U, {3U, 4U}, 1U, 4U}}, true);
  CodeImageProvider provider;
  provider.load(file.write(bytes), CodeImageFormat::Elf, CodeImageProvider::crc32(bytes));
  EXPECT_EQ(CodeImageFixture::read(provider, 0x20000000U, 4U), (CodeImageFixture::Bytes{0xfeU, 0xe7U}));
  EXPECT_TRUE(CodeImageFixture::read(provider, 0x08000000U, 4U).empty()); // PT_LOAD p_paddr is not the execution map.
  EXPECT_TRUE(CodeImageFixture::read(provider, 0x20000010U, 4U).empty());
  EXPECT_TRUE(CodeImageFixture::read(provider, 0x20000020U, 4U).empty());
  EXPECT_TRUE(CodeImageFixture::read(provider, 0x20000040U, 4U).empty());
  EXPECT_EQ(provider.regions().size(), 1U);
}

TEST(CtraceUnitTests, testCodeImageElfPreservesHolesAndJoinsAdjacentSections)
{
  CodeImageFixture file;
  CodeImageProvider provider;
  provider.load(file.write(CodeImageFixture::elf({{"later", 0x1002U, {0xfeU, 0xbfU}},
                                                 {"first", 0x1000U, {0xffU, 0xf7U}},
                                                 {"after hole", 0x1008U, {0xfeU, 0xe7U}}})), CodeImageFormat::Elf);
  EXPECT_EQ(CodeImageFixture::read(provider, 0x1000U, 12U), (CodeImageFixture::Bytes{0xffU, 0xf7U, 0xfeU, 0xbfU}));
  EXPECT_TRUE(CodeImageFixture::read(provider, 0x1004U, 4U).empty());
  EXPECT_EQ(CodeImageFixture::read(provider, 0x1008U, 4U).size(), 2U);
  ASSERT_EQ(provider.regions().size(), 2U);
}

TEST(CtraceUnitTests, testCodeImageElfSupportsExtendedSectionIndexesAndUnnamedSections)
{
  CodeImageFixture file;
  auto bytes = CodeImageFixture::elf({{".text", 0x1000U, {0xfeU, 0xe7U}}});
  const auto table = CodeImageFixture::get32(bytes, 32U);
  CodeImageFixture::put16(bytes, 48U, 0U);
  CodeImageFixture::put32(bytes, table + 20U, 3U);
  CodeImageFixture::put16(bytes, 50U, 0xffffU);
  CodeImageFixture::put32(bytes, table + 24U, 2U);
  CodeImageProvider provider;
  provider.load(file.write(bytes), CodeImageFormat::Elf);
  EXPECT_EQ(CodeImageFixture::read(provider, 0x1000U, 4U), (CodeImageFixture::Bytes{0xfeU, 0xe7U}));

  CodeImageFixture::put16(bytes, 50U, 0U);
  CodeImageFixture::put32(bytes, table + 40U, 0U);
  CodeImageFixture::put32(bytes, table + 80U, 0U);
  provider.load(file.write(bytes), CodeImageFormat::Elf);
  EXPECT_EQ(provider.regions().size(), 1U);
}

TEST(CtraceUnitTests, testCodeImageElfRejectsUnsupportedHeaders)
{
  CodeImageFixture file;
  const auto valid = CodeImageFixture::elf({{".text", 0x1000U, {0xfeU, 0xe7U}}});
  const std::vector<std::pair<std::size_t, std::uint8_t>> changes = {
      {0U, 0U}, {4U, 2U}, {5U, 2U}, {6U, 0U}, {16U, 1U}, {16U, 3U}, {18U, 3U},
      {20U, 0U}, {40U, 0U}, {46U, 0U}};
  for (const auto& [offset, value] : changes) {
    SCOPED_TRACE(offset);
    auto bytes = valid;
    bytes[offset] = value;
    CodeImageProvider provider;
    EXPECT_THROW(provider.load(file.write(bytes), CodeImageFormat::Elf), std::runtime_error);
  }
  for (const auto length : {0U, 4U, 16U, 51U}) {
    SCOPED_TRACE(length);
    CodeImageProvider provider;
    EXPECT_THROW(provider.load(file.write(CodeImageFixture::Bytes(valid.begin(), valid.begin() + length)),
                               CodeImageFormat::Elf), std::runtime_error);
  }
  auto sectionless = valid;
  CodeImageFixture::put32(sectionless, 32U, 0U);
  CodeImageProvider provider;
  EXPECT_THROW(provider.load(file.write(sectionless), CodeImageFormat::Elf), std::runtime_error);
  auto zeroExtendedCount = valid;
  CodeImageFixture::put16(zeroExtendedCount, 48U, 0U); // Extended count comes from the null section's zero size.
  EXPECT_THROW(provider.load(file.write(zeroExtendedCount), CodeImageFormat::Elf), std::runtime_error);
}

TEST(CtraceUnitTests, testCodeImageElfRejectsMalformedSectionNameTables)
{
  CodeImageFixture file;
  const auto valid = CodeImageFixture::elf({{".text", 0x1000U, {0x70U, 0x47U}}});
  const auto table = CodeImageFixture::get32(valid, 32U);
  const auto strings = table + 80U;
  const auto names = CodeImageFixture::get32(valid, strings + 16U);
  const auto nameSize = CodeImageFixture::get32(valid, strings + 20U);
  std::vector<CodeImageFixture::Bytes> malformed;
  auto bytes = valid;
  CodeImageFixture::put16(bytes, 50U, 3U); // Index is past the complete three-entry section table.
  malformed.push_back(bytes);
  bytes = valid;
  CodeImageFixture::put16(bytes, 50U, 0U); // Named sections cannot omit their string table.
  malformed.push_back(bytes);
  bytes = valid;
  CodeImageFixture::put32(bytes, strings + 4U, 1U); // Section-name table must have SHT_STRTAB type.
  malformed.push_back(bytes);
  bytes = valid;
  CodeImageFixture::put32(bytes, strings + 20U, 0U); // Empty table cannot contain its required null string.
  malformed.push_back(bytes);
  bytes = valid;
  bytes[names] = 'x';
  malformed.push_back(bytes);
  bytes = valid;
  bytes[names + nameSize - 1U] = 'x';
  malformed.push_back(bytes);
  for (std::size_t index = 0U; index < malformed.size(); ++index) {
    SCOPED_TRACE(index);
    CodeImageProvider provider;
    EXPECT_THROW(provider.load(file.write(malformed[index]), CodeImageFormat::Elf), std::runtime_error);
    EXPECT_TRUE(provider.empty());
  }
}

TEST(CtraceUnitTests, testCodeImageElfRejectsUnsupportedSectionFeatures)
{
  CodeImageFixture file;
  const auto valid = CodeImageFixture::elf({{".text", 0x1000U, {0xfeU, 0xe7U}}});
  const auto table = CodeImageFixture::get32(valid, 32U);
  const std::vector<std::pair<std::size_t, std::uint32_t>> changes = {
      {table + 44U, 4U}, {table + 44U, 9U}, {table + 44U, 19U}, {table + 44U, 6U},
      {table + 48U, 0x806U}, {table + 72U, 3U}, {table + 76U, 3U}, {table + 4U, 1U}};
  for (const auto& [offset, value] : changes) {
    SCOPED_TRACE(offset);
    SCOPED_TRACE(value);
    auto bytes = valid;
    CodeImageFixture::put32(bytes, offset, value);
    CodeImageProvider provider;
    EXPECT_THROW(provider.load(file.write(bytes), CodeImageFormat::Elf), std::runtime_error);
  }
}

TEST(CtraceUnitTests, testCodeImageElfRejectsOutOfBoundsTablesAndSections)
{
  CodeImageFixture file;
  const auto valid = CodeImageFixture::elf({{".text", 0x1000U, {0xfeU, 0xe7U}}});
  const auto table = CodeImageFixture::get32(valid, 32U);
  const std::vector<std::pair<std::size_t, std::uint32_t>> changes = {
      {32U, 0xfffffff0U}, {table + 56U, 0xfffffffeU}, {table + 60U, 0xffffffffU},
      {table + 52U, 0xffffffffU}, {table + 40U, 0xffffffffU}};
  for (const auto& [offset, value] : changes) {
    SCOPED_TRACE(offset);
    auto bytes = valid;
    CodeImageFixture::put32(bytes, offset, value);
    CodeImageProvider provider;
    EXPECT_THROW(provider.load(file.write(bytes), CodeImageFormat::Elf), std::runtime_error);
  }
  auto truncated = valid;
  truncated.pop_back();
  CodeImageProvider provider;
  EXPECT_THROW(provider.load(file.write(truncated), CodeImageFormat::Elf), std::runtime_error);

  auto extendedOverflow = valid;
  CodeImageFixture::put16(extendedOverflow, 48U, 0U);
  CodeImageFixture::put32(extendedOverflow, table + 20U, 0xffffffffU);
  EXPECT_THROW(provider.load(file.write(extendedOverflow), CodeImageFormat::Elf), std::runtime_error);
}

TEST(CtraceUnitTests, testCodeImageElfValidatesProgramHeadersWithoutUsingLoadAddresses)
{
  CodeImageFixture file;
  const auto valid = CodeImageFixture::elf({{".text", 0x20000000U, {0xfeU, 0xe7U}}}, true);
  const std::vector<std::pair<std::size_t, std::uint32_t>> changes = {
      {52U, 2U}, {52U, 3U}, {56U, 0xffffffffU}, {72U, 1U}, {80U, 3U}, {28U, 0xfffffff0U}, {28U, 0U}};
  for (const auto& [offset, value] : changes) {
    SCOPED_TRACE(offset);
    SCOPED_TRACE(value);
    auto bytes = valid;
    CodeImageFixture::put32(bytes, offset, value);
    CodeImageProvider provider;
    EXPECT_THROW(provider.load(file.write(bytes), CodeImageFormat::Elf), std::runtime_error);
  }
  auto badEntrySize = valid;
  CodeImageFixture::put16(badEntrySize, 42U, 31U);
  CodeImageProvider provider;
  EXPECT_THROW(provider.load(file.write(badEntrySize), CodeImageFormat::Elf), std::runtime_error);

  auto badAlignment = valid;
  CodeImageFixture::put32(badAlignment, 80U, 2U);
  CodeImageFixture::put32(badAlignment, 60U, 0x20000001U);
  EXPECT_THROW(provider.load(file.write(badAlignment), CodeImageFormat::Elf), std::runtime_error);
  CodeImageFixture::put32(badAlignment, 60U, 0x20000000U);
  provider.load(file.write(badAlignment), CodeImageFormat::Elf); // Congruent file/virtual-address alignment is valid.
  EXPECT_EQ(CodeImageFixture::read(provider, 0x20000000U, 4U), (CodeImageFixture::Bytes{0xfeU, 0xe7U}));
}

TEST(CtraceUnitTests, testCodeImageElfIgnoresUnusedProgramHeadersIncludingTheirFields)
{
  CodeImageFixture file;
  auto bytes = CodeImageFixture::elf({{".text", 0x1000U, {0x70U, 0x47U}}}, true);
  CodeImageFixture::put32(bytes, 52U, 0U); // PT_NULL; all remaining segment fields are undefined.
  CodeImageFixture::put32(bytes, 56U, 0xffffffffU);
  CodeImageFixture::put32(bytes, 68U, 0xffffffffU);
  CodeImageFixture::put32(bytes, 72U, 0U);
  CodeImageFixture::put32(bytes, 80U, 3U);
  CodeImageProvider provider;
  provider.load(file.write(bytes), CodeImageFormat::Elf);
  EXPECT_EQ(CodeImageFixture::read(provider, 0x1000U, 4U), (CodeImageFixture::Bytes{0x70U, 0x47U}));
}

TEST(CtraceUnitTests, testCodeImageElfAndHexProvideEquivalentInstructionBytes)
{
  CodeImageFixture file;
  const CodeImageFixture::Bytes instruction{0xffU, 0xf7U, 0xfeU, 0xbfU};
  CodeImageProvider elf;
  elf.load(file.write(CodeImageFixture::elf({{"code", 0x1000U, instruction}})), CodeImageFormat::Elf);
  CodeImageProvider hex;
  hex.load(file.write(CodeImageFixture::hex(0x1000U, instruction)), CodeImageFormat::IntelHex);
  for (std::uint64_t address = 0xfffU; address <= 0x1004U; ++address) {
    SCOPED_TRACE(address);
    EXPECT_EQ(CodeImageFixture::read(elf, address, 8U), CodeImageFixture::read(hex, address, 8U));
  }
}

TEST(CtraceUnitTests, testCodeImageSnapshotsRemainOwnedAndProcessorLocal)
{
  CodeImageFixture file;
  const auto firstPath = file.write(CodeImageFixture::hex(0x1000U, {1U, 2U}));
  CodeImageProvider first;
  first.load(firstPath, CodeImageFormat::IntelHex);
  std::ofstream(firstPath, std::ios::binary | std::ios::trunc) << "replaced after import";
  CodeImageProvider second;
  second.load(file.write(CodeImageFixture::hex(0x1000U, {3U, 4U})), CodeImageFormat::IntelHex);
  EXPECT_EQ(CodeImageFixture::read(first, 0x1000U, 4U), (CodeImageFixture::Bytes{1U, 2U}));
  EXPECT_EQ(CodeImageFixture::read(second, 0x1000U, 4U), (CodeImageFixture::Bytes{3U, 4U}));
}

TEST(CtraceUnitTests, testCodeImageRejectsMissingFilesAndWrongExplicitFormats)
{
  CodeImageFixture file;
  const auto path = file.write(CodeImageFixture::hex(0x1000U, {1U, 2U}));
  CodeImageProvider provider;
  EXPECT_THROW(provider.load(path.string() + ".missing", CodeImageFormat::IntelHex), std::runtime_error);
  EXPECT_THROW(provider.load(path, CodeImageFormat::Elf), std::runtime_error);
  EXPECT_THROW(provider.load(path, static_cast<CodeImageFormat>(99)), std::runtime_error);
  EXPECT_THROW(provider.load(file.write(CodeImageFixture::elf({{".text", 0x1000U, {1U, 2U}}})),
                             CodeImageFormat::IntelHex), std::runtime_error);
  EXPECT_TRUE(provider.empty());
}
