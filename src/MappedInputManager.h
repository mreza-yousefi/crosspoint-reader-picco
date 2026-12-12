#pragma once

#include <HalGPIO.h>

#include <array>

#include "util/HomeButtonInput.h"
#include "util/PowerButtonClickInput.h"
#include "util/PowerButtonInput.h"
#include "util/RemoteButtonInput.h"

class GfxRenderer;
namespace freeink {
namespace ui {
enum class ScreenEdge : uint8_t;
}
}  // namespace freeink

class MappedInputManager {
 public:
  enum class Button {
    Back,
    Confirm,
    Left,
    Right,
    Up,
    Down,
    Power,
    PageBack,
    PageForward,
    NavNext,
    NavPrevious,
    ScreenLeft,
    ScreenRight,
    ScreenUp,
    ScreenDown
  };
  enum class SwipeDir { None, Left, Right, Up, Down };

  struct Labels {
    const char* btn1;
    const char* btn2;
    const char* btn3;
    const char* btn4;
  };

  MappedInputManager(HalGPIO& gpio, const GfxRenderer& renderer) : gpio(gpio), renderer(renderer) {}

  // Blocking transfer loops pump physical input themselves. Defer configured
  // Home-key actions so the next main-loop pass can dispatch them, while the
  // current action remains available for immediate Home cancellation.
  void update(bool deferHomeButtonAction = false) const;
  bool powerSleepClick() const { return powerSleepFrame; }
  bool wasPowerSingleClick() const {
    return powerSingleClickFrame || (wasReleased(Button::Power) && wasShortPowerReleased());
  }
  void resetPowerButtonInput() const {
    powerButtonClickInput.reset();
    powerSingleClickFrame = false;
    powerSleepFrame = false;
    deferredPowerSleepFrame = false;
  }
  bool isPowerHeld() const {
#ifdef SIMULATOR
    return gpio.isPressed(HalGPIO::BTN_POWER);
#else
    return gpio.isPressed(HalGPIO::BTN_POWER) || gpio.isPowerButtonPhysicallyPressed();
#endif
  }
  void beginPowerInput(bool suppressHold, bool held) {
    powerButtonInput.begin(suppressHold, held);
    resetPowerButtonInput();
  }
  bool wasShortPowerReleased() const {
    // A hidden chord's release is never a click.
    if (chordMask & (1u << HalGPIO::BTN_POWER)) return false;
    return gpio.wasReleased(HalGPIO::BTN_POWER) && powerButtonInput.wasShortReleased();
  }
  bool powerSleepRequested() const { return powerButtonInput.shouldSleep(); }
  bool wasPowerReleaseConsumed() const { return powerButtonInput.wasReleaseConsumed(); }
  void consumePowerGesture() const {
    powerButtonInput.consume();
    resetPowerButtonInput();
  }
  bool suppressPowerAfterRestart() const { return isPowerHeld() && powerButtonInput.suppressesHold(); }
  bool injectRemoteClick(RemoteButton button);
  bool hasRemoteClick() const { return remoteInput.button != RemoteButton::None; }
  bool wasPressed(Button button) const;
  bool wasReleased(Button button) const;
  // One-shot threshold event while the button is down; consumes its release.
  bool wasLongPressed(Button button, unsigned long thresholdMs) const;
  bool consumeSuppressedRelease() const;
  bool isPressed(Button button) const;
  bool hasTouch() const;
  bool wasScreenTapped(int& x, int& y) const;
  // Immediate press edge for drag handles, without the row-selection dwell.
  bool wasScreenTouchPressed(int& x, int& y) const;
  bool wasScreenTouchDown(int& x, int& y) const;
  // One-shot long-press from the SDK touch classifier, fired WHILE the finger
  // is still down (stationary contact held past the SDK threshold). Consuming
  // it suppresses the remainder of the contact — its continued hold and its
  // release edge — so the ensuing finger lift can't also tap-dismiss the popup
  // the long-press opened. The SDK owns that latch and self-clears it once the
  // contact ends.
  bool wasScreenLongPress(int& x, int& y) const;
  // The same long-press without claiming it, for hit-tested holds: claim it
  // with suppressScreenTouch() only on a hit, so a hold on nothing still
  // releases as a tap.
  bool peekScreenLongPress(int& x, int& y) const;
  void suppressScreenTouch() const;
  bool isScreenTouchHeld(int& x, int& y) const;
  // Raw release edge, also true when the contact ended in a swipe or drag-off
  // (which wasScreenTapped never reports). InputSnapshot builders forward it
  // off-target so FreeInkUI routing clears its pressed-element state.
  bool wasScreenTouchReleased() const;

  // Combined touch interaction for a band of equal rows with caller-supplied
  // geometry — the shared hit-test for lists the theme helpers above do not
  // cover (custom row heights, option prompts, menus). Down = a held
  // tap-candidate is on a row (update the selection highlight); Tap = a tap
  // released on one (activate); Hold = withHold and a long-press on one (the
  // contact is claimed). rowHeight limits the hit to the top rowHeight px of
  // each step (0 = the full step, no gap band).
  enum class RowTouch : uint8_t { None, Down, Tap, Hold };
  RowTouch rowTouch(int& row, int top, int rowStep, int rowCount, int xStart = 0, int xEnd = INT32_MAX,
                    int rowHeight = 0, bool withHold = false) const;
  // Horizontal variant for side-by-side button pairs (confirmation prompts).
  RowTouch colTouch(int& col, int left, int colStep, int colCount, int yStart, int yEnd, int colWidth = 0,
                    bool withHold = false) const;
  // Confirm hold that opens a row's options (Home books, Library rows).
  static constexpr unsigned long ROW_HOLD_MS = 1000;

  SwipeDir wasSwipe(int* startX = nullptr, int* startY = nullptr) const;
  // Back = left-to-right swipe anchored at the left edge. Public so swipe-mode
  // page turns (reader) can exclude it from a plain SwipeDir::Right.
  bool wasBackGesture() const;
  // Home-key boards use a short Home-key tap to exit; their bottom-edge swipe
  // is intentionally unused. Other boards retain the bottom-edge Home gesture.
  // The reader menu remains on its existing top-edge gesture and middle tap.
  bool wasHomeGesture() const;
  // Configured one-frame action, independent of the gesture that triggered it.
  HomeButtonAction homeButtonAction() const { return homeAction; }
  void resetHomeButtonInput() const {
    homeButtonInput.reset();
    deferredHomeAction = HomeButtonAction::Ignore;
  }
  bool wasMenuGesture() const;
  // Bottom-edge up-swipe as the reader-menu gesture (SHOW_READER_MENU's Swipe
  // Up option). Only meaningful on home-key boards, where Home lives on the
  // key and the bottom edge is free; elsewhere the same swipe is the Home
  // gesture and this returns false.
  bool wasReaderMenuSwipeUp() const;
  // Top-edge down-swipe opens the control center on touch boards.
  // ActivityManager consumes it before activity input.
  bool wasLightPanelGesture() const;
  // Button chords, true on the frame the chord forms. While a chord is held
  // (until all its buttons are up) its buttons read as idle everywhere else.
  bool wasSideButtonChord() const { return chordFrame == Chord::UpDown; }  // Up + Down
  bool wasPowerUpChord() const { return chordFrame == Chord::PowerUp; }    // Power + Up
  bool isButtonChordHeld() const { return chordMask != 0; }
  // Hides the held buttons (bits of HalGPIO indices) until all are up, release frames included.
  void hideButtonsUntilReleased(const uint8_t gpioMask) const { chordMask |= gpioMask; }
  // Up held ~0.4 s under the touch lock (dictionary); the hold is then hidden.
  bool wasUpHold() const { return upHoldFrame; }
  // Down held ~0.2 s while the touch lock is overridden (lock again).
  bool wasDownHold() const { return downHoldFrame; }
  // Time since the last chord formed (work such as a refresh may run in between).
  unsigned long msSinceChordFormed() const { return millis() - chordFormedMs; }
  unsigned long getHeldTime() const;
  Labels mapLabels(const char* back, const char* confirm, const char* previous, const char* next) const;
  // Maps four screen-direction labels onto the two physical front-button roles
  // using the same live-orientation transform as ScreenLeft/Right/Up/Down.
  Labels mapDirectionalLabels(const char* back, const char* confirm, const char* left, const char* right,
                              const char* up, const char* down) const;
  // Raw front button indices from left to right on the device.
  static std::array<uint8_t, 4> frontButtonsInPhysicalOrder();
  // Returns the raw front button index that was pressed this frame (or -1 if none).
  int getPressedFrontButton() const;

  // True when the control axis is flipped relative to the physical buttons: always on touch boards,
  // or when button-only boards opt in, while the screen is currently INVERTED / LANDSCAPE_CCW.
  [[nodiscard]] bool isNavDirectionSwapped() const;

 private:
  HalGPIO& gpio;
  // Logical-to-physical button mapping depends on what the user is actually looking at: when the
  // screen is rendered rotated, the directional buttons must flip to match. The renderer is the only
  // authority on the *live* orientation (the reader rotates it and restores portrait on exit), so we
  // read it here instead of CrossPointSettings.orientation, which is just the persisted reader
  // preference and stays "rotated" even while portrait UI like home/settings is on screen.
  const GfxRenderer& renderer;

  Button mapScreenDirection(Button button) const;
  bool areSidePageButtonsSwapped() const;
  Labels mapFrontLabels(const char* back, const char* confirm, const char* left, const char* right) const;
  bool mapButton(Button button, bool (HalGPIO::*fn)(uint8_t) const) const;
  bool readRaw(bool (HalGPIO::*fn)(uint8_t) const, uint8_t index) const;
  // SDK edge classification (fui::edgeSwipe) + the shared decode/held-time
  // bookkeeping; the wrappers below give each edge its board meaning.
  bool wasEdgeSwipe(freeink::ui::ScreenEdge edge) const;
  bool wasTopEdgeDownSwipe() const;
  bool wasBottomEdgeUpSwipe() const;
  // Fetch the pending swipe (if any) and map both endpoints to logical screen coords
  bool decodeSwipe(int& sx, int& sy, int& ex, int& ey) const;
#if FREEINK_CAP_TOUCH
  bool wasPowerConfirmClick() const;
#endif
  void rememberTouchHeldTime() const;
  void suppressNextRelease(Button button) const;

  mutable RemoteButtonInput remoteInput;
  mutable HomeButtonInput homeButtonInput;
  mutable PowerButtonInput powerButtonInput;
  mutable PowerButtonClickInput powerButtonClickInput;
  mutable bool powerSingleClickFrame = false;
  mutable bool powerSleepFrame = false;
  mutable bool deferredPowerSleepFrame = false;
  mutable HomeButtonAction homeAction = HomeButtonAction::Ignore;
  mutable HomeButtonAction deferredHomeAction = HomeButtonAction::Ignore;
  mutable bool touchHeldOverrideValid = false;
  mutable unsigned long touchHeldOverrideMs = 0;
  mutable unsigned long touchHeldOverrideAt = 0;
  mutable uint16_t longPressFiredButtons = 0;
  mutable uint16_t suppressedReleaseButtons = 0;
  enum class Chord : uint8_t { None, UpDown, PowerUp };
  void updateButtonChords() const;
  mutable uint8_t chordMask = 0;  // raw button bits hidden while a chord is held
  mutable Chord chordFrame = Chord::None;
  mutable unsigned long chordFormedMs = 0;
  static constexpr unsigned long UP_HOLD_LOOKUP_MS = 400;
  static constexpr unsigned long DOWN_HOLD_LOCK_MS = 200;
  mutable unsigned long upPressedAt = 0;
  mutable bool upHoldFrame = false;
  mutable bool hideUpPressFrame = false;    // locked Up press, held back
  mutable bool replayUpPressFrame = false;  // that press, replayed at release
  mutable unsigned long downPressedAt = 0;
  mutable bool downHoldFrame = false;
  mutable bool hideDownPressFrame = false;
  mutable bool replayDownPressFrame = false;
};
