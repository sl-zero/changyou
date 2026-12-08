#pragma once

#include <string>

namespace cy {

// Returns a new lowercase, hyphenated UUID (for example
// "3f2504e0-4f89-11d3-9a0c-0305e82c3301"). Returns an empty string on failure.
std::string newUuid();

}  // namespace cy
