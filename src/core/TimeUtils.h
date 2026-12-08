#pragma once

#include <cstdint>
#include <string>

namespace cy::time {

// Current system time as a Windows FILETIME value (100 ns ticks since 1601 UTC).
uint64_t currentFileTime();

// Current local time formatted as ISO 8601 with the UTC offset,
// for example "2026-12-05T10:30:00+08:00".
std::string nowIso8601();

// Converts a FILETIME value to an ISO 8601 UTC timestamp,
// for example "2026-12-05T02:30:00Z". Returns an empty string on failure.
std::string fileTimeToIso8601(uint64_t fileTime);

}  // namespace cy::time
