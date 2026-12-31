# Audio and UI threads

How the editor and the audio thread share state, and what still doesn't follow the rules.

## The rules

Audio should never wait for the UI, and neither side should change the other's containers or buffers. There are four ways to share something. Use the first one that fits.

| What is shared | How | Examples |
|---|---|---|
| One value, any thread | `SharedValue<T>`, a relaxed atomic | parameter values and modulation amounts, tempo |
| What audio is doing now | Audio publishes a copy after each block, the editor only reads the copy | `VoiceDisplay`: note, arp step, envelope, morph LFOs |
| "Please do this" | An atomic flag that audio takes with `exchange` in its next block | clear the delay recording, reset held notes, a sound was loaded |
| A stream where nothing may be lost | A lock-free fifo | `ScopeFeed` |

There is one fifo, the scope's. Nothing else has needed one so far. #147 (MIDI learn) is the next place that might.

## What this doesn't give you

- **`SharedValue` orders nothing.** Reading two of them can give one old value and one new one. That is fine for a slider or a level. Where one value announces others, use a `std::atomic` with its default ordering, as `changed_programm` does.
- **Loading a sound isn't one step.** The UI thread writes hundreds of parameters while audio runs, so a block can play a mix of the old sound and the new one. It has always done this. Each value is now safe to read, but the mix remains, and a thread sanitizer can't see it. Fixing it means handing audio a complete sound at once.
- **Two morphs can mix.** If the user and the host move the same morph at the same instant, its parameters can hold a mix of both positions until the next move. There is no lock around this, because it would make audio wait for the UI.
- **A host echo can be lost.** `ignore_listener` stops a host's own change being sent back to it. It belongs to the parameter, not the thread, so if the user moves a control at the same instant as the host automates it, that one move may not be reported.

## Still breaks the rules

| Where | What | Issue |
|---|---|---|
| MIDI learn and controller feedback | Audio calls UI code and changes state the UI reads | #147 |
| Morph timers | Automating a morph can delete a running timer from the audio thread | #152 |
| MIDI Program Change | Reads a file on the audio thread | #151 |
| Popups and MIDI feedback | They add and remove parameter listeners while audio may be calling them | #147 |

### Locks audio still takes

| Lock | When | Who else takes it |
|---|---|---|
| The UI thread's own lock (`MessageManagerLock`) | MIDI learn | The whole UI. This is the bad one, see #147 |
| `juce::Synthesiser` | Every block | Sample rate changes and shutdown |
| `juce::MidiKeyboardState` | Every block | Clicking the on-screen keyboard, the reset arp button, opening and closing the editor |
| `juce::AudioProcessorParameter`, one per parameter | When audio tells the host a parameter changed | The UI moving the same parameter |

The last three are JUCE's own. The keyboard one could go if the UI sent its notes through a small queue and read which keys are down from atomics. That is best decided along with #147.

## Checking

Build with `-DENABLE_TSAN=ON` or `-DENABLE_ASAN=ON` and run `monique-tests`. "Audio can automate while the editor runs" is the test that covers the rules above.
