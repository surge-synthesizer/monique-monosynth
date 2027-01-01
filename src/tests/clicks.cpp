/*
** Monique is Free and Open Source Software
**
** Monique is made available under the Gnu General Public License, v3.0
** https://www.gnu.org/licenses/gpl-3.0.en.html; The authors of the code
** reserve the right to re-license their contributions under the MIT license in the
** future at the discretion of the project maintainers.
**
** Copyright 2016-2022 by various individuals as described by the git transaction log
**
** All source at: https://github.com/surge-synthesizer/monique-monosynth.git
**
** Monique was a commercial product from 2016-2021, with copyright and ownership
** in that period held by Thomas Arndt at Monoplugs. Thomas made Monique
** open source in December 2021.
*/

#include <catch2/catch2.hpp>

#include <atomic>
#include <cmath>
#include <memory>
#include <random>
#include <thread>
#include <vector>

#include "core/monique_core_Datastructures.h"
#include "core/monique_core_Processor.h"
#include "core/monique_core_Paths.h"
#include "ui/monique_ui_MainWindow.h"

#if JUCE_MAC
#include <CoreFoundation/CoreFoundation.h>
#else
namespace juce::detail
{
bool dispatchNextMessageOnSystemQueue(bool returnIfNoPendingMessages);
}
#endif

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter();

namespace
{
constexpr double sample_rate = 48000;
constexpr int block_size = 512;

struct PlayingHead : juce::AudioPlayHead
{
    std::int64_t samples = 0;

    juce::Optional<PositionInfo> getPosition() const override
    {
        const double seconds = double(samples) / sample_rate;
        PositionInfo info;
        info.setBpm(120.0);
        info.setTimeSignature(TimeSignature{4, 4});
        info.setTimeInSamples(samples);
        info.setTimeInSeconds(seconds);
        info.setPpqPosition(seconds * 2);
        info.setIsPlaying(true);
        return info;
    }
};

// clicks save settings, sounds and learned controllers
struct CleanUserFolder
{
    CleanUserFolder() { clean(); }
    ~CleanUserFolder() { clean(); }

    static void clean()
    {
        const auto folder = monique_paths::user_folder();
        // never the real one
        if (folder.isAChildOf(juce::File::getSpecialLocation(juce::File::tempDirectory)))
        {
            folder.deleteRecursively();
        }
    }
};

void run_messages(int milliseconds)
{
    const auto end = juce::Time::getMillisecondCounter() + juce::uint32(milliseconds);
    while (juce::Time::getMillisecondCounter() < end)
    {
#if JUCE_MAC
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.001, true);
#else
        if (!juce::detail::dispatchNextMessageOnSystemQueue(true))
        {
            juce::Thread::sleep(1);
        }
#endif
    }
}

// plays notes, moves controllers and automates, as a busy host would
class Host
{
    CleanUserFolder clean_user_folder;
    PlayingHead play_head;
    std::atomic<bool> stop{false};
    std::thread audio;

    void play(unsigned seed)
    {
        std::mt19937 random(seed);
        const auto pick = [&](int below) { return int(random() % unsigned(below)); };
        juce::AudioBuffer<float> buffer(2, block_size);
        const auto &params = plugin->getParameters();
        for (int block = 0; !stop; ++block)
        {
            juce::MidiBuffer midi;
            const int note = 36 + block / 20 % 24;
            if (block % 20 == 0)
            {
                midi.addEvent(juce::MidiMessage::noteOn(1, note, 0.8f), pick(block_size));
            }
            if (block % 20 == 12)
            {
                midi.addEvent(juce::MidiMessage::noteOff(1, note), pick(block_size));
            }
            if (block % 7 == 0)
            {
                midi.addEvent(juce::MidiMessage::controllerEvent(1, 1 + pick(100), pick(128)),
                              pick(block_size));
            }
            auto *param = params[pick(params.size())];
            // these morph many others, see issue 152
            if (!param->getName(100).contains("*meta"))
            {
                param->setValue(float(pick(101)) / 100.f);
            }
            {
                const juce::ScopedLock lock(plugin->getCallbackLock());
                if (!plugin->isSuspended())
                {
                    plugin->processBlock(buffer, midi);
                }
            }
            for (int channel = 0; channel < 2; ++channel)
            {
                for (int s = 0; s < block_size; ++s)
                {
                    finite = finite && std::isfinite(buffer.getSample(channel, s));
                }
            }
            play_head.samples += block_size;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }

  public:
    std::unique_ptr<juce::AudioProcessor> plugin{createPluginFilter()};
    std::atomic<bool> finite{true};

    explicit Host(unsigned seed)
    {
        plugin->setPlayHead(&play_head);
        plugin->setPlayConfigDetails(0, 2, sample_rate, block_size);
        plugin->prepareToPlay(sample_rate, block_size);
        audio = std::thread([this, seed] { play(seed); });
    }
    ~Host()
    {
        stop = true;
        audio.join();
        plugin->releaseResources();
        plugin = nullptr;
        // a question can outlive the plugin that asked it
        juce::ModalComponentManager::getInstance()->cancelAllModalComponents();
        run_messages(20);
    }
};

bool is_safe_to_press(juce::Button &button)
{
    // the real clipboard, and the real trash
    if (button.getTooltip() == "Copy Build Info" || button.getButtonText() == "YES")
    {
        return false;
    }
    // juce can't ask without a display
    return juce::Desktop::getInstance().getDisplays().getPrimaryDisplay() ||
           !button.getTooltip().startsWith("Delete ");
}

using Controls = std::vector<juce::Component::SafePointer<juce::Component>>;

void collect_controls(juce::Component &parent, Controls &controls)
{
    for (auto *child : parent.getChildren())
    {
        if (!child->isVisible())
        {
            continue;
        }
        auto *button = dynamic_cast<juce::Button *>(child);
        if (button ? is_safe_to_press(*button)
                   : dynamic_cast<juce::Slider *>(child) || dynamic_cast<juce::ComboBox *>(child))
        {
            controls.emplace_back(child);
        }
        collect_controls(*child, controls);
    }
}

void use(juce::Component &control, std::mt19937 &random)
{
    if (auto *button = dynamic_cast<juce::Button *>(&control))
    {
        button->triggerClick();
    }
    else if (auto *slider = dynamic_cast<juce::Slider *>(&control))
    {
        const double position = double(random() % 101) / 100;
        slider->setValue(slider->proportionOfLengthToValue(position), juce::sendNotificationSync);
    }
    else if (auto *combo = dynamic_cast<juce::ComboBox *>(&control))
    {
        if (combo->getNumItems() > 0)
        {
            combo->setSelectedItemIndex(int(random() % unsigned(combo->getNumItems())));
        }
    }
}
} // namespace

// address sanitizer is what catches a control using something that is gone
TEST_CASE("The editor survives random clicks while audio plays", "[clicks]")
{
    const unsigned seed = GENERATE(1u, 2u, 3u);
    CAPTURE(seed);
    std::mt19937 random(seed);
    Host host(seed);

    int used = 0;
    for (int opened = 0; opened < 4; ++opened)
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor{host.plugin->createEditorIfNeeded()};
        REQUIRE(editor);
        for (int round = 0; round < 8; ++round)
        {
            Controls controls;
            collect_controls(*editor, controls);
            REQUIRE_FALSE(controls.empty());
            // some of these are gone by the time they are picked
            for (int click = 0; click < 20; ++click)
            {
                if (auto *control = controls[random() % controls.size()].getComponent())
                {
                    use(*control, random);
                    ++used;
                }
                run_messages(5);
            }
            editor->createComponentSnapshot(editor->getLocalBounds());
        }
        host.plugin->editorBeingDeleted(editor.get());
        editor = nullptr;
        run_messages(20);
    }
    REQUIRE(used > 300);
    REQUIRE(host.finite);
}
