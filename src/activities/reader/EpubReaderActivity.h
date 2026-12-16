#pragma once

#include <Epub.h>
#include <Epub/FootnoteEntry.h>
#include <Epub/PageLink.h>
#include <Epub/Section.h>
#include <HalMemory.h>

#include <atomic>
#include <memory>
#include <optional>
#include <vector>

#include "BookmarkEntry.h"
#include "ChapterPosition.h"
#include "ClipSelectionActivity.h"
#include "EpubReaderMenuActivity.h"
#include "LinkNoteTitle.h"
#include "NavHistory.h"
#include "PaperPages.h"
#include "ProgressMapper.h"
#include "ReaderActivity.h"
#include "ReaderToolbarUi.h"
#include "components/OptionPopup.h"

class EpubReaderActivity final : public ReaderActivity {
#ifdef BOARD_HAS_PSRAM
  // Reused for this reader's lifetime; never consumes internal RAM.
  HalMemory::PsramBuffer grayPlanes;
  size_t grayPlaneCapacity = 0;
#endif
  std::shared_ptr<Epub> epub;
  std::unique_ptr<Epub::SyncMetadata> vocabularyMetadata;
  std::unique_ptr<Section> section = nullptr;
  int currentSpineIndex = 0;
  int nextPageNumber = 0;
  std::optional<uint16_t> pendingPageJump;
  std::string pendingAnchor;
  int cachedSpineIndex = 0;
  int cachedChapterTotalPageCount = 0;
  std::optional<uint32_t> cachedVisibleTextOffset;
  std::optional<uint32_t> currentPageVisibleOffset;
  std::optional<uint32_t> pendingOffsetJump;
  unsigned long lastPageTurnTime = 0UL;
  unsigned long pageTurnDuration = 0UL;
  // Page turns queued behind a render: +n forward, -n back, drawn one by one.
  int8_t pendingManualTurn = 0;
  static constexpr int8_t MAX_QUEUED_TURNS = 20;
  // +1/-1 for the last click queued while it may still be pending, 0 = none; a chord takes it back.
  int8_t lastQueuedTurnDir = 0;
  unsigned long lastQueuedTurnMs = 0;
  int8_t lastButtonTurnDir = 0;  // +1/-1 for the last button page turn, 0 = none
  unsigned long lastButtonTurnMs = 0;
  // How the last queued click came: touch, or a Bluetooth remote.
  bool pendingManualTurnTouch = false;
  bool pendingManualTurnRemote = false;
  bool pendingPercentJump = false;
  float pendingSpineProgress = 0.0f;
  bool pendingScreenshot = false;
  bool pendingSyncSaveError = false;
  uint8_t pageLoadRetryCount = 0;
  static constexpr uint8_t MAX_PAGE_LOAD_RETRIES = 3;
  bool automaticPageTurnActive = false;
  bool showBookmarkMessage = false;
  bool showDictionaryMessage = false;
  unsigned long dictionaryMessageTime = 0UL;
  bool showFontDamagedMessage = false;
  unsigned long fontDamagedMessageTime = 0UL;
  bool showClippingMessage = false;
  StrId clippingMessage = StrId::STR_CLIPPING_SAVED;
  unsigned long clippingMessageTime = 0UL;
  bool currentPageBookmarked = false;
  int idlePrewarmSpine = -1;
  int idlePrewarmPage = -1;
  int idlePrewarmOffset = 0;
  bool idlePrewarmBackward = false;
  unsigned long lastRenderCompleteMs = 0;
  bool bookmarkRemoved = false;
  std::vector<BookmarkEntry> cachedBookmarks;
  bool recentsEntryRemoved = false;
  unsigned long bookmarkMessageTime = 0UL;
  bool pendingReadFolderMove = false;

  // Toolbar reader menu (SETTINGS.readerMenuStyle == READER_MENU_TOOLBAR): drawn
  // over the page instead of pushing the full-screen list menu. Select opens the
  // Toolbar; its tools open the Contents/Text/More bottom-sheet panels.
  enum class Overlay { None, Toolbar, Contents, Text, More };
  // Written by the loop task and read by the render task, which paints the
  // overlay as soon as it sees it open.
  std::atomic<Overlay> overlay{Overlay::None};
  // Toolbar tool focus: 0=Contents, 1=Text, 2=More, or ReaderToolbarUi::TOOL_HISTORY_*.
  int focusedTool = 0;
  int panelIndex = 0;  // selected row within the active panel
  // Panel list navigation: a tap steps one row, a hold jumps PANEL_HOLD_STEP rows in one go
  // (a contents list runs to hundreds of chapters). One jump per hold, not a repeat -- every
  // step repaints the panel, so repeating is bounded by the e-ink refresh anyway and reads as
  // sluggish. True once a hold has jumped, so the release that ends it is swallowed.
  static constexpr unsigned long PANEL_HOLD_MS = 1500;
  static constexpr int PANEL_HOLD_STEP = 10;
  bool panelHoldJumped = false;
  // Whether the panel draws its cursor row. Button boards always do; touch
  // boards only once a button has moved it, so a tapped row is not left inverted.
  bool panelCursorShown = false;
  // FreeInkUI chrome + tap targets for the overlay; created when it opens,
  // released when it closes.
  std::unique_ptr<ReaderToolbarUi> toolbarUi;
  // Modal option picker over the panel (same component the Settings screens
  // use), for enum rows: font size / line spacing / alignment / orientation /
  // auto page turn. Toggle rows stay one-tap toggles, as in Settings.
  OptionPopup overlayPopup;
  // True while a clean-page snapshot (renderer.storeBwBuffer) backs the open
  // overlay, letting panel->toolbar steps restore the page without a full
  // re-render. Discarded on close / whenever the page under the overlay changes.
  bool overlayPageStored = false;
  // Counts the overlay paints renderBook() makes after rendering a page. It
  // tells openOverlay() that the render task painted the overlay it was
  // opening while it waited for the RenderLock. Fork: unread, since openOverlay() takes the
  // lock before it opens the overlay; kept to keep the diff with upstream small.
  std::atomic<uint32_t> overlayPaintsAfterRender{0};
  // A background build step lent the framebuffer: it came back white while the panel still shows the
  // page. Until renderBook() redraws, nothing may be painted straight onto it. Set by the loop task,
  // cleared by the render task.
  std::atomic<bool> pageBufferStale{false};
  // The last page shown used the text grayscale (AA) pass. Render task only.
  bool textGrayscaleOnGlass = false;
  // True while a deferred overlay chrome refresh (pushOverlayRefresh) may still
  // be running on the panel. settleOverlayRefresh() must run before the
  // framebuffer is touched or another differential refresh is pushed.
  bool overlayRefreshPending = false;
  void pushOverlayRefresh();
  void settleOverlayRefresh();
  int autoTurnOption = 0;  // current auto page-turn rate index (More panel)
  std::vector<EpubReaderMenuActivity::MenuItem> moreItems;
  EpubReaderMenuActivity::MenuAction selectedMenuAction = EpubReaderMenuActivity::MenuAction::SELECT_CHAPTER;

  // Footnote support
  std::vector<FootnoteEntry> currentPageFootnotes;
  std::vector<PageLink> currentPageLinks;
  int currentPageLinkMarginLeft = 0;
  int currentPageLinkMarginTop = 0;

  // Back/Forward over jumps (contents, links, go to %, bookmarks, chapter skips),
  // saved to history.bin on every change. The Back button returns from a followed link.
  NavHistory history;
  NavHistory::Position currentNavPosition() const;
  // Call before a jump moves the reader.
  void recordJump(bool link = false);
  // A run of chapter skips (arrows, scrub, long press, remote) is one jump: only the first records.
  // A page turn, another jump or closing the toolbar ends the run.
  void recordChapterSkip();
  bool chapterSkipRun = false;
  // The Back button and Footnotes shortcuts return from a followed link.
  bool linkReturnAvailable() const;
  // Back (or Forward) can move: there is a target and the reader is not past the last page.
  bool historyAvailable(bool back) const;
  void historyBack();
  void historyForward();
  void goToNavPosition(const NavHistory::Position& target);
  // Caller holds the render lock. Same chapter: the page holding offset; otherwise loads spine there.
  void moveToTextOffset(int spine, uint32_t offset, int fallbackPage);
  void saveHistory() const;

  uint16_t buildViewportWidth = 0;
  uint16_t buildViewportHeight = 0;
  bool partialRebuildStartFailed = false;

  int lastSavedSpineIndex = -1;
  int lastSavedPage = -1;
  int lastSavedPageCount = -1;
  // Chapter title shown in the status bar, cached per spine item.
  mutable int statusTitleSpine = -1;
  mutable std::string statusTitle;

  static constexpr int BUILD_PAGES_PER_CHUNK = 8;
  static constexpr int BACKGROUND_BUILD_PAGES_PER_TICK = 2;
  static constexpr size_t BACKGROUND_BUILD_MIN_FREE_HEAP = 32 * 1024;
  static constexpr size_t BACKGROUND_BUILD_MIN_MAX_ALLOC = 16 * 1024;
  // Requires the render lock; heap admission is checked separately by the build tick.
  bool backgroundBuildWanted() const;
  bool buildTickHeapGate();
  bool buildHeapPaused = false;
  // One bounded build step on the loop task, in a frame whose input did nothing. Lays out about
  // BACKGROUND_BUILD_PAGES_PER_TICK pages (one 1 KB parse step may add more) and hands the loop
  // back as soon as a button is down, so a short press is seen before more pages are built.
  // Returns true if a repaint was requested (caller should skip idle prewarm for this frame).
  bool backgroundBuildTick();
  // Scans the next pages' glyphs into the font cache. False when it did nothing.
  bool idlePrewarmTick();
  void queueManualTurn(bool forward, bool touch, bool remote);
  void turnQueuedPage();
  // Overlays, child screens and jumps drop the queued turns.
  void clearQueuedTurns();
  bool anyButtonPressed() const;
  // A background build failed in this spine. The error would likely recur, so from then on the
  // spine is built only as far as the reader goes; pages from earlier build steps stay readable.
  int backgroundBuildFailedSpine = -1;
  // Bluetooth page turner: every chapter build stops the radio until the chapter is built and its
  // page is shown. False: the radio still holds or is taking the heap, and the build must not run.
  std::atomic<bool> radioReleasedForBuild{false};
  bool makeRoomForChapterBuild();
  static constexpr uint32_t BUILD_ROOM_WAIT_MS = 5000;
  static constexpr uint32_t BUILD_ROOM_STEP_MS = 50;
  bool inputOverPage() const override { return overlay != Overlay::None || ReaderActivity::inputOverPage(); }
  // "Connecting Bluetooth…" or "Bluetooth failed" in place of the status bar title.
  mutable LinkNoteTitle linkNoteTitle;
  static constexpr size_t RENDER_MIN_FREE_HEAP = 24 * 1024;
  static constexpr int PARTIAL_REBUILD_START_MARGIN = 15;
  static constexpr int BUILD_POPUP_PAGE_THRESHOLD = 20;
  static constexpr size_t BUILD_POPUP_BYTE_THRESHOLD = 96 * 1024;
  static constexpr unsigned long BUILD_POPUP_DEADLINE_MS = 1000;
  bool buildPopupPending = false;
  void showBuildPopup(GfxRenderer& renderer, int& pagesUntilFullRefresh);
  bool applyDeferredReposition();
  void clearDeferredReposition();
  bool pageTurnLocked(bool isForward);  // Caller holds RenderLock.
  void rememberCurrentContentOffset();
  bool saveProgress(int spineIndex, int currentPage, int pageCount);
  void jumpToPercent(int percent);
  void onReaderMenuConfirm(EpubReaderMenuActivity::MenuAction action);
  int currentTocIndex() const;
  // Live section position, or the values cached before a child screen
  // released the section.
  ChapterPosition chapterPosition() const;
  int bookPercentFor(const ChapterPosition& position) const;
  void openReaderMenu();
  // Toolbar reader menu (see Overlay above).
  bool usesToolbarMenu() const;
  // Toolbar tool index -> its panel.
  static Overlay toolOverlay(const int tool) {
    return tool == 0 ? Overlay::Contents : (tool == 1 ? Overlay::Text : Overlay::More);
  }
  // Overlay closed; ends a run of chapter skips.
  void clearOverlay();
  // Sets up the overlay state for target, paints nothing. Returns the overlay it replaced.
  Overlay setOverlayState(Overlay target);
  // Clears the overlay state, paints nothing.
  void dropOverlayState();
  // refresh = false: paint the chrome only (the light panel's refresh shows it).
  void openOverlay(Overlay target, bool refresh = true);
  void closeOverlayToPage();
  // Toolbar history button: closes the overlay, then goes back (or forward).
  void toolbarHistory(bool back);
  // Next toolbar focus to the left (-1) or right (+1), in the order the buttons are drawn.
  int steppedToolFocus(int direction) const;
  // Toolbar chapter jumps (buttons, scrub); the overlay stays up.
  void jumpToSpine(int target);
  int scrubSpine(int permille) const;
  void onLightPanelWithMenuClosed(const ActivityResult& result);
  void discardOverlayPage();
  void handleOverlayInput();
  void renderOverlay();
  std::string currentChapterTitle() const;
  // Text panel rows (font, size, line spacing, alignment, focus reading).
  std::string textRowName(int row) const;
  std::string textRowValue(int row) const;
  void showTextRowPopup(int row);
  // Persist + re-paginate + re-render under the open panel (live preview).
  void applyTextSettingLive();
  void paintOverlayPopup();
  // Persist the reader text settings, (re)load the selected SD font, and
  // re-paginate the current chapter so changes apply without re-opening the book.
  void applyReaderTextSettings();
  // More panel rows.
  void buildMoreActions();
  std::string moreRowName(int row) const;
  std::string moreRowValue(int row) const;
  void activateMoreRow(int row);
  void openFootnoteSelect(bool reopenMenuOnCancel);
  void openDictionaryWordSelect();
  // preselect: open with this selection and the Clip/Bookmark actions shown.
  void startClipSelection(int initialX = -1, int initialY = -1,
                          ClipSelectionActivity::Mode mode = ClipSelectionActivity::Mode::Clip,
                          const ClipSelectionActivity::Selection* preselect = nullptr);
  int clippingAtPoint(const Page& page, int x, int y) const;
  void openClippings();
  void applyProgressChange(const ProgressChangeResult& progress);
  bool launchKOReaderSync();
  unsigned long confirmLongPressThreshold() const;
  void toggleAutoPageTurn(uint8_t selectedPageTurnOption);
  void loadCachedBookmarks();
  void addBookmark();
  void updateBookmarkFlag();

  void navigateToHref(const std::string& href, bool savePosition = false);

  // Status-bar clock: a new minute triggers a quiet repaint of the page on screen.
  // It redraws the whole B/W page (status bar included) and pushes one FAST
  // refresh: no gray pass, no refresh-cycle step, no reading-session update.
  // Minute of day the last status bar drew, -1 = no clock drawn.
  mutable int clockMinuteShown = -1;
  // The page last drawn by a full render, to tell that it is still the one on screen.
  int shownSpine = -1;
  int shownPage = -1;
  uint32_t shownVisit = 0;
  // A popup drawn once over the page (save-progress error) stays on the glass
  // until the next full render; a quiet repaint would erase it.
  bool popupOnGlass = false;
  // Loop -> render task: the next render is a quiet repaint. Any other
  // requestUpdate() cancels it, and fullRenderPending blocks it until that render ran.
  std::atomic<bool> quietRepaintRequested{false};
  std::atomic<bool> fullRenderPending{false};
  // Set by render() for the quiet repaint in progress; read by renderBook()/renderContents().
  bool quietRepaintPass = false;
  // Same, for the loop task: a remote turn arriving now is queued, not refused.
  std::atomic<bool> quietRepaintRunning{false};
  // Loop -> render task: the next render paints the page (and an open toolbar)
  // into the frame without a refresh, for the light panel to draw over.
  std::atomic<bool> paintOnlyRequested{false};
  // Set by render() for that render; read by renderBook()/renderContents().
  bool paintOnlyPass = false;
  // withToolbar: open the toolbar for that paint. cleanRefresh: the next
  // refresh (the light panel's) is HALF, for a page that changed under it.
  void paintPageWithoutRefresh(bool withToolbar, bool cleanRefresh);
  bool pageStillShown() const;
  // Anything drawn over the page that a quiet repaint would erase or paint under.
  bool pageObscured() const;
  // Repaints the page on screen as described above, unless a render is due or the page is covered.
  void requestQuietRepaint();
  void requestClockRepaint();
  bool queueRemoteTurn(bool forward) override;

  void renderContents(std::unique_ptr<Page> page, int orientedMarginTop, int orientedMarginRight,
                      int orientedMarginBottom, int orientedMarginLeft);
  bool drawClippingHighlights(const Page& page, int fontId, int orientedMarginTop, int orientedMarginLeft) const;
  // Book position in paper pages, "p. 212/380", in the bottom-left corner of the status bar.
  PaperPages paperPages;
  bool showsBookPosition() const;
  // Counts the next spine item for paperPages in an idle loop frame; repaints once the count is done.
  void paperPagesTick();
  // Render task: tells the reading stats which page reached the panel.
  void recordPageShown();
  void renderStatusBar() const;
  void applyOrientation(uint8_t orientation);
  void applyInitialOrientation() override;
  // The orientation the current layout was built for. The control center's
  // orientation tile can move SETTINGS.orientation while this reader sits on
  // the activity stack, and Pop restores it without onEnter(), so the drift has
  // to be noticed here rather than assumed away.
  uint8_t appliedOrientation = 0;

  // Modal shown when a protected book refuses to open (loan expired /
  // date unverified); OK exits, "Sync time" (when offered) verifies the
  // clock over Wi-Fi and reopens the book.
  OptionPopup loadFailurePopup;
  // Protection error captured by loadBook() for handleLoadFailure(); the
  // failed Epub itself does not outlive loadBook().
  std::string loadProtectionError;

  bool usesBookSettings() const override { return true; }
  bool loadBook() override;
  bool handleLoadFailure() override;
  // Wi-Fi join + SNTP for a loan whose date could not be verified, then a
  // clean re-open of the book.
  void beginLoanTimeSync();
  std::string getBookTitle() const override { return epub ? epub->getTitle() : ""; }
  std::string getBookAuthor() const override { return epub ? epub->getAuthor() : ""; }
  std::string getBookThumbBmpPath() const override { return epub ? epub->getThumbBmpPath() : ""; }
  int getProgressBasisPoints() const override;
  void renderBook() override;
  void onEndOfBookRendered() override;

 public:
  explicit EpubReaderActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string bookPath,
                              bool allowFastInitialRefresh)
      : ReaderActivity("EpubReader", renderer, mappedInput, std::move(bookPath), allowFastInitialRefresh) {}
  ~EpubReaderActivity() override;

  void loop() override;
  void prepareForSleep() override;
  void render(RenderLock&& lock) override;
  void requestUpdate(bool immediate = false) override;

  bool pageTurn(bool isForward) override;
  bool undoRecentButtonPageTurn(unsigned long windowMs) override;
  void paintUnderLightPanel() override;
  bool openLightPanelWithMenu(bool pageTurnUndone) override;
  bool startDictionaryLookup() override;
  bool skipPages(int amount) override;
  bool remoteShortcut(bool readerMenu) override;
  bool isAtEndOfBook() const override;
  void onReturnFromEndOfBook() override;

  bool skipLoopDelay() override;

  ScreenshotInfo getScreenshotInfo() const override;
  CrossPointPosition getCurrentPosition() const;
};
