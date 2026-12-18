#pragma once

#include "WindowPlacement.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace chordsmith {

struct EditorLimits
{
    int minWidth = 0;
    int minHeight = 0;
};

// Top-level native window, expressed in the same y-down logical space as
// juce::Component::getScreenBounds and Displays::Display::userBounds.
struct NativeWindowSnapshot
{
    ScreenRect frame;
    ScreenRect titleBar;
    bool valid = false;
    bool leaveAlone = false;
    bool maximized = false;
};

// Visible work areas of the displays currently connected. Returns how many
// were written. Safe to call when no desktop is available; that yields 0.
int collectDisplayWorkAreas (WorkArea* dest, int capacity);

using EditorResizer = std::function<void (int width, int height, int minWidth, int minHeight)>;

// Shared by the platform readers. `readSnapshot` / `applyFrame` are the
// macOS, Windows, or desktop-window implementations.
void recoverUsing (juce::Component& editor,
                   EditorLimits limits,
                   float aspectRatio,
                   const EditorResizer& resizeEditor,
                   const std::function<NativeWindowSnapshot (juce::Component&)>& readSnapshot,
                   const std::function<void (juce::Component&, const NativeWindowSnapshot&, ScreenRect)>& applyFrame);

// Moves the host or standalone window that contains `editor` back onto a
// connected display when its title bar is off-screen, and shrinks it when it
// cannot fit the display it opened on. Embedded editors whose top-level window
// is the host's main frame are left untouched.
void recoverTopLevelWindow (juce::Component& editor,
                            EditorLimits limits,
                            float aspectRatio,
                            const EditorResizer& resizeEditor);

} // namespace chordsmith
