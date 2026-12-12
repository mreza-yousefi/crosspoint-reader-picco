#include <gtest/gtest.h>

#include <functional>
#include <set>
#include <string>

#include "Epub/CachePath.h"

namespace {

struct FakeFs {
  std::set<std::string> dirs;
  int renames = 0;
  bool failRename = false;
  bool exists(const char* path) const { return dirs.count(path) != 0; }
  bool rename(const char* from, const char* to) {
    if (failRename || !dirs.erase(from)) return false;
    dirs.insert(to);
    ++renames;
    return true;
  }
};

const std::string BOOK = "/Books/Some Book.epub";
const std::string DIR = "/.crosspoint";

std::string hashOf(const std::string& s) { return std::to_string(std::hash<std::string>{}(s)); }

}  // namespace

TEST(EpubCachePath, KeysKeepTheirFormats) {
  EXPECT_EQ(epub_cache::legacyPath(BOOK, DIR), DIR + "/epub_" + hashOf(BOOK));
  EXPECT_EQ(epub_cache::path(BOOK, DIR, 123456, 0x5A2B6C3Du),
            DIR + "/epub_" + hashOf(BOOK) + "_123456_" + std::to_string(0x5A2B6C3Du));
  EXPECT_NE(epub_cache::path(BOOK, DIR, 1, 2), epub_cache::path(BOOK, DIR, 1, 3));
  EXPECT_NE(epub_cache::path(BOOK, DIR, 1, 2), epub_cache::legacyPath(BOOK, DIR));
}

TEST(EpubCachePath, AdoptsLegacyCacheWhenOnlyItExists) {
  FakeFs fs;
  const std::string legacy = epub_cache::legacyPath(BOOK, DIR);
  const std::string current = epub_cache::path(BOOK, DIR, 1000, 42);
  fs.dirs.insert(legacy);
  EXPECT_TRUE(epub_cache::adoptLegacy(fs, legacy, current));
  EXPECT_TRUE(fs.exists(current.c_str()));
  EXPECT_FALSE(fs.exists(legacy.c_str()));
  // One-time: nothing left to adopt.
  EXPECT_FALSE(epub_cache::adoptLegacy(fs, legacy, current));
  EXPECT_EQ(fs.renames, 1);
}

TEST(EpubCachePath, KeepsExistingCurrentCache) {
  FakeFs fs;
  const std::string legacy = epub_cache::legacyPath(BOOK, DIR);
  const std::string current = epub_cache::path(BOOK, DIR, 1000, 42);
  fs.dirs = {legacy, current};
  EXPECT_FALSE(epub_cache::adoptLegacy(fs, legacy, current));
  EXPECT_TRUE(fs.exists(legacy.c_str()));
  EXPECT_EQ(fs.renames, 0);
}

TEST(EpubCachePath, NoLegacyCacheNoRename) {
  FakeFs fs;
  EXPECT_FALSE(epub_cache::adoptLegacy(fs, epub_cache::legacyPath(BOOK, DIR), epub_cache::path(BOOK, DIR, 1, 1)));
  EXPECT_EQ(fs.renames, 0);
}

TEST(EpubCachePath, FailedRenameReportsFalse) {
  FakeFs fs;
  const std::string legacy = epub_cache::legacyPath(BOOK, DIR);
  fs.dirs.insert(legacy);
  fs.failRename = true;
  EXPECT_FALSE(epub_cache::adoptLegacy(fs, legacy, epub_cache::path(BOOK, DIR, 1, 1)));
  EXPECT_TRUE(fs.exists(legacy.c_str()));
}
