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

#ifndef MONIQUE_CORE_PARAM_TEXT_H_INCLUDED
#define MONIQUE_CORE_PARAM_TEXT_H_INCLUDED

#include <optional>

#include "App.h"

class Parameter;
struct MoniqueSynthData;

namespace monique_param_text
{
// gives every parameter a host can see its metadata
void describe_parameters(MoniqueSynthData &data_);

juce::String to_text(const Parameter &param_, float value_);
// past either end gives that end, nothing if it can't be read
std::optional<float> from_text(const Parameter &param_, const juce::String &text_);

juce::String modulation_to_text(float amount_);
std::optional<float> modulation_from_text(const juce::String &text_);
} // namespace monique_param_text

#endif // MONIQUE_CORE_PARAM_TEXT_H_INCLUDED
