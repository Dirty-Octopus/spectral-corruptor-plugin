// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 Dirty Octopus

#include "PluginEditor.h"
#include "gui/EditorContent.h"

namespace {
constexpr int minWidth = 1040, minHeight = 780, maxWidth = 1680, maxHeight = 1200;
}

SpectralCrrptEditor::SpectralCrrptEditor (SpectralCrrptProcessor& p)
    : AudioProcessorEditor (&p), processorRef (p)
{
    // The editor is a thin shell: all UI lives in EditorContent.
    content = std::make_unique<scrr::gui::EditorContent> (processorRef);
    addAndMakeVisible (*content);

    setSize (content->getWidth(), content->getHeight());
    setResizable (true, true);
    applyUiScale();
    startTimerHz (10);
}

SpectralCrrptEditor::~SpectralCrrptEditor() { stopTimer(); }

void SpectralCrrptEditor::timerCallback()
{
    if (std::abs (uiScale - scrr::gui::UiScale::get() * .01) > .001) applyUiScale();
}

void SpectralCrrptEditor::applyUiScale()
{
    {
        // setResizeLimits can resize the editor before setSize applies the new scale.
        // Keep the original logical layout through both callbacks.
        const juce::ScopedValueSetter<bool> guard (applyingScale, true);
        uiScale = scrr::gui::UiScale::get() * .01;
        content->setTransform (juce::AffineTransform::scale ((float) uiScale));
        setResizeLimits (juce::roundToInt (minWidth * uiScale), juce::roundToInt (minHeight * uiScale),
                         juce::roundToInt (maxWidth * uiScale), juce::roundToInt (maxHeight * uiScale));
        setSize (juce::roundToInt (content->getWidth() * uiScale), juce::roundToInt (content->getHeight() * uiScale));
    }
    resized();
}

void SpectralCrrptEditor::paint (juce::Graphics& g)
{
    // Background handled by EditorContent; nothing here.
    juce::ignoreUnused (g);
}

void SpectralCrrptEditor::resized()
{
    if (! content || applyingScale) return;
    // Rounded pixels can represent several logical sizes below 100%. Preserve
    // each axis until a host or corner resize actually changes its pixel count.
    const auto logical = [this] (int pixels, int previous, int minimum, int maximum)
    {
        if (juce::roundToInt (previous * uiScale) == pixels) return previous;
        // Recover exact limits after a corner drag. At 26% the 1040 px minimum
        // becomes 270 px, which would otherwise round back to 1038 px.
        if (pixels <= juce::roundToInt (minimum * uiScale)) return minimum;
        if (pixels >= juce::roundToInt (maximum * uiScale)) return maximum;
        return juce::roundToInt (pixels / uiScale);
    };
    content->setSize (logical (getWidth(), content->getWidth(), minWidth, maxWidth),
                      logical (getHeight(), content->getHeight(), minHeight, maxHeight));
}
