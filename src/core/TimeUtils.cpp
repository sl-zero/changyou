#include "core/TimeUtils.h"

#include <windows.h>

#include <iomanip>
#include <sstream>

namespace cy::time {
namespace {

std::string formatSystemTime(const SYSTEMTIME& st) {
  std::ostringstream os;
  os << std::setfill('0') << std::setw(4) << st.wYear << '-' << std::setw(2)
     << st.wMonth << '-' << std::setw(2) << st.wDay << 'T' << std::setw(2)
     << st.wHour << ':' << std::setw(2) << st.wMinute << ':' << std::setw(2)
     << st.wSecond;
  return os.str();
}

// Offset of local time from UTC as "+HH:MM" / "-HH:MM", derived from the
// current time zone and daylight-saving state.
std::string localUtcOffset() {
  TIME_ZONE_INFORMATION tzi{};
  const DWORD zone = GetTimeZoneInformation(&tzi);

  LONG utcOffsetMinutes = -tzi.Bias;
  if (zone == TIME_ZONE_ID_DAYLIGHT) {
    utcOffsetMinutes -= tzi.DaylightBias;
  } else if (zone == TIME_ZONE_ID_STANDARD) {
    utcOffsetMinutes -= tzi.StandardBias;
  }

  const char sign = utcOffsetMinutes < 0 ? '-' : '+';
  const LONG absoluteMinutes =
      utcOffsetMinutes < 0 ? -utcOffsetMinutes : utcOffsetMinutes;

  std::ostringstream os;
  os << sign << std::setfill('0') << std::setw(2) << absoluteMinutes / 60 << ':'
     << std::setw(2) << absoluteMinutes % 60;
  return os.str();
}

}  // namespace

uint64_t currentFileTime() {
  FILETIME ft{};
  GetSystemTimeAsFileTime(&ft);
  return (static_cast<uint64_t>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
}

std::string nowIso8601() {
  SYSTEMTIME st{};
  GetLocalTime(&st);
  return formatSystemTime(st) + localUtcOffset();
}

std::string fileTimeToIso8601(uint64_t fileTime) {
  FILETIME ft{};
  ft.dwLowDateTime = static_cast<DWORD>(fileTime & 0xFFFFFFFFull);
  ft.dwHighDateTime = static_cast<DWORD>(fileTime >> 32);
  SYSTEMTIME st{};
  if (!FileTimeToSystemTime(&ft, &st)) return {};
  return formatSystemTime(st) + "Z";
}

}  // namespace cy::time
