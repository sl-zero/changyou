#pragma once

#include <string>
#include <utility>

namespace cy {

// Lightweight success/failure value used across the core layer. The core layer
// does not depend on Qt, so errors are plain UTF-8 strings.
template <typename T>
struct Result {
  bool ok = false;
  T value{};
  std::string error;

  static Result success(T v) { return {true, std::move(v), {}}; }
  static Result failure(std::string e) { return {false, {}, std::move(e)}; }
};

struct VoidResult {
  bool ok = false;
  std::string error;

  static VoidResult success() { return {true, {}}; }
  static VoidResult failure(std::string e) { return {false, std::move(e)}; }
};

}  // namespace cy
