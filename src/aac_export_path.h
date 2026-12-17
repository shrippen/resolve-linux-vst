// Pfade des Export-Plugins, das Resolve zu sehen bekommt (aac_export.cpp). Eigene Datei, damit
// tests/aac-export-test.cpp sie ohne Resolve prüft.
#pragma once

#include <string_view>

constexpr const char *kBundleName = "resolve_linux_vst_aac.dvcp.bundle";

// Resolves Ordner für Export-Plugins, mit oder ohne Schrägstrich am Ende.
inline bool isPluginFolder(std::string_view path)
{
    constexpr std::string_view folder = "/IOPlugins";
    while (!path.empty() && path.back() == '/') {
        path.remove_suffix(1);
    }
    return path.size() > folder.size() && path.substr(path.size() - folder.size()) == folder;
}

// Das eigene Bündel oder etwas darin.
inline bool insideBundle(std::string_view path)
{
    const std::string_view name = kBundleName;
    const size_t at = path.find(name);
    if (at == std::string_view::npos || at == 0 || !isPluginFolder(path.substr(0, at))) {
        return false;
    }
    const size_t end = at + name.size();
    return end == path.size() || path[end] == '/';
}
