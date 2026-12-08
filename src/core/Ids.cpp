#include "core/Ids.h"

#include <objbase.h>

#include <cstdio>

namespace cy {

std::string newUuid() {
  GUID guid{};
  if (FAILED(CoCreateGuid(&guid))) return {};
  char buffer[37]{};
  std::snprintf(buffer, sizeof(buffer),
                "%08lx-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                static_cast<unsigned long>(guid.Data1),
                static_cast<unsigned>(guid.Data2),
                static_cast<unsigned>(guid.Data3),
                static_cast<unsigned>(guid.Data4[0]),
                static_cast<unsigned>(guid.Data4[1]),
                static_cast<unsigned>(guid.Data4[2]),
                static_cast<unsigned>(guid.Data4[3]),
                static_cast<unsigned>(guid.Data4[4]),
                static_cast<unsigned>(guid.Data4[5]),
                static_cast<unsigned>(guid.Data4[6]),
                static_cast<unsigned>(guid.Data4[7]));
  return std::string(buffer);
}

}  // namespace cy
