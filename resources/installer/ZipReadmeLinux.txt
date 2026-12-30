Monique: a monophonic synthesizer from the Surge Synth Team

To install Monique in your home directory, unzip the whole archive, open a
terminal in the unzipped folder, and run

    bash install-to-home.sh

Do not use sudo. This installs

    VST3               ~/.vst3/MoniqueMonosynth.vst3
    CLAP               ~/.clap/MoniqueMonosynth.clap
    Standalone         ~/.local/bin/MoniqueMonosynth
    Sounds, themes     ~/.local/share/Surge Synth Team/Monique
    and manual         (or under $XDG_DATA_HOME, if you set it)

Then rescan plugins in your DAW. To upgrade, run the script from the newer
zip. To uninstall, run

    bash install-to-home.sh --uninstall

Both ask before replacing or removing the factory sounds and themes, since
anything you added to those folders is lost. Add --yes to skip the question.
Sounds and settings in your Documents folder are never touched.

Monique's binaries are distributed under the AGPL3, in the LICENSE file.
