/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#ifndef CTRACE_TEST_UNIT_SUPPORT_TESTPLATFORM_H
#define CTRACE_TEST_UNIT_SUPPORT_TESTPLATFORM_H

#include <filesystem>
#include <functional>
#include <optional>
#include <string_view>

/** @brief Identifies target-platform facilities used by portable unit tests. */
enum class TestPlatformCapability {
  DirectoryReadFailure,
  LinuxSpecialFiles,
  PosixPermissions,
  FileDescriptorLimit,
};

/** @brief Provides target-platform test services without exposing platform macros to tests. */
class TestPlatform final {
public:
  /** @brief Reports whether the target supports the requested test facility. */
  static bool supports(TestPlatformCapability capability) noexcept;

  /** @brief Returns a target path whose writes fail after opening. */
  static std::filesystem::path writeFailurePath();

  /** @brief Returns a target path that rejects creation of the named file. */
  static std::filesystem::path creationFailurePath(std::string_view fileName);

  /** @brief Runs one synchronous action with no new file descriptors, then restores the original limit.
   *
   * Restoration precedes propagation of any action exception. Use only in the
   * sequential unit-test runner; the limit applies to the whole test process.
   */
  static void withNoFileDescriptors(const std::function<void()>& action);

  /** @brief Runs a synchronous action with one environment variable changed, then restores it.
   *
   * A missing value removes the variable. Use only in the sequential unit-test runner.
   * Restoration precedes propagation of any action exception.
   */
  static void withEnvironmentVariable(std::string_view name, std::optional<std::string_view> value,
                                      const std::function<void()>& action);

private:
  /** @brief Prevents construction of this stateless test utility. */
  TestPlatform() = delete;
};

#endif // CTRACE_TEST_UNIT_SUPPORT_TESTPLATFORM_H
