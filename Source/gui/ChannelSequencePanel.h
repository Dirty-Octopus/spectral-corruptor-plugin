// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 Dirty Octopus

#pragma once
#include "Theme.h"
#include "../dsp/FrequencySplit.h"

namespace scrr::gui {
// Show one cycle of the saved pattern even when the current slice count is lower.
class ChannelSequenceButton : public juce::TextButton
{
public:
    ChannelSequenceButton() : juce::TextButton ("CH SEQUENCE") { setComponentID ("channel-sequence-button"); }
    const scrr::dsp::ChannelSequence& getSequence() const { return sequence; }
    void setSequence (const scrr::dsp::ChannelSequence& next)
    {
        sequence = next;
        juce::String digits;
        for (int i = 0; i < sequence.length; ++i) digits << sequence.channelForSlice (i) + 1;
        setTooltip (digits + "\n" + juce::String::fromUTF8 (PromptLanguage::get() == PromptLanguage::Language::chinese
            ? u8"编辑通道序列。频率切片从低到高循环分配给所选通道。"
            : "Edit the repeating channel order for frequency slices, from low to high."));
        repaint();
    }
    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        getLookAndFeel().drawButtonBackground (g, *this, Theme::panel(), over, down);
        Theme::text (g, getButtonText(), getLocalBounds().withTrimmedBottom (5), 14,
                     over || hasKeyboardFocus (false) ? Theme::white() : Theme::yellow(), true, juce::Justification::centred);
        const int width = getWidth() - 8;
        for (int i = 0; i < sequence.length; ++i)
        {
            const int left = i * width / sequence.length, right = (i + 1) * width / sequence.length;
            g.setColour (Theme::channelColour (sequence.channelForSlice (i)));
            g.fillRect (4 + left, getHeight() - 7, juce::jmax (1, right - left - 1), 4);
        }
    }
private:
    scrr::dsp::ChannelSequence sequence;
};

// Only Apply hands the draft to the processor. The preview follows the slice
// count without truncating steps when automation temporarily reduces it.
class ChannelSequencePanel : public juce::Component
{
public:
    ChannelSequencePanel()
    {
        setComponentID ("channel-sequence-panel");
        setFocusContainerType (FocusContainerType::keyboardFocusContainer);
        setWantsKeyboardFocus (true);
        setupSlider (length, 1, draft.maxLength, 1, draft.length);
        length.setTextBoxStyle (juce::Slider::TextBoxRight, false, 52, 30);
        length.setComponentID ("sequence-length");
        length.onValueChange = [this] { draft.length = (int) length.getValue(); syncDraft(); };
        for (int ch = 0; ch < 4; ++ch)
        {
            auto& button = brushes[(size_t) ch];
            button.setComponentID ("sequence-ch" + juce::String (ch + 1));
            button.setButtonText (juce::String (ch + 1));
            button.setTitle ("Channel " + juce::String (ch + 1));
            button.onClick = [this, ch] { selectChannel (ch); };
            addAndMakeVisible (button);
        }
        grid.setComponentID ("sequence-grid");
        input.setComponentID ("sequence-input");
        input.setInputRestrictions (draft.maxLength, "1234");
        input.setFont (Theme::font (17, true));
        input.setSelectAllWhenFocused (true);
        input.onTextChange = [this] { readInput(); };
        input.onReturnKey = [this] { commitDraft(); };
        input.onEscapeKey = [this] { setVisible (false); };
        reset.setComponentID ("sequence-reset");
        cancel.setComponentID ("sequence-cancel");
        apply.setComponentID ("sequence-apply");
        reset.onClick = [this] { draft = {}; syncDraft(); };
        cancel.onClick = [this] { setVisible (false); };
        apply.onClick = [this] { commitDraft(); };
        for (auto* c : std::initializer_list<juce::Component*> { &length, &grid, &input, &reset, &cancel, &apply })
            addAndMakeVisible (c);
    }

    std::function<void (const scrr::dsp::ChannelSequence&)> onApply;

    void open (const scrr::dsp::ChannelSequence& sequence, int activeSlices)
    {
        draft = sequence;
        setActiveSlices (activeSlices);
        brush = 0;
        refresh();
        syncDraft();
        setVisible (true);
        toFront (true);
        if (isShowing()) grabKeyboardFocus();
    }

    void refresh()
    {
        selectChannel (brush);
        input.setTextToShowWhenEmpty (txt ("Enter 1 to 64 digits using 1, 2, 3 or 4", u8"请输入 1 至 64 个数字，仅限 1、2、3、4"), Theme::dim());
        reset.setButtonText (txt ("RESET TO 1234", u8"重置为 1234"));
        cancel.setButtonText (txt ("CANCEL", u8"取消"));
        apply.setButtonText (txt ("APPLY", u8"应用"));
        apply.setColour (juce::TextButton::buttonColourId, Theme::yellow());
        apply.setColour (juce::TextButton::textColourOffId, Theme::black());
        repaint();
    }

    void setActiveSlices (int count)
    {
        count = juce::jlimit (1, draft.maxLength, count);
        if (count == slices) return;
        slices = count;
        repaint (panel().withTrimmedTop (444).withHeight (78));
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey) { setVisible (false); return true; }
        if (key == juce::KeyPress::returnKey) { commitDraft(); return true; }
        const auto digit = key.getTextCharacter();
        if (digit >= '1' && digit <= '4' && ! key.getModifiers().isAnyModifierKeyDown())
        { selectChannel ((int) digit - '1'); return true; }
        return false;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! panel().contains (e.getPosition())) setVisible (false);
    }

    void resized() override
    {
        const auto p = panel();
        const int x = p.getX() + 24, y = p.getY();
        length.setBounds (x + 104, y + 94, 262, 34);
        for (int ch = 0; ch < 4; ++ch)
            brushes[(size_t) ch].setBounds (x + 504 + ch * 92, y + 94, 84, 34);
        grid.setBounds (x, y + 166, 864, 224);
        input.setBounds (x + 130, y + 404, 734, 34);
        reset.setBounds (x, y + 538, 148, 34);
        cancel.setBounds (x + 612, y + 538, 118, 34);
        apply.setBounds (x + 742, y + 538, 122, 34);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (.72f));
        const auto p = panel();
        g.setColour (Theme::panel()); g.fillRect (p);
        g.setColour (Theme::yellow()); g.drawRect (p, 2); g.fillRect (p.withHeight (50));
        const int x = p.getX() + 24, y = p.getY();
        Theme::text (g, "CHANNEL SEQUENCE", { x, y, 500, 50 }, 25, Theme::black(), true);
        Theme::text (g, txt ("FREQUENCY SLICES  /  LOW TO HIGH", u8"频率切片  /  从低到高"),
                     { x + 504, y, 360, 50 }, 14, Theme::black(), true, juce::Justification::centredRight);
        Theme::text (g, txt ("Each step routes one slice. The sequence repeats from low to high. Use one step to send all slices to a single channel.",
                            u8"每步指定一个频率切片的通道，序列从低频到高频循环。长度设为 1 时，所有切片都分配到同一通道。"),
                     { x, y + 56, 864, 28 }, 15, Theme::white());
        Theme::text (g, txt ("LENGTH  1-64", u8"长度  1-64"), { x, y + 94, 104, 34 }, 14, Theme::yellow(), true);
        Theme::text (g, txt ("CHANNEL", u8"分配通道"), { x + 422, y + 94, 82, 34 }, 14, Theme::yellow(), true);
        Theme::text (g, txt ("Choose a channel above or press 1-4, then click or drag across the steps.",
                            u8"点击上方的通道或按数字键 1 至 4，然后在下方网格中点击或拖动分配通道。"),
                     { x, y + 134, 864, 28 }, 14, Theme::dim());
        Theme::text (g, txt ("TYPE OR PASTE", u8"输入或粘贴序列"), { x, y + 404, 130, 34 }, 14, Theme::white(), true);
        Theme::text (g, txt ("ROUTING PREVIEW", u8"分配预览"), { x, y + 450, 320, 26 }, 14, Theme::yellow(), true);
        const auto count = juce::String (slices) + txt (slices == 1 ? " SLICE" : " SLICES", u8" 个切片");
        Theme::text (g, count, { x + 564, y + 450, 300, 26 }, 14, Theme::white(), true, juce::Justification::centredRight);
        for (int i = 0; i < slices; ++i)
        {
            const auto ch = draft.channelForSlice (i);
            const auto colour = Theme::channelColour (ch);
            const int left = i * 864 / slices, right = (i + 1) * 864 / slices;
            const juce::Rectangle<int> band (x + left, y + 480, right - left - 1, 29);
            g.setColour (colour); g.fillRect (band);
            Theme::text (g, juce::String (ch + 1), band, 13, colour.contrasting(), true, juce::Justification::centred);
        }
        g.setColour (Theme::line()); g.fillRect (x, y + 523, 864, 1);
    }

private:
    struct Grid : juce::Component
    {
        explicit Grid (ChannelSequencePanel& p) : owner (p) {}
        void paint (juce::Graphics& g) override
        {
            for (int i = 0; i < owner.draft.maxLength; ++i)
            {
                const bool active = i < owner.draft.length;
                const auto ch = owner.draft.channels[(size_t) i];
                auto cell = juce::Rectangle<int> ((i % 16) * 54, (i / 16) * 56, 54, 56).reduced (2);
                g.setColour (active ? Theme::field() : Theme::black()); g.fillRect (cell);
                Theme::text (g, juce::String (i + 1).paddedLeft ('0', 2), cell.removeFromTop (21),
                             13, active ? Theme::white() : Theme::line(), true, juce::Justification::centred);
                if (! active) continue;
                const auto colour = Theme::channelColour (ch);
                g.setColour (colour); g.fillRect (cell);
                Theme::text (g, "CH " + juce::String (ch + 1), cell, 15, colour.contrasting(), true, juce::Justification::centred);
            }
        }
        void mouseDown (const juce::MouseEvent& e) override { last = -1; mouseDrag (e); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! getLocalBounds().contains (e.getPosition())) { last = -1; return; }
            const int step = (e.y / 56) * 16 + e.x / 54;
            if (step >= owner.draft.length || step == last) return;
            // Interpolate quick horizontal strokes, never wrap to another row.
            const int start = last >= 0 && last / 16 == step / 16 ? last : step;
            for (int i = juce::jmin (start, step); i <= juce::jmax (start, step); ++i)
                owner.draft.channels[(size_t) i] = owner.brush;
            last = step;
            owner.syncDraft();
        }
        ChannelSequencePanel& owner;
        int last { -1 };
    };

    static juce::String txt (const char* en, const char* zh)
    { return juce::String::fromUTF8 (PromptLanguage::get() == PromptLanguage::Language::chinese ? zh : en); }
    juce::Rectangle<int> panel() const { return getLocalBounds().withSizeKeepingCentre (912, 594); }
    void selectChannel (int channel)
    {
        brush = channel;
        for (int ch = 0; ch < 4; ++ch)
        {
            auto& b = brushes[(size_t) ch];
            const auto colour = Theme::channelColour (ch);
            b.setColour (juce::TextButton::buttonOnColourId, colour);
            b.setColour (juce::TextButton::textColourOnId, colour.contrasting());
            b.setColour (juce::TextButton::textColourOffId, colour.interpolatedWith (Theme::white(), .34f));
            b.setToggleState (ch == brush, juce::dontSendNotification);
        }
    }
    void syncDraft()
    {
        juce::String digits;
        for (int i = 0; i < draft.length; ++i) digits << draft.channels[(size_t) i] + 1;
        input.setText (digits, false);
        length.setValue (draft.length, juce::dontSendNotification);
        apply.setEnabled (true);
        repaint();
    }
    bool readInput()
    {
        const auto digits = input.getText();
        const bool valid = digits.isNotEmpty() && digits.length() <= draft.maxLength && digits.containsOnly ("1234");
        apply.setEnabled (valid);
        if (! valid) return false;
        draft.length = digits.length();
        for (int i = 0; i < draft.length; ++i) draft.channels[(size_t) i] = (int) digits[i] - '1';
        length.setValue (draft.length, juce::dontSendNotification);
        repaint();
        return true;
    }
    void commitDraft()
    {
        if (! isVisible() || ! readInput()) return;
        setVisible (false);
        if (onApply) onApply (draft);
    }

    scrr::dsp::ChannelSequence draft;
    int brush {}, slices { 1 };
    Grid grid { *this };
    std::array<juce::TextButton, 4> brushes;
    juce::Slider length;
    juce::TextEditor input;
    juce::TextButton reset, cancel, apply;
};
} // namespace scrr::gui
