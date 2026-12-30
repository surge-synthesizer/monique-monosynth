# Monique Mono-Synth

Monique is a monophonic synth from Thomas Arndt which, in December 2021 became open source
as part of the surge-synth-team family of products. We are thrilled Thomas chose to combine 
efforts with the rest of the team.

One of our earliest to-do items as we open source the synth is to write this README properly.

# How to build Monique

Right now we have a suite of open issues as we transition to open source, but we are building using
the same build prescription we use for all our other synths and for Bespoke, namely, once you have forked
and cloned and so on

```bash
cd monique-monosynth
git submodule update --init --recursive
cmake -Bignore/build -DCMAKE_BUILD_TYPE=Debug
cmake --build ignore/build --target monique-staged
```

This puts the plugins and the standalone in `ignore/build/monique_products`. The `monique-installer`
target builds an installer for your platform.

Factory sounds and themes are files, not part of the plugin, so a build you run without installing has none until
you copy `assets/installer/Surge Synth Team` into `~/Library/Application Support` on macOS, `~/.local/share` on Linux
or `%LOCALAPPDATA%` on Windows.

# Where Monique keeps its files

Both folders are called `Surge Synth Team/Monique`.

| | Factory sounds, themes and manual | Your sounds, themes and settings |
|---|---|---|
| macOS | `/Library/Application Support` | `~/Music`, or `~/Documents` if the folder is already there |
| Windows | `C:\ProgramData` | `Documents` |
| Linux | `/usr/share` or `~/.local/share` | `~/Documents`, or `~/.Surge Synth Team` if you have none |

Monique never writes to the factory folder. If you save over a factory sound, your version goes in your own folder and
is used instead.


# An important note about licensing

Just like with the rest of our team projects, we welcome any and all contributions from anyone who wants 
to work on open source music software.

At the initial open-sourcing, the copyright to the Monique source was held by Thomas. When open sourcing,
we had several projects - including a potential iOS port - which meant we had to think hard about licensing.

As such, we have decided that Monique's source should be dual licensed GPL3 and MIT. That is unchanged.

The binaries we distribute for linux, mac and windows are licensed under the AGPL3, because they include
JUCE 8, which we use under the AGPL3. If you want to use Monique's source under GPL3 or MIT without the AGPL3
applying to your binary, you need to make your own arrangements for JUCE.

As a result, we are asking individual contributors who want to contribute to Monique Mono-Synth to sign a CLA.
We have used the Canonical/Harmony 1.0 CLA http://selector.harmonyagreements.org with the following choices:

1. You retain copyright to your code. *We do not need you to assign copyright to us*.
2. You grant us a license to distribute your code under GPL3 or MIT; and your content under CC3 attribution

You can read the entire document [here](MoniqueMonosynth_CLA.pdf).

To agree to this document,
please add your name to the `AUTHORS` list in a git transaction where you indicate in the git log message
that you consent to the CLA. You only need to do this once, and you can do it in your first commit to the repo.

# Moving to 1.3 from an older Monique

Projects saved with an older Monique open with the right sound, but their automation of Monique's parameters is lost and
has to be drawn again. Version 1.3 gives every parameter a new id, because in the older VST3 90 of them shared an id with
a MIDI controller and ignored automation.

If you need an old project as it was, use the [last nightly before the change](https://github.com/surge-synthesizer/monique-monosynth/releases/tag/Juce7_Nightly).
You can only have one of the two installed at a time.

Older versions kept sounds in a `Monoplugs/Monique` folder: in `~/Library/Application Support` on macOS, `%APPDATA%` on
Windows and `~/.config` on Linux. To keep using sounds you saved there, copy them from its bank folders (`A` to `Z`)
into the same banks under `Patches` in your new folder.

# Known issues

If the macOS standalone starts but is silent, and you ran a version of Monique from before April 2024, it may have
saved your microphone as an input device. Quit Monique, delete `~/Library/Application Support/Monique.settings` and start
it again. You will have to choose your audio output again.
