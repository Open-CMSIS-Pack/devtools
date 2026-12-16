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

bool TestPlatform::supports(TestPlatformCapability) noexcept
{
  return false;
}

std::filesystem::path TestPlatform::writeFailurePath()
{
  return {};
}

std::filesystem::path TestPlatform::creationFailurePath(std::string_view)
{
  return {};
}

void TestPlatform::withNoFileDescriptors(const std::function<void()>&)
{
  throw std::logic_error("File-descriptor limit tests are not supported on this platform");
}

void TestPlatform::withEnvironmentVariable(std::string_view name, std::optional<std::string_view> value,
                                           const std::function<void()>& action)
{
  const std::string key(name);
  const auto* original = std::getenv(key.c_str());
  const auto saved = original ? std::optional<std::string>(original) : std::nullopt;
  const auto update = [&key](const std::optional<std::string>& replacement) {
    return _putenv_s(key.c_str(), replacement ? replacement->c_str() : "");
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
