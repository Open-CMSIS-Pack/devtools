/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "EtmRecordStore.h"
#include "TestPlatform.h"
#include "TestSupport.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

/** @brief Owns observable spool bytes and independently injected operation failures. */
struct EtmSpoolState {
  std::vector<std::uint8_t> bytes;
  std::size_t position = 0U;
  std::size_t factories = 0U;
  std::size_t writes = 0U;
  std::size_t flushes = 0U;
  std::size_t reads = 0U;
  std::size_t closes = 0U;
  std::size_t destroyed = 0U;
  std::optional<std::size_t> failWrite;
  std::optional<std::size_t> failFlush;
  std::optional<std::size_t> failRead;
  bool failRewind = false;
  bool failClose = false;
  bool throwWrite = false;
  bool throwUnknownWrite = false;
  bool throwRewind = false;
  bool throwClose = false;
};

/** @brief Models partial stream writes and reads without relying on filesystem permissions. */
class EtmTestSpool final : public EtmRecordStore::Stream {
public:
  explicit EtmTestSpool(std::shared_ptr<EtmSpoolState> state) : m_state(std::move(state)) {}
  ~EtmTestSpool() override { ++m_state->destroyed; }

  bool write(const void* bytes, std::size_t size) override
  {
    const auto fail = ++m_state->writes == m_state->failWrite;
    const auto count = fail ? std::min<std::size_t>(size, 2U) : size;
    if (count != 0U) {
      const auto* first = static_cast<const std::uint8_t*>(bytes);
      m_state->bytes.insert(m_state->bytes.end(), first, first + count);
    }
    if (fail && m_state->throwUnknownWrite) {
      throw 42;
    }
    if (fail && m_state->throwWrite) {
      throw std::runtime_error("injected write exception");
    }
    return !fail;
  }
  bool flush() override { return ++m_state->flushes != m_state->failFlush; }
  bool rewind() override
  {
    if (m_state->throwRewind) {
      throw std::runtime_error("injected rewind exception");
    }
    if (m_state->failRewind) {
      return false;
    }
    m_state->position = 0U;
    return true;
  }
  bool read(void* destination, std::size_t size) override
  {
    const auto fail = ++m_state->reads == m_state->failRead;
    const auto available = m_state->bytes.size() - m_state->position;
    const auto count = std::min(size, fail ? std::min<std::size_t>(available, 2U) : available);
    if (count != 0U) {
      std::memcpy(destination, m_state->bytes.data() + m_state->position, count);
      m_state->position += count;
    }
    return !fail && count == size;
  }
  bool close() override
  {
    ++m_state->closes;
    if (m_state->throwClose) {
      throw std::runtime_error("injected close exception");
    }
    return !m_state->failClose;
  }

  static EtmRecordStore::StreamFactory factory(const std::shared_ptr<EtmSpoolState>& state)
  {
    return [state] {
      ++state->factories;
      return std::make_unique<EtmTestSpool>(state);
    };
  }

  static EtmRecord record(std::uint64_t origin)
  {
    EtmRecord result;
    result.origin = origin;
    result.synchronization = 3U;
    result.output.core = EtmCore::CortexM7;
    result.output.packet = "instr_range";
    result.output.exception = 0U;
    result.output.opcode = 0xe92d41f0U;
    result.output.opcodeBytes = 4U;
    result.output.pc = 0x08000100U;
    result.output.address = 0x08000108U;
    result.output.value = 0xffU;
    result.output.index = 0U;
    result.output.timestampCycles = 12U;
    result.output.packetSize = 3U;
    result.output.packetBytes = {0U, 0x88U, 0xffU};
    result.output.fields = {{"message", std::string("owned\0text", 10U)}, {"extension", "copied before callback returns"}};
    result.diagnosticError = false;
    ocsd_generic_trace_elem element{};
    element.elem_type = OCSD_GEN_TRC_ELEM_INSTR_RANGE;
    element.isa = ocsd_isa_thumb2;
    element.st_addr = 0x08000100U;
    element.en_addr = 0x08000108U;
    element.num_instr_range = 3U;
    element.last_instr_sz = 2U;
    element.last_instr_exec = 1U;
    element.timestamp = 0x123456789ULL;
    element.has_ts = 1U;
    result.element = element;
    return result;
  }

  static void expectRecord(const EtmRecord& actual, const EtmRecord& expected)
  {
    EXPECT_EQ(actual.origin, expected.origin);
    EXPECT_EQ(actual.synchronization, expected.synchronization);
    EXPECT_EQ(actual.recoveryStart, expected.recoveryStart);
    EXPECT_EQ(actual.diagnosticError, expected.diagnosticError);
    EXPECT_EQ(actual.output.core, expected.output.core);
    EXPECT_EQ(actual.output.packet, expected.output.packet);
    EXPECT_EQ(actual.output.exception, expected.output.exception);
    EXPECT_EQ(actual.output.value, expected.output.value);
    EXPECT_EQ(actual.output.pc, expected.output.pc);
    EXPECT_EQ(actual.output.address, expected.output.address);
    EXPECT_EQ(actual.output.opcodeBytes, expected.output.opcodeBytes);
    EXPECT_EQ(actual.output.opcode, expected.output.opcode);
    EXPECT_EQ(actual.output.index, expected.output.index);
    EXPECT_EQ(actual.output.timestampCycles, expected.output.timestampCycles);
    EXPECT_EQ(actual.output.packetSize, expected.output.packetSize);
    EXPECT_EQ(actual.output.packetBytes, expected.output.packetBytes);
    EXPECT_EQ(actual.output.fields, expected.output.fields);
    ASSERT_EQ(actual.element.has_value(), expected.element.has_value());
    if (actual.element.has_value()) {
      EXPECT_EQ(actual.element->elem_type, expected.element->elem_type);
      EXPECT_EQ(actual.element->isa, expected.element->isa);
      EXPECT_EQ(actual.element->st_addr, expected.element->st_addr);
      EXPECT_EQ(actual.element->en_addr, expected.element->en_addr);
      EXPECT_EQ(actual.element->num_instr_range, expected.element->num_instr_range);
      EXPECT_EQ(actual.element->timestamp, expected.element->timestamp);
      EXPECT_EQ(static_cast<unsigned>(actual.element->last_instr_exec), static_cast<unsigned>(expected.element->last_instr_exec));
      EXPECT_EQ(static_cast<unsigned>(actual.element->last_instr_sz), static_cast<unsigned>(expected.element->last_instr_sz));
      EXPECT_EQ(actual.element->ptr_extended_data, nullptr);
      EXPECT_EQ(static_cast<unsigned>(actual.element->extended_data), 0U);
    }
  }

private:
  std::shared_ptr<EtmSpoolState> m_state;
};

TEST(CtraceUnitTests, testEtmRecordStoreMemoryAndSpoolHaveIdenticalOwnedRecords)
{
  EtmRecordStore memory(64U * 1024U);
  EtmRecordStore spool(0U);
  auto first = EtmTestSpool::record(4071U);
  first.recoveryStart = 3900U;
  std::string extension = "callback storage";
  first.element->extended_data = 1U;
  first.element->ptr_extended_data = extension.data();
  const auto expectedFirst = first;
  EtmRecord second;
  second.origin = 4095U;
  second.diagnosticError = true;
  second.output.packet = "eo_trace";
  second.output.fields = {{"unresolved", "1"}};
  for (auto* store : {&memory, &spool}) {
    store->append(first);
    store->append(second);
  }
  first.output.fields.clear();
  first.output.packetBytes.clear();
  first.element->st_addr = 0U;
  extension.assign(1024U, 'x');
  for (auto* store : {&memory, &spool}) {
    EXPECT_THROW(store->next(), std::runtime_error);
    store->rewind();
    EtmTestSpool::expectRecord(*store->next(), expectedFirst);
    EtmTestSpool::expectRecord(*store->next(), second);
    EXPECT_FALSE(store->next().has_value());
    EXPECT_FALSE(store->next().has_value());
    EXPECT_THROW(store->append(second), std::runtime_error);
    store->rewind();
    EtmTestSpool::expectRecord(*store->next(), expectedFirst);
    store->close();
    store->close();
    EXPECT_THROW(store->rewind(), std::runtime_error);
    EXPECT_THROW(store->next(), std::runtime_error);
  }
}

TEST(CtraceUnitTests, testEtmRecordStoreSpillsOnceAndRetainsBoundedHistory)
{
  auto state = std::make_shared<EtmSpoolState>();
  EtmRecordStore store(512U, EtmTestSpool::factory(state));
  constexpr std::size_t records = 1000U;
  for (std::size_t index = 0U; index < records; ++index) {
    store.append(EtmTestSpool::record(index));
    if (index == 9U) {
      EXPECT_EQ(state->factories, 1U);
      EXPECT_GT(state->writes, 0U);
    }
  }
  EXPECT_EQ(state->factories, 1U);
  EXPECT_EQ(state->writes, 2U * records);
  EXPECT_EQ(state->flushes, records);
  store.rewind();
  for (std::size_t index = 0U; index < records; ++index) {
    const auto record = store.next();
    ASSERT_TRUE(record.has_value());
    EXPECT_EQ(record->origin, index);
  }
  EXPECT_FALSE(store.next().has_value());
  store.close();
  EXPECT_EQ(state->closes, 1U);
  EXPECT_EQ(state->destroyed, 1U);
}

TEST(CtraceUnitTests, testEtmRecordStoreFactoryFailurePreservesEntireMemoryPrefix)
{
  for (const bool throwing : {false, true}) {
    EtmRecordStore store(4096U, [throwing]() -> std::unique_ptr<EtmRecordStore::Stream> {
      if (throwing) {
        throw std::runtime_error("injected creation exception");
      }
      return nullptr;
    });
    const auto first = EtmTestSpool::record(1U);
    store.append(first);
    auto tooLarge = EtmTestSpool::record(2U);
    tooLarge.output.packetBytes.resize(8192U);
    EXPECT_THROW(store.append(tooLarge), std::runtime_error);
    EXPECT_THROW(store.append(first), std::runtime_error);
    store.rewind();
    EtmTestSpool::expectRecord(*store.next(), first);
    EXPECT_FALSE(store.next().has_value());
    store.close();
  }
}

TEST(CtraceUnitTests, testEtmRecordStoreSpillFailureKeepsMemoryEvenWhenCleanupFails)
{
  for (const int cleanup : {0, 1, 2}) {
    auto state = std::make_shared<EtmSpoolState>();
    state->failWrite = 3U; // Fail while spilling the second retained memory record.
    state->throwWrite = cleanup == 2;
    state->failClose = cleanup == 1;
    state->throwClose = cleanup == 2;
    EtmRecordStore store(4096U, EtmTestSpool::factory(state));
    for (std::uint64_t origin = 1U; origin <= 3U; ++origin) {
      store.append(EtmTestSpool::record(origin));
    }
    auto large = EtmTestSpool::record(4U);
    large.output.packetBytes.resize(8192U);
    const auto error = captureExceptionMessage([&] { store.append(large); });
    ASSERT_TRUE(error.has_value());
    if (cleanup != 0) {
      EXPECT_NE(error->find("Unable to close instruction-trace spool after failure:"), std::string::npos);
    }
    EXPECT_NE(error->find(cleanup == 2 ? "injected write exception" : "Unable to write or flush"), std::string::npos);
    EXPECT_EQ(state->destroyed, 1U);
    store.rewind();
    for (std::uint64_t origin = 1U; origin <= 3U; ++origin) {
      ASSERT_EQ(store.next()->origin, origin);
    }
    EXPECT_FALSE(store.next().has_value());
    EXPECT_EQ(state->reads, 0U);
    store.close();
  }
}

TEST(CtraceUnitTests, testEtmRecordStorePartialWriteAndFlushFailureRetainOnlyCommittedSpoolPrefix)
{
  for (const int failure : {0, 1, 2, 3}) {
    auto state = std::make_shared<EtmSpoolState>();
    EtmRecordStore store(0U, EtmTestSpool::factory(state));
    const auto first = EtmTestSpool::record(1U);
    store.append(first);
    if (failure == 2) {
      state->failFlush = 2U;
    } else {
      state->failWrite = failure == 0 ? 3U : 4U;
      state->throwWrite = failure == 3;
    }
    EXPECT_THROW(store.append(EtmTestSpool::record(2U)), std::runtime_error);
    EXPECT_THROW(store.append(first), std::runtime_error);
    store.rewind();
    EtmTestSpool::expectRecord(*store.next(), first);
    EXPECT_FALSE(store.next().has_value());
    EXPECT_EQ(state->reads, 2U);
    store.close();
  }
}

TEST(CtraceUnitTests, testEtmRecordStoreStopsAtUnreadableSegmentAndNeverRewindsAcrossIt)
{
  for (const auto failedRead : {3U, 4U}) {
    auto state = std::make_shared<EtmSpoolState>();
    EtmRecordStore store(0U, EtmTestSpool::factory(state));
    for (std::uint64_t origin = 1U; origin <= 3U; ++origin) {
      store.append(EtmTestSpool::record(origin));
    }
    state->failRead = failedRead;
    store.rewind();
    EXPECT_EQ(store.next()->origin, 1U);
    EXPECT_THROW(store.next(), std::runtime_error);
    const auto reads = state->reads;
    EXPECT_THROW(store.next(), std::runtime_error);
    EXPECT_THROW(store.rewind(), std::runtime_error);
    EXPECT_EQ(state->reads, reads);
    store.close();
  }
}

TEST(CtraceUnitTests, testEtmRecordStoreRewindAndCloseFailuresReleaseOwnedResources)
{
  for (const bool throwing : {false, true}) {
    auto state = std::make_shared<EtmSpoolState>();
    EtmRecordStore store(0U, EtmTestSpool::factory(state));
    store.append(EtmTestSpool::record(1U));
    state->failRewind = !throwing;
    state->throwRewind = throwing;
    EXPECT_THROW(store.rewind(), std::runtime_error);
    state->failRewind = false;
    state->throwRewind = false;
    EXPECT_THROW(store.rewind(), std::runtime_error);
    EXPECT_THROW(store.next(), std::runtime_error);
    state->failClose = !throwing;
    state->throwClose = throwing;
    EXPECT_THROW(store.close(), std::runtime_error);
    EXPECT_EQ(state->destroyed, 1U);
    EXPECT_NO_THROW(store.close());
    EXPECT_EQ(state->closes, 1U);
    EXPECT_THROW(store.rewind(), std::runtime_error);
  }
  auto state = std::make_shared<EtmSpoolState>();
  {
    EtmRecordStore store(0U, EtmTestSpool::factory(state));
    store.append(EtmTestSpool::record(1U));
  }
  EXPECT_EQ(state->destroyed, 1U);
}

TEST(CtraceUnitTests, testEtmRecordStoreRejectsCorruptSpoolLengthsAndFlags)
{
  for (const int corruption : {0, 1, 2, 3, 4}) {
    auto state = std::make_shared<EtmSpoolState>();
    EtmRecordStore store(0U, EtmTestSpool::factory(state));
    store.append(EtmTestSpool::record(1U));
    if (corruption <= 1) {
      const std::uint64_t length = corruption == 0 ? 0U : 64U * 1024U * 1024U + 1U;
      std::memcpy(state->bytes.data(), &length, sizeof(length));
    } else if (corruption == 2) {
      state->bytes[sizeof(std::uint64_t) * 2U + 2U] = 0xffU; // Core after origin, sync and absent recovery.
    } else if (corruption == 3) {
      state->bytes[sizeof(std::uint64_t) * 2U + 3U] = 0xffU; // Optional diagnostic presence.
    } else {
      state->bytes[sizeof(std::uint64_t) * 2U + 4U] = 0xffU; // Diagnostic bool payload.
    }
    store.rewind();
    EXPECT_THROW(store.next(), std::runtime_error);
    EXPECT_THROW(store.next(), std::runtime_error);
    EXPECT_THROW(store.rewind(), std::runtime_error);
    store.close();
  }
}

TEST(CtraceUnitTests, testEtmRecordStoreRecordLimitAndUnknownCleanupFailuresRetainPrefix)
{
  EtmRecordStore store;
  store.append(EtmTestSpool::record(1U));
  EtmRecord oversized;
  oversized.output.packet.resize(64U * 1024U * 1024U, 'x');
  EXPECT_TRUE(throwsWithMessage([&] { store.append(oversized); }, "exceeds its size limit"));
  store.rewind();
  EXPECT_EQ(store.next()->origin, 1U);
  EXPECT_FALSE(store.next().has_value());
  store.close();

  auto state = std::make_shared<EtmSpoolState>();
  state->failWrite = 1U;
  state->throwUnknownWrite = true;
  state->failClose = true;
  EtmRecordStore cleanup(4096U, EtmTestSpool::factory(state));
  cleanup.append(EtmTestSpool::record(1U));
  auto large = EtmTestSpool::record(2U);
  large.output.packetBytes.resize(8192U);
  EXPECT_TRUE(throwsWithMessage([&] { cleanup.append(large); }, "after an unknown failure"));
  cleanup.rewind();
  EXPECT_EQ(cleanup.next()->origin, 1U);
  EXPECT_FALSE(cleanup.next().has_value());
  cleanup.close();
}

TEST(CtraceUnitTests, testEtmRecordStoreRejectsTrailingBytesAndOversizedFieldsBeforeFollowingRecord)
{
  for (const bool trailingBytes : {false, true}) {
    auto state = std::make_shared<EtmSpoolState>();
    EtmRecordStore store(0U, EtmTestSpool::factory(state));
    const auto first = EtmTestSpool::record(1U);
    store.append(first);
    const auto secondStart = state->bytes.size();
    store.append(EtmTestSpool::record(2U));
    const auto secondEnd = state->bytes.size();
    store.append(EtmTestSpool::record(3U));
    if (trailingBytes) {
      // Keep the envelope readable but add a byte not consumed by the record schema.
      std::uint64_t length = 0U;
      std::memcpy(&length, state->bytes.data() + secondStart, sizeof(length));
      ++length;
      std::memcpy(state->bytes.data() + secondStart, &length, sizeof(length));
      state->bytes.insert(state->bytes.begin() + static_cast<std::ptrdiff_t>(secondEnd), 0xa5U);
    } else {
      // Packet-name length follows envelope, origin, sync, absent recovery, core, diagnostic flag and bool.
      const auto fieldStart = secondStart + 2U * sizeof(std::uint64_t) + 5U * sizeof(std::uint8_t);
      const auto length = std::numeric_limits<std::uint64_t>::max();
      std::memcpy(state->bytes.data() + fieldStart, &length, sizeof(length));
    }
    store.rewind();
    EtmTestSpool::expectRecord(*store.next(), first);
    EXPECT_TRUE(throwsWithMessage([&] { store.next(); },
        trailingBytes ? "Invalid instruction-trace spool record length" : "Invalid instruction-trace spool field length"));
    const auto reads = state->reads;
    EXPECT_THROW(store.next(), std::runtime_error);
    EXPECT_THROW(store.rewind(), std::runtime_error);
    EXPECT_EQ(state->reads, reads);
    store.close();
  }
}

TEST(CtraceUnitTests, testEtmRecordStoreRealTemporaryFileFailurePreservesMemoryAndRestoresResources)
{
  if (!TestPlatform::supports(TestPlatformCapability::FileDescriptorLimit)) {
    GTEST_SKIP();
  }
  EtmRecordStore store(4096U);
  const auto first = EtmTestSpool::record(1U);
  store.append(first);
  auto spilling = EtmTestSpool::record(2U);
  spilling.output.packetBytes.resize(8192U);
  const auto error = captureExceptionMessage([&] {
    TestPlatform::withNoFileDescriptors([&] { store.append(spilling); });
  });
  ASSERT_EQ(error, "Unable to create instruction-trace spool");
  store.rewind();
  EtmTestSpool::expectRecord(*store.next(), first);
  EXPECT_FALSE(store.next().has_value());
  store.close();

  // A new default spool succeeds after exception propagation restored the process limit.
  EtmRecordStore restored(0U);
  restored.append(first);
  restored.rewind();
  EtmTestSpool::expectRecord(*restored.next(), first);
  EXPECT_FALSE(restored.next().has_value());
  // Scope destruction must release the real temporary file without an explicit close().
}
