// SPDX-License-Identifier: MPL-2.0
// Copyright (c) 2026 Dirty Octopus

#pragma once

TEST_CASE ("UI scale accepts typed percentages, rejects invalid edits and honours Escape")
{
    using Scale = scrr::gui::UiScale;
    struct Restore { int original; ~Restore() { Scale::set (original); } } restore { Scale::get() };
    const auto directory = juce::File::getCurrentWorkingDirectory().getNonexistentChildFile ("typed-scale", "");
    struct Cleanup { juce::File path; ~Cleanup() { path.deleteRecursively(); } } cleanup { directory };
    const auto file = directory.getChildFile ("scale.txt");
    for (int p = 25; p <= 200; ++p)
        REQUIRE (Scale::parse (juce::String (p) + "%", 0) == p);
    Scale::set (100);
    scrr::gui::SettingsPanel settings (directory.getChildFile ("language.txt"));
    settings.setSize (600, 620);
    auto* choices = dynamic_cast<juce::ComboBox*> (findID (settings, "ui-scale"));
    REQUIRE (choices && choices->isTextEditable());
    REQUIRE (choices->getText() == "100%");
    choices->setText (" 87 % ", juce::sendNotificationSync);
    REQUIRE (choices->getSelectedId() == 0);
    REQUIRE (choices->getText() == "87%");
    REQUIRE (Scale::read (file) == 87);
    for (const auto* input : { "", "24", "201%", "125.5", "2e2", "79%%", "82x", "-70" })
    {
        choices->setText (input, juce::sendNotificationSync);
        REQUIRE (choices->getText() == "87%");
        REQUIRE (Scale::get() == 87);
        REQUIRE (Scale::read (file) == 87);
    }
    if (juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() == nullptr) return;
    settings.addToDesktop (0); settings.setVisible (true); settings.toFront (true); pump();
    auto* label = dynamic_cast<juce::Label*> (choices->getChildComponent (0)); REQUIRE (label);
    choices->showEditor();
    auto* field = label->getCurrentTextEditor(); REQUIRE (field);
    field->setText ("142", false);
    Scale::set (93); settings.tick(); // Another instance changed scale during the edit.
    REQUIRE (label->getCurrentTextEditor() == field);
    REQUIRE (field->getText() == "142");
    field->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    REQUIRE (waitForUI ([&] { return ! label->isBeingEdited(); }));
    settings.tick();
    REQUIRE (choices->getText() == "93%");
    REQUIRE (Scale::get() == 93);
    REQUIRE (Scale::read (file) == 87);
    choices->showEditor();
    field = label->getCurrentTextEditor(); REQUIRE (field);
    field->setText ("119", false);
    field->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
    REQUIRE (waitForUI ([&] { return Scale::get() == 119; }));
    REQUIRE (choices->getText() == "119%");
    REQUIRE (Scale::read (file) == 119);
}

TEST_CASE ("UI scale round trips preserve custom window dimensions and exact resize limits")
{
    using Scale = scrr::gui::UiScale;
    struct Restore { int original; ~Restore() { Scale::set (original); } } restore { Scale::get() };
    Scale::set (100);
    auto p = testProcessor();
    const auto state = p->copyPresetState().toXmlString();
    auto editor = std::unique_ptr<juce::AudioProcessorEditor> (p->createEditor());
    editor->setSize (1191, 829);
    auto* content = editor->getChildComponent (0); REQUIRE (content);
    for (int percent : { 26, 137, 33, 199, 100, 26 })
    {
        Scale::set (percent);
        REQUIRE (waitForUI ([&] { return editor->getWidth() == juce::roundToInt (1191 * percent * .01); }));
        REQUIRE (editor->getHeight() == juce::roundToInt (829 * percent * .01));
        REQUIRE (content->getWidth() == 1191 && content->getHeight() == 829);
    }
    auto* limits = editor->getConstrainer(); REQUIRE (limits);
    editor->setSize (editor->getWidth(), limits->getMinimumHeight());
    REQUIRE (content->getWidth() == 1191 && content->getHeight() == 780);
    editor->setSize (limits->getMinimumWidth(), limits->getMinimumHeight());
    REQUIRE (content->getWidth() == 1040 && content->getHeight() == 780);
    editor->setSize (limits->getMaximumWidth(), limits->getMaximumHeight());
    REQUIRE (content->getWidth() == 1680 && content->getHeight() == 1200);
    Scale::set (100);
    REQUIRE (waitForUI ([&] { return editor->getWidth() == 1680 && editor->getHeight() == 1200; }));
    REQUIRE (p->copyPresetState().toXmlString() == state);
}

TEST_CASE ("Update worker ownership survives editor closure and ends with the last processor")
{
    std::weak_ptr<scrr::updates::UpdateService> weak;
    auto first = testProcessor();
    {
        auto editor = std::unique_ptr<juce::AudioProcessorEditor> (first->createEditor());
        weak = first->getUpdateService();
    }
    REQUIRE (! weak.expired());
    auto second = testProcessor();
    REQUIRE (second->getUpdateService() == weak.lock());
    first.reset();
    REQUIRE (! weak.expired());
    second.reset();
    REQUIRE (weak.expired());
}

TEST_CASE ("Update versions compare numerically and reject unstable or malformed tags")
{
    using Service = scrr::updates::UpdateService;
    REQUIRE (Service::compareVersions ("v0.2.0", "0.1.12") > 0);
    REQUIRE (Service::compareVersions ("v1.10.0", "1.9.99") > 0);
    REQUIRE (Service::compareVersions ("v0.2.0", "0.2.0") == 0);
    REQUIRE (Service::compareVersions ("0.1.2", "0.2.0") < 0);
    REQUIRE (Service::compareVersions ("v999.0.0-rc1", "0.2.0") == 0);
    REQUIRE (Service::compareVersions ("garbage", "0.2.0") == 0);
    REQUIRE (Service::trustedAsset ("https://github.com/Dirty-Octopus/spectral-corruptor-plugin/releases/download/v0.2.0/SpectralCorruptor-macOS.pkg"));
    REQUIRE (! Service::trustedAsset ("https://github.com.example.org/Dirty-Octopus/spectral-corruptor-plugin/releases/download/v1/x.pkg"));
    REQUIRE (! Service::trustedAsset ("https://github.com/Dirty-Octopus/spectral-corruptor-plugin/releases/download/../../evil"));
    REQUIRE (! Service::trustedAsset ("http://github.com/Dirty-Octopus/spectral-corruptor-plugin/releases/download/v1/x.pkg"));
    Service updater;
    REQUIRE (! updater.schedule (false)); REQUIRE (! updater.schedule (true));
    REQUIRE (updater.snapshot().state != Service::State::scheduled);
}

TEST_CASE ("Named colour profiles validate HEX, persist and restore the factory palette")
{
    using Profiles = scrr::gui::ThemeProfiles;
    auto& profiles = Profiles::get(); const auto original = profiles.selected();
    juce::uint32 colour {};
    REQUIRE (Profiles::parse ("#aBc123", colour)); REQUIRE (colour == 0xffabc123u);
    REQUIRE (! Profiles::parse ("#FFGG00", colour)); REQUIRE (! Profiles::parse ("123", colour)); REQUIRE (! Profiles::parse ("FF000000", colour));
    REQUIRE (! Profiles::parse ("##AABBCC", colour));
    auto values = Profiles::defaults(); values[7] = 0xff112233u; values[8] = 0xffddeeffu;
    REQUIRE (profiles.save ("Regression profile", values)); REQUIRE (profiles.selected() == "Regression profile");
    REQUIRE (profiles.values()[7] == 0xff112233u); REQUIRE (Profiles::file().existsAsFile());
    REQUIRE (profiles.select ("Default")); REQUIRE (profiles.values() == Profiles::defaults());
    REQUIRE (profiles.select ("Regression profile")); REQUIRE (profiles.values() == values);
    REQUIRE (! profiles.save ("Default", values)); REQUIRE (! profiles.save ("", values));
    REQUIRE (profiles.select (original));
}

TEST_CASE ("Colour saves preserve profiles written by another host and settings track shared changes")
{
    using Profiles = scrr::gui::ThemeProfiles;
    auto& profiles = Profiles::get(); REQUIRE (profiles.select ("Default"));
    auto disk = juce::JSON::parse (Profiles::file());
    auto entries = disk["profiles"]; juce::Array<juce::var> colours;
    for (auto value : Profiles::defaults()) colours.add (juce::String::toHexString ((int) (value & 0xffffffu)).paddedLeft ('0', 6));
    entries.getDynamicObject()->setProperty ("Other host", colours);
    REQUIRE (Profiles::file().replaceWithText (juce::JSON::toString (disk)));
    auto values = Profiles::defaults(); values[0] = 0xff123456u;
    REQUIRE (profiles.save ("Local host", values)); REQUIRE (profiles.names().contains ("Other host"));
    scrr::gui::SettingsPanel panel; panel.setVisible (true); panel.showPage (1);
    auto* field = dynamic_cast<juce::TextEditor*> (findID (panel, "colour-0")); REQUIRE (field);
    REQUIRE (field->getText() == "#123456");
    values[0] = 0xffaabbccu; REQUIRE (profiles.save ("Other selection", values)); panel.tick();
    REQUIRE (field->getText() == "#AABBCC");
    field->setText ("#112233", true); pump();
    REQUIRE (profiles.select ("Default")); panel.tick();
    REQUIRE (field->getText() == "#112233");
    panel.setVisible (false); values[0] = 0xff765432u; REQUIRE (profiles.save ("External edit", values)); panel.tick();
    REQUIRE (field->getText() == "#765432"); REQUIRE (profiles.select ("Default"));
}

TEST_CASE ("Update helper waits for its initiating host after registration removal and obeys cancellation")
{
    const auto directory = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile (juce::String::fromUTF8 (u8"spectral update ' 中文 cancellation"), "", false);
    REQUIRE (directory.createDirectory().wasOk());
    const auto registry = directory.getChildFile ("hosts"); REQUIRE (registry.createDirectory().wasOk());
    const auto marker = registry.getChildFile ("self.pid"); REQUIRE (marker.replaceWithText (juce::String (scrr::updates::processId())));
    const auto cancel = directory.getChildFile ("cancel"); const auto installer = directory.getChildFile ("not an installer");
    REQUIRE (installer.replaceWithText ("Test payload must never execute."));
    const auto content = scrr::updates::UpdateService::installScript (scrr::updates::processId(), registry, cancel, installer, "invalid-checksum");
   #if JUCE_WINDOWS
    auto script = directory.getChildFile ("wait.ps1");
    juce::StringArray command { "powershell.exe", "-NoProfile", "-NonInteractive", "-ExecutionPolicy", "Bypass", "-File", script.getFullPathName() };
   #else
    auto script = directory.getChildFile ("wait.sh");
    juce::StringArray command { "/bin/sh", script.getFullPathName() };
   #endif
    REQUIRE (scrr::updates::UpdateService::writeInstallScript (script, content));
    juce::ChildProcess helper;
    struct HelperCleanup
    {
        juce::ChildProcess& process;
        juce::File job, cancellation;
        const char* phase { "startup" };
        bool passed {};
        ~HelperCleanup()
        {
            bool forced = false;
            if (process.isRunning())
            {
                cancellation.replaceWithText ("cancel");
                if (! process.waitForProcessToFinish (5000))
                {
                    forced = true; process.kill(); process.waitForProcessToFinish (2000);
                }
            }
            if (! passed)
            {
                std::cerr << "[UPDATE HELPER] phase=" << phase << " directory=" << job.getFullPathName()
                          << " running=" << process.isRunning() << " exit=" << process.getExitCode()
                          << " forced-test-child-cleanup=" << forced
                          << "\n[UPDATE HELPER STARTED]\n" << job.getChildFile ("started").loadFileAsString()
                          << "\n[UPDATE HELPER SEEN HOSTS]\n" << job.getChildFile ("seen-hosts.txt").loadFileAsString()
                          << "\n[UPDATE HELPER RESULT]\n" << job.getChildFile ("result.txt").loadFileAsString() << '\n';
                // Never block reading a still-running process or descendants
                // of a forcibly stopped shell. Leave its job for diagnostics.
                if (! process.isRunning() && ! forced)
                    std::cerr << "[UPDATE HELPER OUTPUT]\n" << process.readAllProcessOutput() << '\n';
            }
        }
    } cleanup { helper, directory, cancel };
    REQUIRE (helper.start (command));
    // Process creation is not script readiness. In particular, a cold Windows
    // PowerShell may still be starting/autoloading its first cmdlets. Wait for
    // the production acknowledgements before timing the cancellation contract.
    const auto startupDeadline = juce::Time::getMillisecondCounterHiRes() + 30000.0;
    const auto origin = juce::String (scrr::updates::processId());
    bool ready = false;
    do
    {
        if (directory.getChildFile ("started").existsAsFile())
            for (const auto& line : juce::StringArray::fromLines (directory.getChildFile ("seen-hosts.txt").loadFileAsString()))
                if (line.trim() == origin || line.trim().startsWith (origin + " ")) { ready = true; break; }
        if (ready || ! helper.isRunning()) break;
        juce::Thread::sleep (20);
    } while (juce::Time::getMillisecondCounterHiRes() < startupDeadline);
    REQUIRE (ready); REQUIRE (helper.isRunning());
    cleanup.phase = "host retention";
    REQUIRE (marker.deleteFile());
    // Cross an entire two-second host poll after removing the registration.
    REQUIRE (! helper.waitForProcessToFinish (2250));
    REQUIRE (! directory.getChildFile ("result.txt").existsAsFile());
    cleanup.phase = "cancellation";
    REQUIRE (cancel.replaceWithText ("cancel")); REQUIRE (helper.waitForProcessToFinish (5000));
    REQUIRE (helper.getExitCode() == 0);
    REQUIRE (directory.getChildFile ("result.txt").loadFileAsString().trim() == "Cancelled");
    cleanup.phase = "directory cleanup";
    REQUIRE (directory.deleteRecursively());
    cleanup.passed = true;
}

TEST_CASE ("Update helper blocks a modified installer before elevation or execution")
{
    auto directory = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile (juce::String::fromUTF8 (u8"spectral update 中文 integrity"), "", false);
    REQUIRE (directory.createDirectory().wasOk()); auto registry=directory.getChildFile("hosts");REQUIRE(registry.createDirectory().wasOk());
    auto installer=directory.getChildFile("fake installer");REQUIRE(installer.replaceWithText("initial"));
    const auto expected=juce::SHA256(installer).toHexString().toLowerCase();REQUIRE(installer.replaceWithText("tampered"));
    auto content=scrr::updates::UpdateService::installScript(2147483647,registry,directory.getChildFile("cancel"),installer,expected);
   #if JUCE_WINDOWS
    // WinPS 5.1 may inherit a Core-only module path through a native parent.
    // The safety check must work even when the optional hash cmdlet cannot load.
    content = content.replace ("$ErrorActionPreference='Stop'\n",
        "$ErrorActionPreference='Stop'\nfunction Get-FileHash { throw 'Hash cmdlet unavailable in inherited module environment.' }\n");
    auto script=directory.getChildFile("integrity.ps1");juce::StringArray command{"powershell.exe","-NoProfile","-NonInteractive","-ExecutionPolicy","Bypass","-File",script.getFullPathName()};
   #else
    auto script=directory.getChildFile("integrity.sh");juce::StringArray command{"/bin/sh",script.getFullPathName()};
   #endif
    REQUIRE(scrr::updates::UpdateService::writeInstallScript(script, content));juce::ChildProcess helper;REQUIRE(helper.start(command));REQUIRE(helper.waitForProcessToFinish(5000));
    const auto result = directory.getChildFile ("result.txt").loadFileAsString();
    const auto output = helper.readAllProcessOutput();
    if (helper.getExitCode() == 0 || ! result.containsIgnoreCase ("checksum"))
        std::cerr << "[UPDATE HELPER] exit=" << helper.getExitCode() << " directory=" << directory.getFullPathName()
                  << "\n[UPDATE HELPER OUTPUT]\n" << output << "\n[UPDATE HELPER RESULT]\n" << result << '\n';
    REQUIRE(helper.getExitCode()!=0);REQUIRE(result.containsIgnoreCase("checksum"));
    REQUIRE(directory.deleteRecursively());
}

TEST_CASE ("Existing editor controls retain semantic colour roles when equal palette slots diverge")
{
    using Profiles = scrr::gui::ThemeProfiles;
    auto& profiles = Profiles::get();
    struct RestoreProfile
    {
        juce::String name;
        ~RestoreProfile() { scrr::gui::ThemeProfiles::get().select (name); }
    } restore { profiles.selected() };
    Profiles::Colours equal; equal.fill (0xff4a4a4au);
    REQUIRE (profiles.save ("Equal colour roles", equal));
    auto processor = testProcessor(); processor->addModule (1, "SpectralFilter"); processor->addModulator (false);
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor->createEditor());
    auto* master = dynamic_cast<juce::Slider*> (findID (*editor, "input-gain"));
    auto* macro = dynamic_cast<juce::Slider*> (findID (*editor, "macro-1"));
    auto* macroName = dynamic_cast<juce::Label*> (findID (*editor, "macro-name-1"));
    auto* license = findID (*editor, "license-panel");
    auto* code = dynamic_cast<juce::TextEditor*> (findID (*editor, "activation-code"));
    auto* save = findButton (*editor, "SAVE");
    auto* licenseStatus = findID (*editor, "license-status");
    REQUIRE (master && macro && macroName && license && code && save && licenseStatus);
    auto* activate = findButton (*license, "ACTIVATE"); REQUIRE (activate);
    code->setFont (scrr::gui::Theme::font (26, true)); code->setCaretVisible (false);
    code->setText ("MMMMMMMM", false);
    auto* modulation = findButton (*editor, "MODULATION"); REQUIRE (modulation);
    modulation->triggerClick(); pump (50);
    auto* rate = dynamic_cast<juce::Slider*> (findID (*editor, "modulation-rate")); REQUIRE (rate);
    const Profiles::Colours distinct { 0xff112233u, 0xff243546u, 0xff374859u, 0xff4a5b6cu,
        0xffd2f4e6u, 0xff8293a4u, 0xff95a6b7u, 0xffc34a51u, 0xffe5bd62u, 0xff487bd9u };
    REQUIRE (profiles.save ("Separated colour roles", distinct));
    const auto colour = [&] (int slot) { return juce::Colour (distinct[(size_t) slot]); };
    REQUIRE (waitForUI ([&] { return master->findColour (juce::Slider::textBoxTextColourId) == colour (4); }));
    REQUIRE (master->findColour (juce::Slider::thumbColourId) == colour (0));
    REQUIRE (master->findColour (juce::Slider::trackColourId) == colour (0));
    REQUIRE (master->findColour (juce::Slider::rotarySliderFillColourId) == colour (0));
    REQUIRE (master->findColour (juce::Slider::textBoxBackgroundColourId) == colour (2));
    REQUIRE (master->findColour (juce::Slider::textBoxOutlineColourId) == colour (3));
    REQUIRE (macro->findColour (juce::Slider::rotarySliderFillColourId) == colour (7));
    REQUIRE (macro->findColour (juce::Slider::textBoxTextColourId) == colour (4));
    REQUIRE (macro->findColour (juce::Slider::textBoxBackgroundColourId) == colour (2));
    REQUIRE (macroName->findColour (juce::Label::backgroundColourId) == colour (1));
    REQUIRE (macroName->findColour (juce::Label::textColourId) == colour (4));
    REQUIRE (save->findColour (juce::TextButton::buttonColourId) == colour (8));
    REQUIRE (save->findColour (juce::TextButton::textColourOffId) == colour (0));
    REQUIRE (activate->findColour (juce::TextButton::buttonColourId) == colour (8));
    REQUIRE (activate->findColour (juce::TextButton::textColourOffId) == colour (0));
    REQUIRE (licenseStatus->findColour (juce::TextButton::buttonColourId) == colour (1));
    REQUIRE (rate->findColour (juce::Slider::thumbColourId) == colour (4));
    REQUIRE (rate->findColour (juce::Slider::textBoxTextColourId) == colour (4));
    REQUIRE (rate->findColour (juce::Slider::textBoxBackgroundColourId) == colour (2));
    REQUIRE (rate->findColour (juce::Slider::textBoxOutlineColourId) == colour (3));
    auto* frequency = dynamic_cast<scrr::gui::ParameterControl*> (findID (*editor, "freq")); REQUIRE (frequency);
    REQUIRE (frequency->getAssignableSlider()->findColour (juce::Slider::textBoxTextColourId) == colour (4));
    REQUIRE (code->getText() == "MMMMMMMM");
    // Existing TextEditor glyphs cache their own colour, independent of findColour().
    const auto rendered = code->createComponentSnapshot (code->getLocalBounds());
    int textPixels = 0;
    for (int y = 0; y < rendered.getHeight(); ++y) for (int x = 0; x < rendered.getWidth(); ++x)
        if (rendered.getPixelAt (x, y) == colour (4)) ++textPixels;
    REQUIRE (textPixels > 20);
}
