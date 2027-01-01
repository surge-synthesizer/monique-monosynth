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

#define CATCH_CONFIG_RUNNER
#include <catch2/catch2.hpp>

#include <cstdlib>
#include <juce_gui_basics/juce_gui_basics.h>

int main(int argc, char *argv[])
{
    // monique writes its settings on shutdown, so keep it out of the real home
    const juce::File home = juce::File::createTempFile(
        juce::String::fromUTF8("monique-tests-\xe6\x97\xa5\xe6\x9c\xac"));
    home.createDirectory();
#if JUCE_WINDOWS
    _wputenv_s(L"MONIQUE_DOCUMENT_FOLDER", home.getFullPathName().toWideCharPointer());
#else
    for (const char *name : {"XDG_DATA_HOME", "XDG_CONFIG_HOME", "MONIQUE_DOCUMENT_FOLDER"})
    {
        unsetenv(name);
    }
    setenv("HOME", home.getFullPathName().toRawUTF8(), 1);
    setenv("CFFIXED_USER_HOME", home.getFullPathName().toRawUTF8(), 1);

    home.getChildFile("Documents").createDirectory();
#if JUCE_MAC
    const auto library = home.getChildFile("Library/Application Support");
#else
    const auto library = home.getChildFile(".local/share");
#endif
    // what a per user install puts down
    juce::File(MONIQUE_INSTALLER_ASSETS).copyDirectoryTo(library);
#endif

    int result = 0;
    {
        juce::ScopedJuceInitialiser_GUI init;
        result = Catch::Session().run(argc, argv);
    }

    home.deleteRecursively();
    return result;
}
