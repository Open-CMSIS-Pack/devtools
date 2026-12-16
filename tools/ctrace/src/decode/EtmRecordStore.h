/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#ifndef CTRACE_SRC_DECODE_ETMRECORDSTORE_H
#define CTRACE_SRC_DECODE_ETMRECORDSTORE_H

#include "EtmTraceEvent.h"
#include "opencsd/trc_gen_elem_types.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

/** @brief Owns a packet or a confirmed generic element at its protocol origin. */
struct EtmRecord {
  std::uint64_t origin = 0U;
  std::uint8_t synchronization = 0U;
  // On the first usable packet after recovery, records the start of the lost interval.
  std::optional<std::uint64_t> recoveryStart;
  EtmTraceEvent output;
  // Operational diagnostics share source order with generic output during replay.
  std::optional<bool> diagnosticError;
  // The extension is copied to output.fields before storing; this pointer is always null.
  std::optional<ocsd_generic_trace_elem> element;
};

/** @brief Bounds retained ETM records and replays only completely written records. */
class EtmRecordStore final {
public:
  /** @brief Abstracts an owned, automatically removed temporary spool for fault testing. */
  class Stream {
  public:
    virtual ~Stream() = default;
    virtual bool write(const void* bytes, std::size_t size) = 0;
    virtual bool flush() = 0;
    virtual bool rewind() = 0;
    virtual bool read(void* bytes, std::size_t size) = 0;
    virtual bool close() = 0;
  };
  using StreamFactory = std::function<std::unique_ptr<Stream>()>;

  explicit EtmRecordStore(std::size_t memoryLimit = 256U * 1024U, StreamFactory factory = {});
  ~EtmRecordStore();
  EtmRecordStore(const EtmRecordStore&) = delete;
  EtmRecordStore& operator=(const EtmRecordStore&) = delete;

  /** @brief Appends one confirmed record; a failing append never extends the replayable prefix. */
  void append(const EtmRecord& record);
  /** @brief Starts one ordered replay, including after an append failure. */
  void rewind();
  /** @brief Returns the next complete record, stopping permanently after a read failure. */
  std::optional<EtmRecord> next();
  /** @brief Closes and removes a spool, reporting a close failure. */
  void close();

private:
  class FileStream;
  class Codec;
  static std::unique_ptr<Stream> createStream();
  void spill();
  void writeRecord(const std::vector<std::uint8_t>& bytes);

  std::size_t m_memoryLimit;
  StreamFactory m_factory;
  std::vector<std::vector<std::uint8_t>> m_memory;
  std::size_t m_memoryBytes = 0U;
  std::unique_ptr<Stream> m_stream;
  std::uint64_t m_records = 0U;
  std::uint64_t m_read = 0U;
  bool m_reading = false;
  bool m_failed = false;
  bool m_readFailed = false;
  bool m_closed = false;
};

#endif // CTRACE_SRC_DECODE_ETMRECORDSTORE_H
