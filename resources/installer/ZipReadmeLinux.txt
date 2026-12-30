Monique: a monophonic synthesizer from the Surge Synth Team

To install Monique in your home directory, unzip the whole archive, open a
terminal in the unzipped folder, and run

    bash install-to-home.sh

Do not use sudo. This installs

    VST3               ~/.vst3/MoniqueMonosynth.vst3
    CLAP               ~/.clap/MoniqueMonosynth.clap
    Standalone         ~/.local/bin/MoniqueMonosynth
    Manual             ~/.local/share/Surge Synth Team/MoniqueMonosynth/doc
                       (or under $XDG_DATA_HOME, if you set it)

Then rescan plugins in your DAW. To upgrade, run the script from the newer
zip. To uninstall, delete the four items above.

Monique's binaries are distributed under the AGPL3, in the LICENSE file.
