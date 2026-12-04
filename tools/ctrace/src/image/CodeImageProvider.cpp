/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "CodeImageProvider.h"
#include "Messages.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

/** @brief Parses the supported static ELF32/Intel HEX subset from one owned file snapshot. */
class CodeImageProvider::Reader final {
public:
  Reader(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes)
    : m_path(path), m_bytes(bytes)
  {
  }

  std::vector<CodeImageProvider::Region> read(CodeImageFormat format) const
  {
    switch (format) {
    case CodeImageFormat::Elf:
      return readElf();
    case CodeImageFormat::IntelHex:
      return readHex();
    }
    fail(MessageId::CodeImageFormatUnsupported);
  }

private:
  struct ElfSection {
    std::uint32_t name;
    std::uint32_t type;
    std::uint32_t flags;
    std::uint32_t address;
    std::uint32_t offset;
    std::uint32_t size;
    std::uint32_t link;
    std::uint32_t info;
    std::uint32_t alignment;
    std::uint32_t entrySize;
  };

  static constexpr std::uint64_t AddressLimit = 0x100000000ULL;
  static constexpr std::uint32_t ElfHeaderSize = 52U;
  static constexpr std::uint32_t ElfSectionSize = 40U;
  static constexpr std::uint32_t ElfProgramSize = 32U;

  [[noreturn]] void fail(MessageId id, std::initializer_list<MessageArgument> arguments = {}) const
  {
    throw std::runtime_error(formatMessage(MessageId::CodeImageInvalid, MessageStyle::Detailed,
        {m_path.string(), formatMessage(id, MessageStyle::Detailed, arguments)}));
  }

  void requireFileRange(std::uint64_t offset, std::uint64_t size, MessageId failure) const
  {
    if (offset > m_bytes.size() || size > m_bytes.size() - offset) {
      fail(failure);
    }
  }

  void requireAddressRange(std::uint64_t address, std::uint64_t size) const
  {
    if (address >= AddressLimit || size > AddressLimit - address) {
      fail(MessageId::CodeImageAddressBounds);
    }
  }

  std::uint16_t halfword(std::uint64_t offset) const
  {
    requireFileRange(offset, 2U, MessageId::CodeImageElfFieldBounds);
    const auto index = static_cast<std::size_t>(offset);
    return static_cast<std::uint16_t>(m_bytes[index]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(m_bytes[index + 1U]) << 8U);
  }

  std::uint32_t word(std::uint64_t offset) const
  {
    requireFileRange(offset, 4U, MessageId::CodeImageElfFieldBounds);
    const auto index = static_cast<std::size_t>(offset);
    return static_cast<std::uint32_t>(m_bytes[index]) |
           (static_cast<std::uint32_t>(m_bytes[index + 1U]) << 8U) |
           (static_cast<std::uint32_t>(m_bytes[index + 2U]) << 16U) |
           (static_cast<std::uint32_t>(m_bytes[index + 3U]) << 24U);
  }

  ElfSection section(std::uint64_t offset) const
  {
    requireFileRange(offset, ElfSectionSize, MessageId::CodeImageElfSectionHeaderBounds);
    return {word(offset), word(offset + 4U), word(offset + 8U), word(offset + 12U), word(offset + 16U),
            word(offset + 20U), word(offset + 24U), word(offset + 28U), word(offset + 32U), word(offset + 36U)};
  }

  static bool validAlignment(std::uint32_t alignment)
  {
    return alignment == 0U || (alignment & (alignment - 1U)) == 0U;
  }

  void validateProgramHeaders(const ElfSection& initialSection) const
  {
    const auto offset = word(28U);
    const auto countField = halfword(44U);
    const std::uint64_t count = countField == 0xffffU ? initialSection.info : countField;
    if (count == 0U) {
      return;
    }
    if (offset < ElfHeaderSize || halfword(42U) != ElfProgramSize) {
      fail(MessageId::CodeImageElfProgramTableInvalid);
    }
    requireFileRange(offset, count * ElfProgramSize, MessageId::CodeImageElfProgramTableBounds);
    for (std::uint64_t index = 0U; index < count; ++index) {
      const auto entry = offset + index * ElfProgramSize;
      const auto type = word(entry);
      if (type == 0U) {
        continue;
      }
      if (type == 2U || type == 3U) { // PT_DYNAMIC / PT_INTERP
        fail(MessageId::CodeImageElfDynamicExecutable);
      }
      const auto fileOffset = word(entry + 4U);
      const auto address = word(entry + 8U);
      const auto fileSize = word(entry + 16U);
      const auto memorySize = word(entry + 20U);
      const auto alignment = word(entry + 28U);
      requireFileRange(fileOffset, fileSize, MessageId::CodeImageElfSegmentBounds);
      if (type == 1U) { // PT_LOAD; physical/load addresses never select code addresses.
        if (fileSize > memorySize || !validAlignment(alignment) ||
            (alignment > 1U && address % alignment != fileOffset % alignment)) {
          fail(MessageId::CodeImageElfLoadSegmentInvalid);
        }
        requireAddressRange(address, memorySize);
      }
    }
  }

  void validateSection(const ElfSection& entry) const
  {
    if (entry.type == 0U) { // SHT_NULL has no data; other fields may describe extended counts.
      return;
    }
    if ((entry.flags & 0x800U) != 0U) { // SHF_COMPRESSED
      fail(MessageId::CodeImageElfCompressedSection);
    }
    if ((entry.type == 4U || entry.type == 9U || entry.type == 19U) && entry.size != 0U) {
      fail(MessageId::CodeImageElfRelocationSection);
    }
    if (entry.type == 6U) { // SHT_DYNAMIC
      fail(MessageId::CodeImageElfDynamicSection);
    }
    if (!validAlignment(entry.alignment) ||
        (entry.alignment > 1U && entry.address % entry.alignment != 0U) ||
        (entry.entrySize != 0U && entry.size % entry.entrySize != 0U)) {
      fail(MessageId::CodeImageElfSectionLayoutInvalid);
    }
    if (entry.type != 8U) { // SHT_NOBITS occupies no file bytes.
      requireFileRange(entry.offset, entry.size, MessageId::CodeImageElfSectionDataBounds);
    }
    if ((entry.flags & 0x2U) != 0U) { // SHF_ALLOC
      requireAddressRange(entry.address, entry.size);
    }
  }

  void validateSectionNames(const std::vector<ElfSection>& sections, std::uint32_t stringTableIndex) const
  {
    if (stringTableIndex >= sections.size()) {
      fail(MessageId::CodeImageElfNameTableIndexInvalid);
    }
    if (stringTableIndex == 0U) {
      if (std::any_of(sections.begin(), sections.end(), [](const ElfSection& entry) { return entry.name != 0U; })) {
        fail(MessageId::CodeImageElfNameTableMissing);
      }
      return;
    }
    const auto& strings = sections[stringTableIndex];
    if (strings.type != 3U || strings.size == 0U) { // SHT_STRTAB
      fail(MessageId::CodeImageElfNameTableInvalid);
    }
    const auto begin = m_bytes.begin() + static_cast<std::ptrdiff_t>(strings.offset);
    const auto end = begin + static_cast<std::ptrdiff_t>(strings.size);
    if (*begin != 0U || *(end - 1) != 0U) {
      fail(MessageId::CodeImageElfNameTableUnterminated);
    }
    for (const auto& entry : sections) {
      if (entry.name >= strings.size ||
          std::find(begin + static_cast<std::ptrdiff_t>(entry.name), end, 0U) == end) {
        fail(MessageId::CodeImageElfNameInvalid);
      }
    }
  }

  std::vector<CodeImageProvider::Region> readElf() const
  {
    requireFileRange(0U, ElfHeaderSize, MessageId::CodeImageElfHeaderBounds);
    if (m_bytes[0] != 0x7fU || m_bytes[1] != 'E' || m_bytes[2] != 'L' || m_bytes[3] != 'F') {
      fail(MessageId::CodeImageElfSignatureInvalid);
    }
    if (m_bytes[4] != 1U || m_bytes[5] != 1U || m_bytes[6] != 1U || word(20U) != 1U) {
      fail(MessageId::CodeImageElfClassUnsupported);
    }
    if (halfword(16U) != 2U || halfword(18U) != 40U) { // ET_EXEC / EM_ARM
      fail(MessageId::CodeImageElfTypeUnsupported);
    }
    if (halfword(40U) != ElfHeaderSize || halfword(46U) != ElfSectionSize) {
      fail(MessageId::CodeImageElfHeaderSizeInvalid);
    }
    const auto sectionOffset = word(32U);
    if (sectionOffset < ElfHeaderSize) {
      fail(MessageId::CodeImageElfSectionTableMissing);
    }
    const auto initialSection = section(sectionOffset);
    if (initialSection.type != 0U) {
      fail(MessageId::CodeImageElfInitialSectionInvalid);
    }
    const auto countField = halfword(48U);
    const std::uint64_t count = countField == 0U ? initialSection.size : countField;
    if (count == 0U) {
      fail(MessageId::CodeImageElfSectionTableMissing);
    }
    requireFileRange(sectionOffset, count * ElfSectionSize, MessageId::CodeImageElfSectionTableBounds);
    validateProgramHeaders(initialSection);

    std::vector<ElfSection> sections;
    sections.reserve(static_cast<std::size_t>(count));
    for (std::uint64_t index = 0U; index < count; ++index) {
      const auto entry = section(sectionOffset + index * ElfSectionSize);
      validateSection(entry);
      sections.push_back(entry);
    }
    const auto nameIndexField = halfword(50U);
    validateSectionNames(sections, nameIndexField == 0xffffU ? initialSection.link : nameIndexField);

    std::vector<CodeImageProvider::Region> regions;
    for (const auto& entry : sections) {
      if (entry.type == 1U && (entry.flags & 0x6U) == 0x6U && entry.size != 0U) {
        const auto begin = m_bytes.begin() + static_cast<std::ptrdiff_t>(entry.offset);
        regions.push_back({entry.address, {begin, begin + static_cast<std::ptrdiff_t>(entry.size)}});
      }
    }
    return regions;
  }

  std::uint8_t hexDigit(char character, std::size_t lineNumber) const
  {
    if (character >= '0' && character <= '9') {
      return static_cast<std::uint8_t>(character - '0');
    }
    if (character >= 'a' && character <= 'f') {
      return static_cast<std::uint8_t>(character - 'a' + 10);
    }
    if (character >= 'A' && character <= 'F') {
      return static_cast<std::uint8_t>(character - 'A' + 10);
    }
    fail(MessageId::CodeImageHexDigitInvalid, {lineNumber});
  }

  std::vector<std::uint8_t> hexRecord(std::string_view line, std::size_t lineNumber) const
  {
    if (line.size() < 11U || line.front() != ':' || (line.size() % 2U) == 0U) {
      fail(MessageId::CodeImageHexSyntaxInvalid, {lineNumber});
    }
    const auto count = static_cast<std::size_t>((hexDigit(line[1], lineNumber) << 4U) | hexDigit(line[2], lineNumber));
    if (line.size() != 11U + 2U * count) {
      fail(MessageId::CodeImageHexCountInvalid, {lineNumber});
    }
    std::vector<std::uint8_t> record;
    record.reserve(count + 5U);
    std::uint32_t checksum = 0U;
    for (std::size_t offset = 1U; offset < line.size(); offset += 2U) {
      const auto byte = static_cast<std::uint8_t>((hexDigit(line[offset], lineNumber) << 4U) |
                                                hexDigit(line[offset + 1U], lineNumber));
      checksum += byte;
      record.push_back(byte);
    }
    if ((checksum & 0xffU) != 0U) {
      fail(MessageId::CodeImageHexChecksumMismatch, {lineNumber});
    }
    return record;
  }

  std::vector<CodeImageProvider::Region> readHex() const
  {
    std::vector<CodeImageProvider::Region> regions;
    std::uint64_t baseAddress = 0U;
    bool ended = false;
    std::size_t offset = 0U;
    std::size_t lineNumber = 0U;
    while (offset < m_bytes.size()) {
      const auto start = offset;
      while (offset < m_bytes.size() && m_bytes[offset] != '\n' && m_bytes[offset] != '\r') {
        ++offset;
      }
      const auto length = offset - start;
      if (offset < m_bytes.size() && m_bytes[offset++] == '\r' &&
          offset < m_bytes.size() && m_bytes[offset] == '\n') {
        ++offset;
      }
      ++lineNumber;
      if (length == 0U) {
        continue;
      }
      if (ended) {
        fail(MessageId::CodeImageHexAfterEnd, {lineNumber});
      }
      const std::string_view line(reinterpret_cast<const char*>(m_bytes.data() + start), length);
      const auto record = hexRecord(line, lineNumber);
      const auto count = record[0];
      const auto address = (static_cast<std::uint32_t>(record[1]) << 8U) | record[2];
      const auto type = record[3];
      if (type == 0U) {
        const auto executionAddress = baseAddress + address;
        requireAddressRange(executionAddress, count);
        if (count != 0U) {
          regions.push_back({executionAddress, {record.begin() + 4, record.end() - 1}});
        }
        continue;
      }
      if (address != 0U) {
        fail(MessageId::CodeImageHexAddressInvalid, {lineNumber});
      }
      switch (type) {
      case 1U:
        if (count != 0U) {
          fail(MessageId::CodeImageHexEndLengthInvalid, {lineNumber});
        }
        ended = true;
        break;
      case 2U:
      case 4U:
        if (count != 2U) {
          fail(MessageId::CodeImageHexExtendedLengthInvalid, {lineNumber});
        }
        baseAddress = (static_cast<std::uint64_t>(record[4]) << 8U) | record[5];
        baseAddress <<= type == 2U ? 4U : 16U;
        break;
      case 3U:
      case 5U:
        if (count != 4U) {
          fail(MessageId::CodeImageHexStartLengthInvalid, {lineNumber});
        }
        break; // Entry points never change the memory mapping or the trace's starting PC.
      default:
        fail(MessageId::CodeImageHexTypeUnsupported, {lineNumber});
      }
    }
    if (!ended) {
      fail(MessageId::CodeImageHexEndMissing);
    }
    return regions;
  }

  const std::filesystem::path& m_path;
  const std::vector<std::uint8_t>& m_bytes;
};

CodeImageProvider::CodeImageProvider(StreamFactory streamFactory)
  : m_streamFactory(streamFactory ? std::move(streamFactory) : openFile)
{
}

std::unique_ptr<std::istream> CodeImageProvider::openFile(const std::filesystem::path& path)
{
  return std::make_unique<std::ifstream>(path, std::ios::binary);
}

std::vector<std::uint8_t> CodeImageProvider::readFile(const std::filesystem::path& path) const
{
  auto input = m_streamFactory(path);
  if (!input || !*input) {
    throw std::runtime_error(formatMessage(MessageId::CodeImageOpen, MessageStyle::Detailed, {path.string()}));
  }
  auto& stream = *input;
  stream.seekg(0, std::ios::end);
  const auto end = stream.tellg();
  if (end < std::streampos(0) ||
      static_cast<std::uintmax_t>(end) > static_cast<std::uintmax_t>(std::numeric_limits<std::streamsize>::max()) ||
      static_cast<std::uintmax_t>(end) > std::vector<std::uint8_t>().max_size()) {
    throw std::runtime_error(formatMessage(MessageId::CodeImageSize, MessageStyle::Detailed, {path.string()}));
  }
  std::vector<std::uint8_t> bytes(static_cast<std::size_t>(end));
  stream.seekg(0, std::ios::beg);
  if (!bytes.empty()) {
    stream.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  }
  if (!stream || stream.gcount() != static_cast<std::streamsize>(bytes.size())) {
    throw std::runtime_error(formatMessage(MessageId::CodeImageRead, MessageStyle::Detailed, {path.string()}));
  }
  // Check through the same handle: parsing and verification always use exactly this snapshot.
  char extra = 0;
  if (stream.get(extra) || !stream.eof()) {
    throw std::runtime_error(formatMessage(MessageId::CodeImageSizeChanged, MessageStyle::Detailed, {path.string()}));
  }
  return bytes;
}

std::vector<CodeImageProvider::Region> CodeImageProvider::mergeRegions(std::vector<Region> regions,
                                                                    const std::filesystem::path& path)
{
  std::sort(regions.begin(), regions.end(), [](const Region& left, const Region& right) {
    return left.address < right.address;
  });
  std::vector<Region> merged;
  for (auto& region : regions) {
    if (merged.empty() || merged.back().address + merged.back().bytes.size() < region.address) {
      merged.push_back(std::move(region));
      continue;
    }
    auto& previous = merged.back();
    const auto offset = static_cast<std::size_t>(region.address - previous.address);
    const auto overlap = std::min(previous.bytes.size() - offset, region.bytes.size());
    if (!std::equal(region.bytes.begin(), region.bytes.begin() + static_cast<std::ptrdiff_t>(overlap),
                    previous.bytes.begin() + static_cast<std::ptrdiff_t>(offset))) {
      std::ostringstream address;
      address << "0x" << std::hex << region.address;
      throw std::runtime_error(formatMessage(MessageId::CodeImageOverlap, MessageStyle::Detailed,
          {address.str(), path.string()}));
    }
    previous.bytes.insert(previous.bytes.end(), region.bytes.begin() + static_cast<std::ptrdiff_t>(overlap),
                          region.bytes.end());
  }
  return merged;
}

void CodeImageProvider::load(const std::filesystem::path& path, CodeImageFormat format,
                             std::optional<std::uint32_t> expectedCrc32)
{
  const auto bytes = readFile(path);
  if (expectedCrc32.has_value() && crc32(bytes) != *expectedCrc32) {
    throw std::runtime_error(formatMessage(MessageId::CodeImageCrcMismatch, MessageStyle::Detailed, {path.string()}));
  }
  auto additions = Reader(path, bytes).read(format);
  auto candidates = m_regions;
  candidates.insert(candidates.end(), std::make_move_iterator(additions.begin()), std::make_move_iterator(additions.end()));
  auto merged = mergeRegions(std::move(candidates), path);
  m_regions.swap(merged);
}

std::size_t CodeImageProvider::read(std::uint64_t address, std::uint8_t* destination, std::size_t size) const
{
  if (size == 0U) {
    return 0U;
  }
  if (destination == nullptr) {
    throw std::invalid_argument(formatMessage(MessageId::CodeImageNullDestination));
  }
  auto region = std::upper_bound(m_regions.begin(), m_regions.end(), address,
                                 [](std::uint64_t value, const Region& entry) { return value < entry.address; });
  if (region == m_regions.begin()) {
    return 0U;
  }
  --region;
  const auto offset = address - region->address;
  if (offset >= region->bytes.size()) {
    return 0U;
  }
  const auto count = std::min(size, region->bytes.size() - static_cast<std::size_t>(offset));
  std::copy_n(region->bytes.data() + static_cast<std::size_t>(offset), count, destination);
  return count;
}

bool CodeImageProvider::empty() const noexcept
{
  return m_regions.empty();
}

const std::vector<CodeImageProvider::Region>& CodeImageProvider::regions() const noexcept
{
  return m_regions;
}

std::uint32_t CodeImageProvider::crc32(const std::vector<std::uint8_t>& bytes) noexcept
{
  std::uint32_t crc = 0xffffffffU;
  for (const auto byte : bytes) {
    crc ^= byte;
    for (unsigned bit = 0U; bit < 8U; ++bit) {
      crc = (crc >> 1U) ^ ((crc & 1U) != 0U ? 0xedb88320U : 0U);
    }
  }
  return crc ^ 0xffffffffU;
}
