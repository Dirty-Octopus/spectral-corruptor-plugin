// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 Dirty Octopus

#pragma once
#include "PromptLanguage.h"

namespace scrr::gui {
// Machine preference, independent of sound presets and host automation.
class UiScale
{
public:
    static constexpr int minimum = 25, maximum = 200;
    static int sanitise (int percent, int fallback = 100) noexcept
    { return percent >= minimum && percent <= maximum ? percent : fallback; }
    static int parse (juce::String text, int fallback = 100)
    {
        text = text.trim();
        if (text.endsWithChar ('%')) text = text.dropLastCharacters (1).trimEnd();
        if (text.isEmpty() || text.length() > 3 || ! text.containsOnly ("0123456789")) return fallback;
        return sanitise (text.getIntValue(), fallback);
    }
    static juce::File preferenceFile()
    { return PromptLanguage::preferenceFile().getSiblingFile ("scale.txt"); }
    static int read (const juce::File& file)
    { return file.getSize() <= 16 ? parse (file.loadFileAsString()) : 100; }
    static bool write (int percent, const juce::File& file)
    {
        if (sanitise (percent, 0) == 0 || file.getParentDirectory().createDirectory().failed()) return false;
        juce::TemporaryFile temporary (file);
        return temporary.getFile().replaceWithText (juce::String (percent))
            && temporary.overwriteTargetFileWithTemporary();
    }
    static int get() { return current().load(); }
    static void set (int percent) { current().store (sanitise (percent)); }
private:
    static std::atomic<int>& current()
    { static std::atomic<int> percent { read (preferenceFile()) }; return percent; }
};
}
