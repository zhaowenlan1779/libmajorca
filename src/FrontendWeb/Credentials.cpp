#include "FrontendWeb/Credentials.h"

#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include <bcrypt.h>
#else
#include <fstream>
#endif

namespace MajorcaWeb {
std::string NewSecret() {
    unsigned char Bytes[32];
#ifdef _WIN32
    if (BCryptGenRandom(nullptr, Bytes, sizeof Bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG) != 0)
#else
    if (!std::ifstream("/dev/urandom", std::ios::binary)
             .read(reinterpret_cast<char*>(Bytes), sizeof Bytes))
#endif
        throw std::runtime_error("Cannot generate session credentials");
    constexpr char Hex[] = "0123456789abcdef";
    std::string Result;
    Result.reserve(64);
    for (auto Byte : Bytes) {
        Result += Hex[Byte >> 4];
        Result += Hex[Byte & 15];
    }
    return Result;
}
} // namespace MajorcaWeb
