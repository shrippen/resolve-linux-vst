// Basisordner für die Testordner: $TMPDIR, sonst ~/.cache (nie /tmp, das liegt im RAM).
#pragma once

#include <cstdlib>
#include <filesystem>

inline std::filesystem::path tempBase()
{
    if (const char *tmp = getenv("TMPDIR"); tmp && *tmp) {
        return tmp;
    }
    const char *home = getenv("HOME");
    return std::filesystem::path(home ? home : ".") / ".cache";
}
