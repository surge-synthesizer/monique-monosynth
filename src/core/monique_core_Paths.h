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

#ifndef MONIQUE_CORE_PATHS_H_INCLUDED
#define MONIQUE_CORE_PATHS_H_INCLUDED

#include <juce_core/juce_core.h>

namespace monique_paths
{
// everything monique writes goes here
juce::File user_folder();

// what the installer put down, never written to
juce::File factory_folder();

// the user's copy hides a factory file with the same path
juce::File find_file(const juce::String &relative_path);

// user and factory files together, without extensions
juce::StringArray list_names(const juce::String &relative_folder, const juce::String &extension);

// tests replace this, macs have no scratch trash
extern bool (*move_to_trash)(const juce::File &file);
} // namespace monique_paths

#endif
