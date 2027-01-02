# Timing

How notes, arp steps and LFOs find their place in the song.

## Notes

`MoniqueSynthesizer::process_next_block` renders up to each note, then handles it, so notes start and end on their own sample. Pedals, controllers and the pitch wheel can arrive up to 31 samples early, because each split costs a render and a busy controller sends many.

`renderNextBlock` therefore only sees part of the host's block. Anything that happens once per host block belongs in `start_host_block` or `end_host_block`.

## The clock

`BeatClock` holds where the host's block starts, in quarter notes. The arp and the LFOs work out every position from it.

| Host | Where the beat comes from |
|---|---|
| Playing, SYNC on | The host's own beat position |
| Playing, SYNC off, or a host without a beat position | Counted at Monique's speed (or the host's tempo). Starts from the song position and restarts there after a jump. In a loop it keeps counting |
| Stopped | Keeps counting from where the host stopped |
| Standalone | Counted at Monique's speed |

Counted beats add up block by block, so a tempo change alters the speed but not the position.

## Steps

The sound before a step is rendered first, then the step starts. A step starts on the first sample at or after its beat, so a note the host puts on that beat is always there first.

- **SEQ:** step one is the song's first beat. After a loop or jump it plays the step that belongs there.
- **ARP:** step one is the key. After a loop or jump it carries on with the next step, moved onto the host's grid.

A host's beat position can be off by a little from one block to the next. If that puts the clock back before a step that has already started, the step isn't played again.
