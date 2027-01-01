# Audio and UI threads

How the editor and the audio thread share state, and what still doesn't follow the rules.

## The rules

Audio should never wait for the UI, and neither side should change the other's containers or buffers. There are four ways to share something. Use the first one that fits.

| What is shared | How | Examples |
|---|---|---|
| One value, any thread | `SharedValue<T>`, a relaxed atomic | parameter values and modulation amounts, tempo, which controller moves a parameter, which parameter is being learned |
| What audio is doing now | Audio publishes a copy after each block, the editor only reads the copy | `VoiceDisplay`: note, arp step, envelope, morph LFOs |
| "Please do this" | An atomic flag that audio takes with `exchange` in its next block | clear the delay recording, reset held notes, a sound was loaded |
| A stream where nothing may be lost | A lock-free fifo | `ScopeFeed` |

There is one fifo, the scope's. Nothing else has needed one so far.

Parameter listeners are called on whichever thread changes the value, and their list has no lock. Only add or remove one while audio isn't running.

### MIDI learn

Audio does the learning, so the controller works from its next message:

1. The editor puts the parameter you picked in one atomic. Some sliders have a front and a back, so it holds two indices into `all_parameters`.
2. When a controller arrives, audio takes the pick with `exchange`, updates the mappings and takes the controller off anything else.
3. The editor's 50 ms timer sees the pick is gone and removes the highlight.

Each mapping is one atomic too: the controller's number, and the index of the front parameter if this is the back. Names are only used to save and load.

Cancelling, or closing the editor, empties the atomic. If a controller arrives at the same moment, whichever gets there first wins. The envelope and LFO popups have controls that edit whichever envelope or LFO is open. Each has an atomic pointer to the real parameter, so a controller reaches it without audio knowing about the popup.

### Envelope and LFO curves

The popups draw their curves by running a real envelope or LFO on the UI thread. Audio owns the smoothed values those normally read, so the drawing passes in the parameters' own values instead. The curve shows the settings. It follows a morph moved by hand, but not one the sequencer is driving, because audio keeps that in its smoothed values.

## What this doesn't give you

- **`SharedValue` orders nothing.** Reading two of them can give one old value and one new one. That is fine for a slider or a level. Where one value announces others, use a `std::atomic` with its default ordering, as `changed_programm` does.
- **Loading a sound isn't one step.** The UI thread writes hundreds of parameters while audio runs, so a block can play a mix of the old sound and the new one. It has always done this. Each value is now safe to read, but the mix remains, and a thread sanitizer can't see it. Fixing it means handing audio a complete sound at once.
- **Two morphs can mix.** If the user and the host move the same morph at the same instant, its parameters can hold a mix of both positions until the next move. There is no lock around this, because it would make audio wait for the UI.
- **A host echo can be lost.** `ignore_listener` stops a host's own change being sent back to it. It belongs to the parameter, not the thread, so if the user moves a control at the same instant as the host automates it, that one move may not be reported.

## Still breaks the rules

| Where | What | Issue |
|---|---|---|
| Morph timers | Automating a morph can delete a running timer from the audio thread | #152 |
| MIDI Program Change | Reads a file on the audio thread | #151 |

### Locks audio still takes

| Lock | When | Who else takes it |
|---|---|---|
| `juce::Synthesiser` | Every block | Sample rate changes and shutdown |
| `juce::MidiKeyboardState` | Every block | Clicking the on-screen keyboard, the reset arp button, opening and closing the editor |
| `juce::MidiMessageCollector`, for controller feedback | Every block in a plugin, and when a learned parameter changes | The UI moving a learned parameter |
| `juce::AudioProcessorParameter`, one per parameter | When audio tells the host a parameter changed | The UI moving the same parameter |

These are all JUCE's own. The keyboard one could go if the UI sent its notes through a small queue and read which keys are down from atomics. See #191.

## Checking

Build with `-DENABLE_TSAN=ON` or `-DENABLE_ASAN=ON` and run `monique-tests`. "Audio can automate while the editor runs" and "Controllers can arrive while the editor learns" are the tests that cover the rules above.

"The editor survives random clicks while audio plays" uses the whole editor with fixed seeds, to catch controls that use something already deleted. CI runs every test under AddressSanitizer on Linux, with a virtual display so the questions open too. It doesn't run ThreadSanitizer.
