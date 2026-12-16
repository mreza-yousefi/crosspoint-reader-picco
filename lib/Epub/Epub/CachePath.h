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

enum class Adopt : uint8_t { None, Moved, Dropped, Kept, Failed };

// Fork, one-time upgrade from the path-only key; drop after about 2.2. Moves the reading state
// (progress, jump history, paper page count) from a legacy folder into `current` and deletes
// the legacy folder; layout, TOC and thumbnails rebuild for the file now at the path. A legacy
// folder is dropped once `current` holds progress, and kept when a move fails, so the next
// open retries. progress.bin moves last: its presence marks the adoption done. A state file
// in both folders keeps the legacy folder (Kept): a rename cut by power loss can leave two
// entries sharing clusters, and deleting one would free the other's data.
template <typename Fs>
Adopt adoptLegacy(Fs& fs, const std::string& legacy, const std::string& current) {
  static constexpr const char* STATE_FILES[] = {"/history.bin", "/paper_pages.bin", "/progress.bin"};
  if (legacy == current || !fs.exists(legacy.c_str())) return Adopt::None;
  const auto inBoth = [&](const char* name) {
    return fs.exists((legacy + name).c_str()) && fs.exists((current + name).c_str());
  };
  if (fs.exists((current + "/progress.bin").c_str())) {
    for (const char* name : STATE_FILES) {
      if (inBoth(name)) return Adopt::Kept;
    }
    fs.removeDir(legacy.c_str());
    return Adopt::Dropped;
  }
  if (!fs.exists(current.c_str()) && !fs.mkdir(current.c_str())) return Adopt::Failed;
  bool duplicate = false;
  for (const char* name : STATE_FILES) {
    const std::string from = legacy + name;
    if (!fs.exists(from.c_str())) continue;
    const std::string to = current + name;
    if (fs.exists(to.c_str())) {
      duplicate = true;
      continue;
    }
    if (!fs.rename(from.c_str(), to.c_str())) return Adopt::Failed;
  }
  if (!duplicate) fs.removeDir(legacy.c_str());
  return Adopt::Moved;
}

}  // namespace epub_cache
