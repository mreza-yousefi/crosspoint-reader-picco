#include <gtest/gtest.h>

#include <functional>
#include <set>
#include <string>

#include "Epub/CachePath.h"

namespace {

// Paths of folders and files; a folder's removal takes everything under it.
struct FakeFs {
  std::set<std::string> paths;
  std::string failRenameOf;
  bool failMkdir = false;
  bool exists(const char* path) const { return paths.count(path) != 0; }
  bool mkdir(const char* path) {
    if (failMkdir) return false;
    paths.insert(path);
    return true;
  }
  bool rename(const char* from, const char* to) {
    if (failRenameOf == from || !paths.erase(from)) return false;
    paths.insert(to);
    return true;
  }
  bool removeDir(const char* path) {
    const std::string dir(path);
    for (auto it = paths.begin(); it != paths.end();) {
      it = (*it == dir || it->rfind(dir + "/", 0) == 0) ? paths.erase(it) : std::next(it);
    }
    return true;
  }
};

const std::string BOOK = "/Books/Some Book.epub";
const std::string DIR = "/.crosspoint";
const std::string LEGACY = epub_cache::legacyPath(BOOK, DIR);
const std::string CURRENT = epub_cache::path(BOOK, DIR, 1000, 42);

std::string hashOf(const std::string& s) { return std::to_string(std::hash<std::string>{}(s)); }

void addLegacyBook(FakeFs& fs) {
  fs.paths.insert({LEGACY, LEGACY + "/progress.bin", LEGACY + "/history.bin", LEGACY + "/paper_pages.bin",
                   LEGACY + "/book.bin", LEGACY + "/thumb_200.bmp", LEGACY + "/sections", LEGACY + "/sections/0.bin"});
}

}  // namespace

TEST(EpubCachePath, KeysKeepTheirFormats) {
  EXPECT_EQ(LEGACY, DIR + "/epub_" + hashOf(BOOK));
  EXPECT_EQ(epub_cache::path(BOOK, DIR, 123456, 0x5A2B6C3Du),
            DIR + "/epub_" + hashOf(BOOK) + "_123456_" + std::to_string(0x5A2B6C3Du));
  EXPECT_NE(epub_cache::path(BOOK, DIR, 1, 2), epub_cache::path(BOOK, DIR, 1, 3));
  EXPECT_NE(CURRENT, LEGACY);
}

TEST(EpubCachePath, MovesOnlyReadingStateAndDropsTheLegacyFolder) {
  FakeFs fs;
  addLegacyBook(fs);
  EXPECT_EQ(epub_cache::adoptLegacy(fs, LEGACY, CURRENT), epub_cache::Adopt::Moved);
  EXPECT_EQ(fs.paths, (std::set<std::string>{CURRENT, CURRENT + "/progress.bin", CURRENT + "/history.bin",
                                             CURRENT + "/paper_pages.bin"}));
  // One-time: nothing left to adopt.
  EXPECT_EQ(epub_cache::adoptLegacy(fs, LEGACY, CURRENT), epub_cache::Adopt::None);
}

TEST(EpubCachePath, AdoptsIntoAnExistingFolderWithoutProgress) {
  FakeFs fs;
  addLegacyBook(fs);
  fs.paths.insert({CURRENT, CURRENT + "/book.bin", CURRENT + "/history.bin"});
  fs.paths.erase(LEGACY + "/history.bin");
  EXPECT_EQ(epub_cache::adoptLegacy(fs, LEGACY, CURRENT), epub_cache::Adopt::Moved);
  EXPECT_TRUE(fs.exists((CURRENT + "/progress.bin").c_str()));
  EXPECT_TRUE(fs.exists((CURRENT + "/paper_pages.bin").c_str()));
  EXPECT_TRUE(fs.exists((CURRENT + "/book.bin").c_str()));
  EXPECT_FALSE(fs.exists(LEGACY.c_str()));
}

TEST(EpubCachePath, AStateFileInBothFoldersKeepsTheLegacyFolder) {
  FakeFs fs;
  addLegacyBook(fs);
  fs.paths.insert({CURRENT, CURRENT + "/paper_pages.bin"});
  EXPECT_EQ(epub_cache::adoptLegacy(fs, LEGACY, CURRENT), epub_cache::Adopt::Moved);
  EXPECT_TRUE(fs.exists((CURRENT + "/progress.bin").c_str()));
  EXPECT_TRUE(fs.exists((CURRENT + "/history.bin").c_str()));
  // The duplicate is left alone, in both folders.
  EXPECT_TRUE(fs.exists((LEGACY + "/paper_pages.bin").c_str()));
  EXPECT_TRUE(fs.exists((CURRENT + "/paper_pages.bin").c_str()));
  EXPECT_EQ(epub_cache::adoptLegacy(fs, LEGACY, CURRENT), epub_cache::Adopt::Kept);
  EXPECT_TRUE(fs.exists((LEGACY + "/paper_pages.bin").c_str()));
}

TEST(EpubCachePath, DropsTheLegacyFolderOnceTheNewOneHasProgress) {
  FakeFs fs;
  fs.paths.insert({LEGACY, LEGACY + "/history.bin", LEGACY + "/book.bin", CURRENT, CURRENT + "/progress.bin"});
  EXPECT_EQ(epub_cache::adoptLegacy(fs, LEGACY, CURRENT), epub_cache::Adopt::Dropped);
  EXPECT_FALSE(fs.exists(LEGACY.c_str()));
  EXPECT_FALSE(fs.exists((CURRENT + "/history.bin").c_str()));
}

TEST(EpubCachePath, BothProgressFilesKeepTheLegacyFolder) {
  FakeFs fs;
  addLegacyBook(fs);
  fs.paths.insert({CURRENT, CURRENT + "/progress.bin"});
  EXPECT_EQ(epub_cache::adoptLegacy(fs, LEGACY, CURRENT), epub_cache::Adopt::Kept);
  EXPECT_TRUE(fs.exists((LEGACY + "/progress.bin").c_str()));
  EXPECT_FALSE(fs.exists((CURRENT + "/history.bin").c_str()));
}

TEST(EpubCachePath, NoLegacyFolderNothingToDo) {
  FakeFs fs;
  EXPECT_EQ(epub_cache::adoptLegacy(fs, LEGACY, CURRENT), epub_cache::Adopt::None);
  EXPECT_TRUE(fs.paths.empty());
}

TEST(EpubCachePath, FailedMoveKeepsTheLegacyFolderForARetry) {
  FakeFs fs;
  addLegacyBook(fs);
  fs.failRenameOf = LEGACY + "/progress.bin";
  EXPECT_EQ(epub_cache::adoptLegacy(fs, LEGACY, CURRENT), epub_cache::Adopt::Failed);
  EXPECT_TRUE(fs.exists((LEGACY + "/progress.bin").c_str()));
  EXPECT_FALSE(fs.exists((CURRENT + "/progress.bin").c_str()));
  // The next open finishes the move.
  fs.failRenameOf.clear();
  EXPECT_EQ(epub_cache::adoptLegacy(fs, LEGACY, CURRENT), epub_cache::Adopt::Moved);
  EXPECT_TRUE(fs.exists((CURRENT + "/progress.bin").c_str()));
  EXPECT_TRUE(fs.exists((CURRENT + "/history.bin").c_str()));
  EXPECT_FALSE(fs.exists(LEGACY.c_str()));
}

TEST(EpubCachePath, FailedFolderCreationKeepsTheLegacyFolder) {
  FakeFs fs;
  addLegacyBook(fs);
  fs.failMkdir = true;
  EXPECT_EQ(epub_cache::adoptLegacy(fs, LEGACY, CURRENT), epub_cache::Adopt::Failed);
  EXPECT_TRUE(fs.exists((LEGACY + "/progress.bin").c_str()));
}
