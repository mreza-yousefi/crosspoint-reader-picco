#pragma once

#include <ArduinoJson.h>
#include <SdCardFontRegistry.h>
#include <VectorFontSupport.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "TextSettingsPreview.h"
#include "activities/UiTabListActivity.h"
#include "components/OptionPopup.h"
#include "components/themes/BaseTheme.h"

// Reader text settings with a shared live preview pane: tab bar
// (Font | Size | Layout | Style) is position 0 of the Up/Down nav ring, same
// idiom as SettingsActivity. Family/Size rows apply on Confirm; Layout/Style
// rows toggle or open an OptionPopup picker. (Tab::Family/Style are the enum
// names for the Font/Style tabs.)
class TextSettingsActivity final : public UiTabListActivity {
 public:
  enum class Tab : uint8_t { Family, Size, Layout, Style, Count };

  // bookSettingsPath: the open book's settings file; empty when opened from Settings.
  TextSettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const SdCardFontRegistry* registry,
                       Tab initialTab = Tab::Family, std::string bookSettingsPath = {});

  void onEnter() override;
  void onExit() override;
  void render(RenderLock&&) override;

 private:
  // Row indices per tab. enum class (not plain enum) so a LayoutRow can't be
  // silently confused with a StyleRow of equal value.
  enum class LayoutRow {
    LineSpacing,
    WordSpacing,
    CharacterSpacing,
    ParaSpacing,
    ParaIndentation,
    Alignment,
    ScreenMargin,
    ResetLayout,  // shown only with a book open; must stay last
    Count
  };
  enum class StyleRow {
    FocusReading,
    Hyphenation,
    EmbeddedStyle,
    AntiAliasing,
#if CROSSPOINT_VECTOR_FONTS
    PublisherFonts,  // option popup, not a checkbox
#endif
    Count
  };

  // --- UiTabListActivity contract ---
  int listCount() const override;
  int tabCount() const override { return static_cast<int>(Tab::Count); }
  int activeTab() const override { return static_cast<int>(tab_); }
  const char* tabLabel(int index) const override;
  void buildScreen(UiScreen& screen) override;
  void activateIndex(int index) override;
  void onTabAction(int index) override;
  void stepTab(int direction) override { switchTab(direction); }
  void drawChrome() override;
  void drawFooter() override;
  bool handleButtons() override;
  bool handleCustomInput() override;

  void applyFamily(int listIndex);
  void applySize(int listIndex);
  // Saves SETTINGS and, with a book open, the book's settings file.
  void saveSettings() const;
  void resetBookLayout();
  // Back: after a change to the defaults, asks which books get the changes.
  void leave();
  void readCurrentValues(JsonDocument& doc) const;
  void applyChangesToAllBooks();
  // Repopulates sizes_ (and currentSizeIndex_) from the active family's
  // installed point sizes. Call after any family change.
  void rebuildSizeList();
  void confirmLayoutRow(int row);
  void confirmStyleRow(int row);
  // Applies the row at the given list index for the active tab (Confirm and tap share this).
  void activateRow(int row);

  std::string layoutValueText(int row) const;
  bool styleRowChecked(int row) const;
  // Button-hint label for Confirm at the current ring position.
  const char* confirmLabelText() const;
  void switchTab(int direction = 1);

  // Row storage for the active tab: rowItems_ (label/actionValue) is
  // rebuilt only when the tab or its backing data changes (rebuildRowItems(),
  // called from onEnter()/onTabAction()/switchTab()); rowValues_ holds the
  // live per-row value text, refreshed every buildScreen() call by assigning
  // into the existing strings (no vector growth), so steady-state rendering
  // never allocates/frees row storage.
  std::vector<std::string> rowValues_;
  std::vector<freeink::ui::ListItem> rowItems_;
  void rebuildRowItems();

  struct FontEntry {
    std::string name;
    bool isBuiltin;
    uint8_t settingIndex;
  };

  struct SizeEntry {
    std::string name;  // the point size, rendered for display ("14 pt")
    uint8_t pointSize;
  };

  const SdCardFontRegistry* registry_;
  std::string bookSettingsPath_;
  bool editingDefaults_ = false;  // opened from Settings, no book open
  // Defaults only: the per-book values on entry, compared on Back (see leave()).
  JsonDocument entryValues_;
  bool applyPromptOpen_ = false;
  bool applyToAllBooks_ = false;
  bool sizeChosen_ = false;  // a size was picked this visit, not only snapped by a family change
  enum class StatusPopup : uint8_t { None, Applying, NotAllUpdated };
  std::atomic<StatusPopup> statusPopup_{StatusPopup::None};  // drawn by the render task
  OptionPopup optionPopup_;
  std::vector<FontEntry> fonts_;
  std::vector<SizeEntry> sizes_;
  textsettings::PreviewLayout previewLayout_;  // cached preview line layout; relaid only on setting/geometry change

  Tab tab_;
  int currentFamilyIndex_ = 0;
  int currentSizeIndex_ = 0;

  ThemeMetrics metrics_ = {};
  int afterHeader = 0;
  int previewHeight = 0;
};
