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

#include "monique_ui_SegmentedMeter.h"

#include "monique_ui_LookAndFeel.h"

#define NUM_RED_SEG 2
#define NUM_YELLOW_SEG 3
#define NUM_GREEN_SEG 4
#define TOTAL_NUM_SEG (NUM_RED_SEG + NUM_YELLOW_SEG + NUM_GREEN_SEG)

#define DB_PER_SEC 3.0f

COLD Monique_Ui_SegmentedMeter::Monique_Ui_SegmentedMeter(Monique_Ui_Refresher *const ui_refresher_,
                                                          PeakFeed &feed_) noexcept
    : Monique_Ui_Refreshable(ui_refresher_), feed(feed_), level(0.0f),

      numSegs(0), last_numSeg(-1),

      my_green(look_and_feel->colours.get_theme(COLOUR_THEMES::MASTER_THEME).oszi_1),
      my_yellow(look_and_feel->colours.get_theme(COLOUR_THEMES::MASTER_THEME).oszi_2),
      my_red(look_and_feel->colours.get_theme(COLOUR_THEMES::MASTER_THEME).oszi_3),
      my_bg(look_and_feel->colours.get_theme(COLOUR_THEMES::MASTER_THEME).area_colour),

      needsRepaint(true)
{
    setOpaque(true);

    // holds the peak since the last editor closed
    feed.take();
}

COLD Monique_Ui_SegmentedMeter::~Monique_Ui_SegmentedMeter() noexcept {}

void Monique_Ui_SegmentedMeter::refresh() noexcept
{
    level = juce::jmax(level, feed.take());

    // map decibels to numSegs
    numSegs = juce::jmax(
        0, juce::roundToInt((toDecibels_fast(level) / DB_PER_SEC) + (TOTAL_NUM_SEG - NUM_RED_SEG)));
    level *= 0.8f;
    if (numSegs != last_numSeg || needsRepaint)
    {
        last_numSeg = numSegs;
        repaint();
    }
}

void Monique_Ui_SegmentedMeter::resized()
{
    const float w = getWidth();
    const float h = getHeight();

    onImage = juce::Image(juce::Image::ARGB, w, h, true);
    offImage = juce::Image(juce::Image::ARGB, w, h, true);

    juce::Graphics gOn(onImage);
    juce::Graphics gOff(offImage);

    my_green = look_and_feel->colours.get_theme(COLOUR_THEMES::MASTER_THEME).oszi_1;
    my_yellow = look_and_feel->colours.get_theme(COLOUR_THEMES::MASTER_THEME).oszi_2;
    my_red = look_and_feel->colours.get_theme(COLOUR_THEMES::MASTER_THEME).oszi_3;
    my_bg = look_and_feel->colours.get_theme(COLOUR_THEMES::MASTER_THEME).button_off_colour;

    const float segmentWidth = (w - 1) / TOTAL_NUM_SEG;
    for (int i = 1; i <= TOTAL_NUM_SEG; ++i)
    {
        juce::Colour colour_on;
        juce::Colour colour_off;

        if (i <= NUM_GREEN_SEG)
        {
            colour_on = my_green.brighter(0.25);
            colour_off = my_green.darker(1).darker(0.5);
        }
        else if (i <= (NUM_YELLOW_SEG + NUM_GREEN_SEG))
        {
            colour_on = my_yellow.brighter(0.25);
            colour_off = my_yellow.darker(1).darker(0.5);
        }
        else
        {
            colour_on = my_red.brighter(0.25);
            colour_off = my_red.darker(1).darker(0.5);
        }

        const float x = w - (segmentWidth * i);

        gOn.setColour(colour_on);
        gOn.fillRoundedRectangle(x, 1.0f, segmentWidth - 2, h - 2, 0);

        gOff.setColour(colour_off.darker(0.3));
        gOff.fillRoundedRectangle(x, 1.0f, segmentWidth - 2, h - 2, 0);
        gOff.setColour(colour_off.darker(0.6f));
        gOff.drawRoundedRectangle(x, 1.0f, segmentWidth - 2, h - 2, 0, 1);
    }

    needsRepaint = true;
}

void Monique_Ui_SegmentedMeter::moved() { needsRepaint = true; }

void Monique_Ui_SegmentedMeter::paint(juce::Graphics &g)
{
    {
        const SectionTheme &theme = look_and_feel->colours.get_theme(COLOUR_THEMES::MASTER_THEME);
        if (my_red != theme.oszi_3 || my_yellow != theme.oszi_2 || my_green != theme.oszi_1 ||
            my_bg != theme.button_off_colour)
        {
            resized();
            return;
        }
    }

    needsRepaint = false;

    const int w = getWidth();
    const int h = getHeight();

    g.fillAll(juce::Colour(my_bg));

    g.addTransform(juce::AffineTransform::rotation(
        (float)(180.0f / (180.0 / juce::MathConstants<double>::pi)), 0.5f * w, 0.5f * h));

    if (onImage.isValid())
    {
        g.drawImage(onImage, 0, 0, w, h, 0, 0, w, h, false);

        const int offWidth =
            w - juce::jmin(w, juce::jmax(0, juce::roundToInt((float(numSegs) / TOTAL_NUM_SEG) *
                                                             onImage.getWidth())));
        g.drawImage(offImage, 0, 0, offWidth, h, 0, 0, offWidth, h, false);
    }
}
