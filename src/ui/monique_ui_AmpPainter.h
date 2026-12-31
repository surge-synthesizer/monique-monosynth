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

#ifndef __JUCE_HEADER_15EBFFC85DA080CA__
#define __JUCE_HEADER_15EBFFC85DA080CA__

#include "App.h"
#include "core/monique_core_Datastructures.h"
#include "core/monique_core_Visuals.h"

class Monique_Ui_AmpPainter : public juce::Timer,
                              public juce::Slider::Listener,
                              public juce::Button::Listener,
                              public juce::Component
{
  public:
    //==============================================================================
    Monique_Ui_AmpPainter(MoniqueSynthData *synth_data_, UiLookAndFeel *look_and_feel_);
    ~Monique_Ui_AmpPainter();

    //==============================================================================
    const float original_w;
    const float original_h;

  private:
    MoniqueSynthData *const synth_data;
    UiLookAndFeel *const look_and_feel;

    ScopeFeed &feed;

    // the last two seconds of each trace, newest sample at newest_pos
    juce::AudioBuffer<float> history;
    int newest_pos;

    void resize_history();
    void read_feed();
    int find_cycle_start(int samples_to_paint_) const noexcept;

  private:
    void timerCallback() override;

    void refresh_buttons();

    bool is_currently_painting;

    void paint(juce::Graphics &g) override;
    void resized() override;
    void sliderValueChanged(juce::Slider *sliderThatWasMoved) override;
    void buttonClicked(juce::Button *buttonThatWasClicked) override;

    // Binary resources:
    static const char *bg_editors_svg;
    static const int bg_editors_svgSize;

  private:
    //==============================================================================
    std::unique_ptr<juce::Component> drawing_area;
    std::unique_ptr<juce::Slider> sl_show_range;
    std::unique_ptr<juce::TextButton> osc_1;
    std::unique_ptr<juce::TextButton> osc_2;
    std::unique_ptr<juce::TextButton> osc_3;
    std::unique_ptr<juce::TextButton> eq;
    std::unique_ptr<juce::TextButton> out;
    std::unique_ptr<juce::TextButton> f_1;
    std::unique_ptr<juce::TextButton> f_2;
    std::unique_ptr<juce::TextButton> f_3;
    std::unique_ptr<juce::TextButton> f_env_1;
    std::unique_ptr<juce::TextButton> f_env_2;
    std::unique_ptr<juce::TextButton> f_env_3;
    std::unique_ptr<juce::TextButton> out_env;
    juce::Path internalPath1;
    juce::Path internalPath2;

    //==============================================================================
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Monique_Ui_AmpPainter)
};

#endif // __JUCE_HEADER_15EBFFC85DA080CA__
