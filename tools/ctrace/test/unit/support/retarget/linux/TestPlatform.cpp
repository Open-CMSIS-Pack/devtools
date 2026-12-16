/*
 * Copyright (c) 2026 Arm Limited. All rights reserved.
 *
 * SPDX-License-Identifier: Apache-2.0
 * Generated with AI
 */

#include "TestPlatform.h"

#include <cstdlib>
#include <exception>
#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/resource.h>

bool TestPlatform::supports(TestPlatformCapability capability) noexcept
{
  switch (capability) {
  case TestPlatformCapability::DirectoryReadFailure:
  case TestPlatformCapability::LinuxSpecialFiles:
  case TestPlatformCapability::PosixPermissions:
  case TestPlatformCapability::FileDescriptorLimit:
    return true;
  }
  return false;
}

std::filesystem::path TestPlatform::writeFailurePath()
{
  return "/dev/full";
}

std::filesystem::path TestPlatform::creationFailurePath(std::string_view fileName)
{
  return std::filesystem::path("/proc") / std::string(fileName);
}

void TestPlatform::withNoFileDescriptors(const std::function<void()>& action)
{
  rlimit original{};
  if (getrlimit(RLIMIT_NOFILE, &original) != 0) {
    throw std::runtime_error("Unable to read the test file-descriptor limit");
  }
  auto limited = original;
  limited.rlim_cur = 0;
  if (setrlimit(RLIMIT_NOFILE, &limited) != 0) {
    throw std::runtime_error("Unable to set the test file-descriptor limit");
  }
  std::exception_ptr failure;
  try {
    action();
  } catch (...) {
    failure = std::current_exception();
  }
  if (setrlimit(RLIMIT_NOFILE, &original) != 0) {
    throw std::runtime_error("Unable to restore the test file-descriptor limit");
  }
  if (failure) {
    std::rethrow_exception(failure);
  }
}

void TestPlatform::withEnvironmentVariable(std::string_view name, std::optional<std::string_view> value,
                                           const std::function<void()>& action)
{
  const std::string key(name);
  const auto* original = std::getenv(key.c_str());
  const auto saved = original ? std::optional<std::string>(original) : std::nullopt;
  const auto update = [&key](const std::optional<std::string>& replacement) {
    return replacement ? setenv(key.c_str(), replacement->c_str(), 1) : unsetenv(key.c_str());
  };
  if (update(value ? std::optional<std::string>(*value) : std::nullopt) != 0) {
    throw std::runtime_error("Unable to set the test environment variable");
  }
  std::exception_ptr failure;
  try {
    action();
  } catch (...) {
    failure = std::current_exception();
  }
  if (update(saved) != 0) {
    throw std::runtime_error("Unable to restore the test environment variable");
  }
  if (failure) {
    std::rethrow_exception(failure);
  }
}
