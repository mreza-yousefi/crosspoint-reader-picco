#pragma once

#include <cstdint>
#include <functional>
#include <string>

// Book cache folder names for EPUB, TXT and Markdown books.
namespace epub_cache {

// Path hash, source size and FAT modification time (upstream #4766).
inline std::string path(const std::string& filepath, const std::string& cacheDir, const uint64_t fileSize,
                        const uint32_t modificationTime) {
  return cacheDir + "/epub_" + std::to_string(std::hash<std::string>{}(filepath)) + "_" + std::to_string(fileSize) +
         "_" + std::to_string(modificationTime);
}

// Path-only key of firmware before #4766.
inline std::string legacyPath(const std::string& filepath, const std::string& cacheDir) {
  return cacheDir + "/epub_" + std::to_string(std::hash<std::string>{}(filepath));
}

// Fork: renames a legacy cache folder to `current` when only the legacy one exists, so
// progress, jump history and paper page counts survive the key change. True if moved.
template <typename Fs>
bool adoptLegacy(Fs& fs, const std::string& legacy, const std::string& current) {
  if (legacy == current || fs.exists(current.c_str()) || !fs.exists(legacy.c_str())) return false;
  return fs.rename(legacy.c_str(), current.c_str());
}

}  // namespace epub_cache
