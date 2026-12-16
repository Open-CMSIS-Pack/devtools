/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "EtmRecordStore.h"

#include "DiagnosticMessages.h"

#include <cstdio>
#include <cstring>
#include <exception>
#include <limits>
#include <stdexcept>
#include <type_traits>
#include <utility>

/** @brief Uses a C temporary file whose directory entry is owned by the runtime. */
class EtmRecordStore::FileStream final : public EtmRecordStore::Stream {
public:
  FileStream() : m_file(std::tmpfile())
  {
    if (m_file == nullptr) {
      throw std::runtime_error(formatMessage(MessageId::EtmSpoolCreate));
    }
  }
  ~FileStream() override
  {
    if (m_file != nullptr) {
      static_cast<void>(std::fclose(m_file));
    }
  }
  bool write(const void* bytes, std::size_t size) override
  {
    return size == 0U || std::fwrite(bytes, 1U, size, m_file) == size;
  }
  bool flush() override { return std::fflush(m_file) == 0; }
  bool rewind() override
  {
    std::clearerr(m_file);
    return std::fseek(m_file, 0L, SEEK_SET) == 0;
  }
  bool read(void* bytes, std::size_t size) override
  {
    return size == 0U || std::fread(bytes, 1U, size, m_file) == size;
  }
  bool close() override
  {
    auto* file = std::exchange(m_file, nullptr);
    return file == nullptr || std::fclose(file) == 0;
  }

private:
  std::FILE* m_file;
};

/** @brief Encodes an internal same-process spool; it is never an interchange file. */
class EtmRecordStore::Codec final {
public:
  static constexpr std::uint64_t kMaximumRecordBytes = 64U * 1024U * 1024U;

  static std::vector<std::uint8_t> encode(const EtmRecord& record)
  {
    Codec codec;
    codec.put(record.origin);
    codec.put(record.synchronization);
    codec.putOptional(record.recoveryStart);
    codec.put(static_cast<std::uint8_t>(record.output.core));
    codec.putOptional(record.diagnosticError);
    codec.putString(record.output.packet);
    codec.putOptional(record.output.index);
    codec.putOptional(record.output.timestampCycles);
    codec.put(static_cast<std::uint8_t>(record.output.trigger));
    codec.putOptional(record.output.exception);
    codec.putOptional(record.output.value);
    codec.putOptional(record.output.pc);
    codec.putOptional(record.output.address);
    codec.put(record.output.opcodeBytes);
    codec.putOptional(record.output.opcode);
    codec.putOptional(record.output.packetSize);
    codec.put(static_cast<std::uint64_t>(record.output.packetBytes.size()));
    codec.putBytes(record.output.packetBytes.data(), record.output.packetBytes.size());
    codec.put(static_cast<std::uint64_t>(record.output.fields.size()));
    for (const auto& field : record.output.fields) {
      codec.putString(field.first);
      codec.putString(field.second);
    }
    codec.put(static_cast<std::uint8_t>(record.element.has_value()));
    if (record.element.has_value()) {
      auto element = *record.element;
      element.ptr_extended_data = nullptr;
      element.extended_data = 0U;
      codec.put(element);
    }
    return std::move(codec.m_bytes);
  }

  static EtmRecord decode(std::vector<std::uint8_t> bytes)
  {
    Codec codec;
    codec.m_bytes = std::move(bytes);
    EtmRecord record;
    record.origin = codec.get<std::uint64_t>();
    record.synchronization = codec.get<std::uint8_t>();
    record.recoveryStart = codec.getOptional<std::uint64_t>();
    const auto core = codec.get<std::uint8_t>();
    if (core > static_cast<std::uint8_t>(EtmCore::CortexM7)) {
      throw std::runtime_error(formatMessage(MessageId::EtmSpoolInvalidCore));
    }
    record.output.core = static_cast<EtmCore>(core);
    record.diagnosticError = codec.getOptional<bool>();
    record.output.packet = codec.getString();
    record.output.index = codec.getOptional<std::uint32_t>();
    record.output.timestampCycles = codec.getOptional<std::uint32_t>();
    record.output.trigger = codec.getFlag();
    record.output.exception = codec.getOptional<std::uint32_t>();
    record.output.value = codec.getOptional<std::uint64_t>();
    record.output.pc = codec.getOptional<std::uint64_t>();
    record.output.address = codec.getOptional<std::uint64_t>();
    record.output.opcodeBytes = codec.get<std::uint8_t>();
    record.output.opcode = codec.getOptional<std::uint32_t>();
    record.output.packetSize = codec.getOptional<std::uint64_t>();
    const auto byteCount = codec.getCount();
    record.output.packetBytes.resize(byteCount);
    codec.getBytes(record.output.packetBytes.data(), byteCount);
    const auto fields = codec.getCount();
    for (std::size_t i = 0U; i < fields; ++i) {
      auto key = codec.getString();
      auto value = codec.getString();
      record.output.fields.emplace_back(std::move(key), std::move(value));
    }
    if (codec.getFlag()) {
      record.element = codec.get<ocsd_generic_trace_elem>();
      record.element->ptr_extended_data = nullptr;
      record.element->extended_data = 0U;
    }
    if (codec.m_position != codec.m_bytes.size()) {
      throw std::runtime_error(formatMessage(MessageId::EtmSpoolInvalidRecordLength));
    }
    return record;
  }

private:
  template <typename Value> void put(const Value& value)
  {
    static_assert(std::is_trivially_copyable<Value>::value, "Spool values must be plain data");
    putBytes(&value, sizeof(value));
  }
  void putBytes(const void* bytes, std::size_t size)
  {
    if (size > kMaximumRecordBytes - m_bytes.size()) {
      throw std::runtime_error(formatMessage(MessageId::EtmSpoolRecordLimit));
    }
    if (size != 0U) {
      const auto* first = static_cast<const std::uint8_t*>(bytes);
      m_bytes.insert(m_bytes.end(), first, first + size);
    }
  }
  void putString(const std::string& value)
  {
    put(static_cast<std::uint64_t>(value.size()));
    putBytes(value.data(), value.size());
  }
  template <typename Value> void putOptional(const std::optional<Value>& value)
  {
    put(static_cast<std::uint8_t>(value.has_value()));
    if (value.has_value()) {
      put(*value);
    }
  }
  template <typename Value> Value get()
  {
    Value value{};
    getBytes(&value, sizeof(value));
    return value;
  }
  void getBytes(void* destination, std::size_t size)
  {
    if (size > m_bytes.size() - m_position) {
      throw std::runtime_error(formatMessage(MessageId::EtmSpoolTruncatedRecord));
    }
    if (size != 0U) {
      std::memcpy(destination, m_bytes.data() + m_position, size);
      m_position += size;
    }
  }
  std::size_t getCount()
  {
    const auto count = get<std::uint64_t>();
    if (count > m_bytes.size() - m_position) {
      throw std::runtime_error(formatMessage(MessageId::EtmSpoolInvalidFieldLength));
    }
    return static_cast<std::size_t>(count);
  }
  std::string getString()
  {
    const auto size = getCount();
    std::string value(size, '\0');
    getBytes(value.data(), size);
    return value;
  }
  template <typename Value> std::optional<Value> getOptional()
  {
    if (!getFlag()) {
      return std::nullopt;
    }
    if constexpr (std::is_same<Value, bool>::value) {
      return getFlag();
    } else {
      return get<Value>();
    }
  }
  bool getFlag()
  {
    const auto value = get<std::uint8_t>();
    if (value > 1U) {
      throw std::runtime_error(formatMessage(MessageId::EtmSpoolInvalidFlag));
    }
    return value != 0U;
  }
  std::vector<std::uint8_t> m_bytes;
  std::size_t m_position = 0U;
};

EtmRecordStore::EtmRecordStore(std::size_t memoryLimit, StreamFactory factory)
  : m_memoryLimit(memoryLimit), m_factory(factory ? std::move(factory) : createStream)
{
}

EtmRecordStore::~EtmRecordStore() = default;

std::unique_ptr<EtmRecordStore::Stream> EtmRecordStore::createStream()
{
  return std::make_unique<FileStream>();
}

void EtmRecordStore::writeRecord(const std::vector<std::uint8_t>& bytes)
{
  const auto size = static_cast<std::uint64_t>(bytes.size());
  if (!m_stream->write(&size, sizeof(size)) || !m_stream->write(bytes.data(), bytes.size()) || !m_stream->flush()) {
    throw std::runtime_error(formatMessage(MessageId::EtmSpoolWrite));
  }
}

void EtmRecordStore::spill()
{
  m_stream = m_factory();
  if (!m_stream) {
    throw std::runtime_error(formatMessage(MessageId::EtmSpoolCreate));
  }
  try {
    for (const auto& record : m_memory) {
      writeRecord(record);
    }
  } catch (...) {
    const auto primary = std::current_exception();
    // Drop the failed spool before cleanup so the still-owned memory prefix
    // remains authoritative even if close itself throws.
    auto stream = std::move(m_stream);
    bool closed = false;
    try {
      closed = stream->close();
    } catch (...) {
      // The original write/flush failure remains the primary cause below.
    }
    if (!closed) {
      try {
        std::rethrow_exception(primary);
      } catch (const std::exception& error) {
        throw std::runtime_error(formatMessage(MessageId::EtmSpoolCleanupFailure, MessageStyle::Detailed, {error.what()}));
      } catch (...) {
        throw std::runtime_error(formatMessage(MessageId::EtmSpoolCleanupUnknownFailure));
      }
    }
    std::rethrow_exception(primary);
  }
  m_memory.clear();
  m_memoryBytes = 0U;
}

void EtmRecordStore::append(const EtmRecord& record)
{
  if (m_failed || m_reading) {
    throw std::runtime_error(formatMessage(MessageId::EtmSpoolNotWritable));
  }
  try {
    auto bytes = Codec::encode(record);
    if (!m_stream && bytes.size() <= m_memoryLimit && m_memoryBytes <= m_memoryLimit - bytes.size()) {
      m_memoryBytes += bytes.size();
      m_memory.push_back(std::move(bytes));
    } else {
      if (!m_stream) {
        spill();
      }
      writeRecord(bytes);
    }
    ++m_records;
  } catch (...) {
    m_failed = true;
    throw;
  }
}

void EtmRecordStore::rewind()
{
  if (m_closed) {
    throw std::runtime_error(formatMessage(MessageId::EtmSpoolNotReadable));
  }
  if (m_readFailed) {
    throw std::runtime_error(formatMessage(MessageId::EtmSpoolReadFailed));
  }
  try {
    if (m_stream && !m_stream->rewind()) {
      throw std::runtime_error(formatMessage(MessageId::EtmSpoolRewind));
    }
  } catch (...) {
    m_readFailed = true;
    throw;
  }
  m_reading = true;
  m_read = 0U;
}

std::optional<EtmRecord> EtmRecordStore::next()
{
  if (!m_reading || m_readFailed) {
    throw std::runtime_error(formatMessage(MessageId::EtmSpoolNotReadable));
  }
  if (m_read == m_records) {
    return std::nullopt;
  }
  try {
    std::vector<std::uint8_t> bytes;
    if (m_stream) {
      std::uint64_t size = 0U;
      if (!m_stream->read(&size, sizeof(size)) || size > Codec::kMaximumRecordBytes) {
        throw std::runtime_error(formatMessage(MessageId::EtmSpoolReadRecord));
      }
      bytes.resize(static_cast<std::size_t>(size));
      if (!m_stream->read(bytes.data(), bytes.size())) {
        throw std::runtime_error(formatMessage(MessageId::EtmSpoolReadPayload));
      }
    } else {
      bytes = m_memory.at(static_cast<std::size_t>(m_read));
    }
    auto record = Codec::decode(std::move(bytes));
    ++m_read;
    return record;
  } catch (...) {
    m_readFailed = true;
    throw;
  }
}

void EtmRecordStore::close()
{
  m_closed = true;
  m_reading = false;
  m_failed = true;
  m_memory.clear();
  m_memoryBytes = 0U;
  m_records = 0U;
  if (m_stream) {
    auto stream = std::move(m_stream);
    const auto closed = stream->close();
    if (!closed) {
      throw std::runtime_error(formatMessage(MessageId::EtmSpoolClose));
    }
  }
}
