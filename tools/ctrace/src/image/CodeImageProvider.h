/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#ifndef CTRACE_CODEIMAGEPROVIDER_H
#define CTRACE_CODEIMAGEPROVIDER_H

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <istream>
#include <memory>
#include <optional>
#include <vector>

/** @brief Explicitly selects one supported code-image file format. */
enum class CodeImageFormat { Elf, IntelHex };

/** @brief Owns immutable instruction bytes at one processor's execution addresses. */
class CodeImageProvider {
public:
  /** @brief One contiguous, owned range; the exclusive end may be 0x100000000. */
  struct Region {
    std::uint64_t address = 0U;
    std::vector<std::uint8_t> bytes;
  };

  /** @brief Supplies one owned, seekable binary input stream for each load operation. */
  using StreamFactory = std::function<std::unique_ptr<std::istream>(const std::filesystem::path&)>;

  /** @brief Uses normal file streams unless an input factory is supplied for controlled I/O. */
  explicit CodeImageProvider(StreamFactory streamFactory = {});

  /** @brief Adds a file atomically, optionally checking its complete original bytes first.
   *
   * Identical overlapping bytes are accepted. Conflicting overlaps and invalid
   * files throw without changing previously loaded regions. Format selection and
   * processor ownership are the caller's responsibility.
   */
  void load(const std::filesystem::path& path, CodeImageFormat format,
            std::optional<std::uint32_t> expectedCrc32 = std::nullopt);

  /** @brief Copies available contiguous bytes, stopping at the first unmapped address.
   *
   * Returns the actual count, including zero for an unmapped address. No bytes
   * after that count are written. A null destination is valid only for size zero.
   */
  std::size_t read(std::uint64_t address, std::uint8_t* destination, std::size_t size) const;

  /** @brief Reports whether the provider contains any mapped bytes. */
  bool empty() const noexcept;

  /** @brief Returns sorted, disjoint regions with adjoining ranges already merged. */
  const std::vector<Region>& regions() const noexcept;

  /** @brief Calculates zlib-compatible CRC32 over the supplied original file bytes. */
  static std::uint32_t crc32(const std::vector<std::uint8_t>& bytes) noexcept;

private:
  class Reader;

  static std::unique_ptr<std::istream> openFile(const std::filesystem::path& path);
  std::vector<std::uint8_t> readFile(const std::filesystem::path& path) const;
  static std::vector<Region> mergeRegions(std::vector<Region> regions, const std::filesystem::path& path);

  StreamFactory m_streamFactory;
  std::vector<Region> m_regions;
};

#endif // CTRACE_CODEIMAGEPROVIDER_H
