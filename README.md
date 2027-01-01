# citrusf2

citrusf2 converts Nintendo 3DS sound archives (`.bcsar`) to MIDI, SoundFont 2 and SFZ.
Each sequence gets a MIDI file and a SoundFont containing its instruments. SFZ output includes
filters that SoundFont cannot reproduce (see [SFZ files](#sfz-files)).

Drop archives onto `citrusf2.exe` on Windows or `Citrusf2.app` on macOS. Output goes in a folder
beside each archive. From a terminal:

```
usage: citrusf2 [options] <archive.bcsar> [<archive.bcsar> ...]

citrusf2 converts the sequences of 3DS sound archives (.bcsar) to MIDI,
SoundFont 2 and SFZ.

Each sequence gets <name>.mid, <name>.sf2 and an SFZ file for each track in
sfz/<name>. Shared samples go in sfz/samples. The files go in a folder next to
the input, named after it with "_citrusf2" added. You can also drop files on
citrusf2.exe on Windows or Citrusf2.app on macOS.

options:
  -o, --output DIR   put the files in DIR (one archive only)
  --only REGEX       convert only the sequences whose name matches (for example
                     --only BGM)
  --loops N          repeat the main loop N times (default 1); MIDI loop markers
                     are included for players that support them
  --fix-driver-bugs  fix the known bugs of the game's sound driver (default:
                     convert them as the game plays them)
  --seed N           initial game PRNG state (default 0x12345678)
  --var N=V          set variable N (0-15 player, 16-31 global) to V before each
                     sequence starts; repeat for more variables
  --voices N         drop the notes that the game drops for lack of a voice,
                     with N voices (the game has 24 unless it sets another
                     count). The result only approximates the game.
  --voices off       keep every note (default)
  --reverb           write effect send A as CC91 (reverb), for a game that puts
                     a reverb or a delay on bus A and whose effects citrusf2
                     doesn't know
  --list             list the sequences, then stop
  -q, --quiet        print errors and warnings only
  --version          show the version
  -h, --help         show this help
```

citrusf2 exits with 0 when every archive converts, 1 when one fails, and 2 for a bad command
line, such as an unknown option or a value out of range. The report goes to standard output.
Errors, warnings, notes and the line of the current step go to standard error. No bug of nw::snd that `--fix-driver-bugs`
fixes is known yet, so the option changes no file today.

Some sequences play nothing until the game sets one of their variables. `--var` sets one before
each sequence starts. As in the game, player and global variables start at -1. Use `--only` to
choose the sequences it applies to. For some games, citrusf2 sets the variables and the random
state of some sounds as the game does (see [Sequence playback](#sequence-playback)). For those
sounds, the game's values replace those that `--var` and `--seed` give for the same variables
and random state.

By default, citrusf2 keeps every note. `--voices N` drops notes as the game does when all N voices
are in use. A new note then takes the voice of the note with the lowest priority. That note stops.
A new note of lower priority than every sounding note is dropped. nw::snd has 24 voices unless a
game sets another count. Pokémon X's code sets 23. The result only approximates the game.
citrusf2 doesn't model the voices that the console's DSP drops.

For the games known to put a reverb or a delay on effect bus A, each track's send to bus A
becomes CC91, the synth's reverb send, and the MIDI file gets the reverb time of the game's effect
(see [Reverb time](#reverb-time), and "Routing" under
[Differences from the game](#differences-from-the-game)). Elsewhere CC91 stays at 0. `--reverb`
writes the send as CC91 for a game that puts a reverb or a delay on bus A and whose effects
citrusf2 doesn't know. A conversion with the send marks the same loops as one with CC91 at 0. Only
the CC91 events and the reverb time differ.

Files use the sequence names, with adjustments for Windows: forbidden characters and trailing
dots or spaces become `_`, and reserved device names such as `CON` get an added `_`. If names
differ only in ASCII letter case, later sequences get a sound-index suffix to avoid collisions
on Windows and macOS. The same applies to a sequence named `samples`. That sequence's files
would collide with the SFZ sample folder. The default output folder is
`<archive name>_citrusf2`, and its name follows the same rules. Use `-o` or `--output` to choose another
location.

The conversion follows what the games' sound code does.

## Downloads

The Releases page has citrusf2 for 64-bit Windows. On macOS on Apple Silicon, build it from
source (see [Building](#building)).

## Drag and drop

- **Windows:** drop one or more `.bcsar` files onto `citrusf2.exe`. The console shows the results
  and waits for Enter before closing.
- **macOS:** drop archives onto `Citrusf2.app`, or open it to choose files. The app shows the
  results and offers to open the output folders. It wraps the command-line program because
  Finder cannot drop files onto a bare executable. The app is included in the
  [build](#building).

citrusf2 reports an unreadable archive and goes on with the others. If two inputs would use the
same output folder, the second is skipped to protect the first input's files. This can happen
when names differ only in extension, or only in case on a case-insensitive filesystem. Windows
and macOS usually have one.

## The conversion

### Sequence playback

CSEQ is bytecode, with variables, conditions, random arguments, calls, jumps, loops and tracks
that start other tracks. citrusf2 executes it and records the resulting notes and controllers.
The performer follows Pokémon X's nw::snd player, including:

- All commands and their variable, comparison, random and `if` forms.
- Note lengths, damper, key groups, tie/mono, `notewait off` and waits for sounding notes to
  finish. Note ends are calculated frame by frame. The DSP starts a voice one frame after
  note-on and reports wave completion one frame after the wave ends. One-shot duration follows
  the pitch from the note's sweep, track bend and pitch LFO, recalculated each frame. Envelopes
  start at -90.4 dB and first advance at frame end. Notes released or stopped before then are
  inaudible and produce no MIDI note.
- Tick scheduling in thousandths of CPU cycles, in single precision. The game's rounding
  occasionally places a tick in an adjacent sound frame.
- The game's random generator, including its once-per-frame advance. Random choices therefore
  depend on timing. In the game they also depend on what the sound system did before. citrusf2
  starts the generator 17 steps after its seed.
- Main-loop detection and MIDI loop markers. The main loop belongs to the lowest-numbered track
  that can still advance. A pass qualifies only if earlier tracks make no contribution. Tracks
  that wait forever, on held notes or for a negative number of ticks, do not block this choice.
  A pass that changes nothing, such as one that only polls or counts a variable, qualifies only
  while no other track changes the sound or plays on. Setting a variable that another track
  reads counts as a change. A tie or mono legato on a note below hearing (see below) changes
  nothing that can be heard. A track that has sounded nothing and changed nothing for 10
  seconds doesn't count as playing on. A sequence whose tracks all reach their end has no main
  loop. Backward jumps to unvisited commands and passes without waits, such as random retries
  or variable polling, are not loops. Inside a subroutine, a jump back isn't a loop when its
  pass played no note that can be heard and ran a conditional jump, call, return or end that
  could leave the loop. A tie or mono legato on a note below hearing (see below) plays nothing
  that can be heard. A held note that sounds until the game stops it keeps such a loop. A loop
  that a track runs inside a pass of another loop, such as a countdown of waits between notes,
  is an inner loop. Its passes don't qualify until the track has played no pass of another loop
  for 10 seconds. A main loop in which no note starts isn't a loop either once every earlier
  note has ended or is fading out. The sequence then ends with its last sound. The markers go
  on the first pass that a player looping on them repeats as the game plays the next: the same
  notes at the same times, with the same settings and tempo. The first pass often differs.
  Setup before the loop can land in its first tick, the game can keep a value from pass to
  pass, and later passes may only tie again a note that the first strikes. When no pass repeats
  as the game but the next pass would, the performance plays that pass too. Otherwise the
  markers stay on the first pass. A loop that draws random numbers keeps its first pass too. At
  the loop's start, the MIDI file sends each controller, pitch, preset and tempo that the game
  gives back there when the loop ends with another value. Without it, a player that loops on
  the markers would keep the loop end's value. `--loops N` plays the marked pass N times. The
  passes before it play once, ahead of the loops. A file whose markers sit on the second pass
  therefore contains N + 1 passes of the loop's music.

Short loops, such as repeating sound effects, run until the MIDI is at least 10 seconds long.
Indefinitely held sounds are capped at 10 seconds after their last change. A note of 9,600 ticks or
more that its track waits out counts as held. Games use such notes, minutes long at a typical tempo,
for sounds they stop themselves. The cap also covers a main loop longer than 10 seconds that ends
with more than 10 seconds of no change and sounds only endless notes held with tie or mono. The
game's next pass usually continues those notes. A sequence that finishes naturally ends with its
last sound, including release. A note counts as below hearing once its envelope has decayed 40 dB. A
note without a length, such as a tie, ends where its envelope has decayed 60 dB. If the sustain
level stays above that, the note ends at 40 dB down. In the game, the channel goes on in silence.
Performances stop after 15 minutes. One that has been silent for more than 10 seconds by then ends
with its last sound too. Tempo or timebase 0 stops sequence timing while notes keep playing. Those
notes finish normally, or use the same 10-second limit if held indefinitely.

Mario Party: Island Tour plays its menu music in four layers. The main menu plays four tracks
of the piece. Deeper menus add tracks. The rule and minigame screens play all sixteen. Given the
game's sound archive (the USA release), citrusf2 plays the piece as the main menu does. In the
MIDI file, the other twelve tracks keep their notes at CC11 0. citrusf2 also writes a file for
each other layer: SEQ_BGM_MENU_game_select (seven tracks), _character_select (ten tracks) and
_minigame_select (all sixteen).

Seven of its minigame and boss pieces take their tempo from a value that the game writes as they
play, most often the time left. citrusf2 starts each at the game's value, with the tracks that
the game plays. It also writes a file named _hurry for the state with 10 seconds left, where the
tempo has risen. SEQ_BGM_MNG_012's tempo follows the speed of the player's ball. citrusf2 plays
it at full speed, and it writes _second and _third for its two other layers.

Mario Party: Star Rush plays the music of one minigame from one sequence, SQ_BGM_MGN708. The
minigame writes a variable that picks the pattern each pass of the loop plays. Another variable
moves the music on from the first set of four patterns to the second. Given the sound archive
that contains the piece (the USA release), citrusf2 plays SQ_BGM_MGN708 as the minigame starts it.
It also writes a file for each pattern of the first set, in the order in which the minigame
plays them, such as SQ_BGM_MGN708_otehon. SQ_BGM_MGN708_B_FIRST starts the second set with one
of its patterns. citrusf2 writes it once more with each of the other three, such as
SQ_BGM_MGN708_B_FIRST_kaitou.

The Legend of Zelda: Ocarina of Time 3D sets the volumes of some tracks of its Lon Lon Ranch
music as it plays. Malon sings the melody on two tracks. An instrument plays the same melody on
a third. As Link comes near her, the game fades her voice in and the instrument out.
Given the game's sound archive (the USA release), citrusf2 plays the piece as it sounds near
Malon. In the MIDI file, the instrument's track keeps its notes at CC11 0.

WarioWare Gold plays three jingles of its Tricky challenge in one of two arrangements. The
jingles come between the microgames. The game silences one arrangement and plays the other. It
plays the first while one of Lulu's tricks is on. It plays the second while she announces the
next trick. Given the game's sound archive, citrusf2 plays the first. In the MIDI files, the
second arrangement's tracks keep their notes at CC11 0. The game fades those tracks out over a
jingle's first 49 ms. citrusf2 silences them from the start.

Animal Crossing: New Leaf plays its museum's music as a stream and a sequence together. The
sequence contains a base and three layers. Each part of the museum plays the base with one layer,
or the stream alone. The game never plays all three layers at once. Given the game's sound
archive (the USA release), citrusf2 plays the base and the layer that the game plays by
default. In the MIDI file, the other two layers' tracks keep their notes at CC11 0.

New Leaf's café job music, SEQ_BGM_IND_CAFEARBEIT, starts with track 7 muted. The café unmutes
it at an event of the job. citrusf2 plays the start, with track 7 at CC11 0. It also writes
SEQ_BGM_IND_CAFEARBEIT_track_7 for the state after the event. Each of DJ K.K.'s songs waits at
its start for a value that the game writes. The value says whether the song plays an intro
first. citrusf2 starts each song and interlude with the game's value. Two of the interludes,
SEQ_BGM_DJ_HS_MURAMELO and SEQ_BGM_DJ_FC_MURAMELO, play the town's tune. The game plays the tune
stored in the player's save. citrusf2 plays the first of the game's four default tunes instead,
in the key of most of DJ K.K.'s songs.

New Leaf and Animal Crossing: Happy Home Designer play a town's tune one note at a time. Each
note starts one of 417 SE_MELODY_ sounds again, such as a villager's voice or a door's chime.
Given the sound archive of either game (New Leaf's USA release, or either USA release of Happy
Home Designer), citrusf2 plays each of these sounds once, at the tune's C, in the key that the
game gives the sound. SE_MELODY_TRAIN_ANNOUNCE plays the first note of the train's tune. The
game stops each note after a length that the sound gives. citrusf2 holds the note for the length
that the sequence gives it.

Both games count down in a variable as channel 12's show on the TV plays. citrusf2 starts
SE_TV_12_RUN at the count of the run's start. The game stops the run as the count falls below
80. citrusf2 plays it on.

Tomodachi Life plays the music of a Mii's apartment in one of several arrangements. Each
arrangement goes with a state of the Mii, and the game mutes the tracks of the others. Given the
game's sound archive (the USA release), citrusf2 plays the two pieces of that music in the
arrangement that the game plays when none of those states applies. It also writes a file for
each other state, such as BGM_MANSION_AND_ROOM_track_15. In the MIDI files, the other tracks
keep their notes at CC11 0. A Mii's guitar, SE_MII_PLAY_GUITAR_S, _M and _L, plays in the chord
that the apartment's music sets. citrusf2 plays it in the music's first chord.

Super Mario 3D Land plays a melody as the player collects the notes of a trail. Each note plays
the melody's next beat. When the next note comes late, the melody waits for it. Given the game's
sound archive (the USA release), citrusf2 plays the seven melodies, such as SS_NOTE_OBJ_CHIKA, as
they sound when the player collects every note in time: as written, at their tempo. With each
note, the game also sets the melody's tempo to between 0.4 and 2 times the written one. citrusf2
keeps the written tempo. The game plays the melodies and the Toad House gift fanfares more
quietly than the archive says. citrusf2 plays them at the game's level. Some of the game's
effects change pitch with the game's state. The red coins' notes rise as the player collects
them, and the note blocks play in the key of the music. citrusf2 plays nine of these effects at
the pitch of their first play. The game gives Luigi his voice by playing Mario's voice sequences
with Luigi's banks. citrusf2 writes each of those sequences once more with Luigi's voice, as a
file named with `_Luigi`, such as SePvJumpS_Luigi.

Mario Kart 7 plays a beat sequence beside the streamed music of three courses: Music Park, Airship
Fortress and Waluigi Pinball. The beat plays at the tempo of the stream. The beat of Music Park
contains the parts of four instruments. The game mutes all four as the race starts. Each of the
course's instrument roads unmutes one of them. An area of the course unmutes the fourth. The beats
are in the archive's group files (`.bcgrp`, in the folder `extData`). Keep them beside the archive.
Given the game's sound archive (the USA release, revision 1), citrusf2 plays each beat at the tempo
of its stream. It plays Music Park's beat as the race starts. It also writes a file for each other
state, such as SEQ_SYNC_BEAT_MUSIC_PARK_track_0 and _final_lap. The beats of Airship Fortress
(SEQ_SYNC_BEAT_KILLER_SHIP) and Waluigi Pinball get a file for the final lap as well. The other 29
courses share one beat, SEQ_SYNC_BEAT_120, in the archive itself. citrusf2 plays it at Toad
Circuit's tempo, and writes a file for each other course and each final lap, such as
SEQ_SYNC_BEAT_120_glide_lake and _glide_lake_final_lap. Each beat's drum loop sounds only while the
player leads the race, and it grows louder as the lead grows. citrusf2 plays the loop at full
volume. In the MIDI files, the muted tracks keep their notes at CC11 0. Some of the game's effects
take a value as they start. citrusf2 starts 22 of them with a value that the game gives them, such
as SE_KT_FALL_WATER with the value for the player's kart. The horn of each driver depends on the
body of the kart. citrusf2 plays the horns of the first body.

Mighty Gunvolt Burst plays each piece of its music as five sequences at once. Each sequence plays
one channel of the NES's sound chip. Their labels share a name and end in `_DPCM`, `_NOISE`,
`_P1`, `_P2` and `_TRI`. citrusf2 converts each piece to one MIDI file, one SoundFont and one set
of SFZ files. The files take the piece's name, such as SEQ_MCR_BGM_01. The MIDI tracks and the
SFZ files take the names of the piece's tracks, such as "SEQ_MCR_BGM_01_P1 Track 1". The game
keeps every sequence in 17 group files (`.bcgrp`) outside its sound archive. Keep them beside
the archive.

StreetPass Mii Plaza and four of its add-on games change tracks, variables or tempo too. Given
their sound archives (the Plaza's update v14.6.0 and the USA add-on content v0.2.0), citrusf2
plays these sounds in the game's states:

- **The Plaza's SEQ_USAGI.** The Plaza plays one group of its tracks for each of five states.
  citrusf2 plays the state that the Plaza sets as the piece starts, NORMAL. It also writes a file
  for each other state: SEQ_USAGI_intro, _silence, _tohoho and _happy.
- **The Plaza's music after a new Mii's jingle.** Each of the seven pieces named
  BGM_MAIN_Mii_..._From_New_Mii waits for the next beat of the jingle. The jingle counts its beats
  in a global variable. citrusf2 changes the variable in the piece's second sound frame. The piece
  then plays at once. That's how it plays after the jingle in the game. The Plaza's European system
  title plays the seven pieces the same way without the update. citrusf2 plays them the same way
  from the system title's archive.
- **The Plaza's quick mode.** In quick mode, the Plaza plays its music higher and faster: at a
  pitch of 1.25 times the frequency, and a tempo 1.1625 times as fast. citrusf2 also writes each
  of the 16 pieces in that state, such as BGM_MAIN_Mii_MAX_quick. The MIDI file tunes every
  channel at tick 0, by RPN 2 (coarse tuning) and RPN 1 (fine tuning) of the MIDI specification.
  sfizz 1.2.3 ignores both. These files play at the original pitch there.
- **Find Mii II's walls.** In a room whose foe is a wall of fire or poison, the Plaza plays the
  room's battle piece quieter and muffled until a hero breaks the wall. citrusf2 also writes the two
  battle pieces in that state: BGM_DEN2_Battle01_wall and BGM_DEN2_Battle02_wall. The low-pass of
  the game becomes the low-pass of each track, as a 0xd8 command would set it: a filter on each
  preset of the SoundFont, and CC103 for the SFZ files. Behind a wall of ice, the pieces play
  quieter still, with the same low-pass. That state differs only in level, and citrusf2 writes no
  file for it.
- **Ninja Launcher's battle music.** In the last 10 seconds of a battle, the game plays the piece
  1.3 times as fast. citrusf2 also writes each of the eight battle pieces in that state, such as
  SEQ_BGM_BATTLE1_hurry.
- **Mii Force's game-over music.** SD_BGM_D01 loops until the game tells it to end. In the
  game-over scene the piece plays its ending once the boss has finished speaking. citrusf2 writes
  the loop, and also SD_BGM_D01_ending and SD_BGM_D01_ending_early. The first plays one pass and
  the ending, and the second half a pass and the ending in the other key. The piece reaches
  either ending in the game, by how long the player takes.
- **Ultimate Angler's music.** Tracks 14 and 15 of each piece contain one part, mixed once for
  the speakers and once for headphones. The game plays the mix for the output in use. citrusf2
  plays the mix for the speakers. One piece also contains two arrangements, and the game plays
  one at a time. citrusf2 plays the one that the piece starts with.
- **Ultimate Angler's reeling music.** Each of the four reeling pieces contains a layer that the
  game plays only once the line's tension reaches level 2. citrusf2 plays each piece as it
  starts, without the layer. It also writes the piece with the layer, such as
  SEQ_BGM_REELING_NORMAL_tension_2.
- **Ultimate Angler's ending.** As the ending's cutscene goes on, the game moves its music
  through five groups of tracks. When each change comes depends on the dialog. The player can
  speed the dialog up with a button. citrusf2 plays SEQ_BGM_ED2_DEMO with the first group. It
  also writes a file for each later group, in the game's order: SEQ_BGM_ED2_DEMO_step_1 to
  SEQ_BGM_ED2_DEMO_step_4.
- **Ultimate Angler's home ambience.** The game plays one group of its tracks at a time.
  citrusf2 plays SE_ENV_HOME_CROSS with the group that it starts with, tracks 0 and 1. It
  also writes a file for each other group, named by its tracks, such as
  SE_ENV_HOME_CROSS_tracks_2_to_4.
- **Ultimate Angler's cruiser.** The two jump-in sounds take another pitch for each Mii that has
  jumped in. citrusf2 plays the first jump-in. It also writes a file for each later one, such as
  SE_ANIM_CRUISER_JUMP_IN_jump_2.
- **Ultimate Angler's fever.** SE_FEVER_PULL_2 plays higher with each pull of a fever, up to the
  21st. citrusf2 plays the first pull. It also writes a file for each later one, such as
  SE_FEVER_PULL_2_pull_2.
- **Ultimate Angler's crowd.** The four SE_MIIS_VOICE effects pick their voices by how many Miis
  of three kinds watch. citrusf2 plays the fullest crowd. It also writes a file for each of the
  26 other crowds that the game can give, such as SE_MIIS_VOICE_crowd_a2_b1. The letters name
  the kinds, and the numbers their levels: 1 Mii, 2 to 6, or 7 to 10.
- **Two of Ultimate Angler's catch sounds.** SE_CATCHED_092 and SE_CATCHED_120 draw a random
  number as they start. The game plays SE_CATCHED_092 on about one draw in five and
  SE_CATCHED_120 on one in three. It plays a quieter sound on some of the other draws and nothing
  on the rest. citrusf2 starts each with a state of the random generator that plays the sound.
- **Flower Town's atelier music.** The game plays one group of tracks for each state of the
  atelier. citrusf2 plays the group of the state that the game sets most often.
- **Flower Town's colour wheel.** SE_COLOR_WHEEL_LIGHT_2 plays one note after
  SE_COLOR_WHEEL_LIGHT, and another note the next time. citrusf2 plays the first note. It also
  writes SE_COLOR_WHEEL_LIGHT_2_second with the other one.
- **Flower Town's watering music.** As the Mii walks, the game turns the whole piece down step by
  step, to silence after 30 steps. citrusf2 plays the pieces as they start, at full volume.

Three system titles of the console set the tracks of their music too: System Settings, the
Activity Log and Mii Maker. Given the sound archives of their European releases, citrusf2 plays
their music as the titles do. System Settings and the Activity Log each play three pieces from
one sequence. Each piece plays one group of the tracks of that sequence, and citrusf2 plays each
piece with its group. Mii Maker's first screen plays tracks 0 to 7 of its music, and citrusf2
plays those. Two later states play other mixes of it, with some tracks at lower volumes.
citrusf2 writes each mix as a file of its own: MEDIT_BGM_FACE_tracks_8_9 and
MEDIT_BGM_FACE_tracks_8_to_10.

In the MIDI files, the other tracks keep their notes at CC11 0.

Any other archive plays every track of every sequence.

### MIDI

Each sequence track gets a MIDI track and channel of its own. Channel 10, reserved for drums in
General MIDI, is allocated last. SoundFont synths use bank 128 for that channel. citrusf2 copies
the channel's presets there.

MIDI output preserves tempo changes and uses at least 7680 ticks per quarter note, with an
integer number of MIDI ticks per sequence tick. The game processes ticks in 4.89 ms sound
frames, and the DSP applies their changes at the next frame boundary. citrusf2 places events at
the start of the frame containing each tick, rounded to the nearest MIDI tick. This shifts the
whole sequence one frame earlier while preserving event spacing. At 120 BPM, rounding error is
at most 1/30 ms. Events never cross a loop marker when moved, and the loop keeps its contents. A
sweep or portamento given a portamento time moves on in every frame, between ticks too. The
sweep's pitch bends go at the start of each frame. A sweep goes on after its track closes, while
the note's release sounds, and after the sequence's last tick, at its tempo.

nw::snd applies track settings to notes at frame end. A note therefore starts with the final
settings of its tick, and MIDI controller changes are written before notes at the same tick.

| Game setting | MIDI output |
|---|---|
| Track volume, up to 127 | CC7 |
| Track volume above 127 × second volume × main volume × sound volume, plus legato velocity changes without region volume | CC11. As in nw::snd, CC7 and CC11 both act squared. Values are scaled for sequences exceeding MIDI's range (see [Differences from the game](#differences-from-the-game)). |
| Track pan | CC10, mapped to the SoundFont pan law |
| Pitch bend, sweep, portamento and legato key changes | Pitch bend, with RPN 0 range set per channel |
| LFO depth | CC1 = depth / 2, mapped to vibrato or tremolo in the SoundFont |
| Effect sends A and B | Reported. Send A becomes CC91 where the game puts a reverb or a delay on bus A, with the time of the game's effect (see [Reverb time](#reverb-time)). CC91 stays at 0 elsewhere. CC93 stays at 0 (see "Routing" under [Differences from the game](#differences-from-the-game)) |
| Immediate track silence | CC120 |
| Filters that change during sounding notes | CC102, mapped to SoundFont cutoff by a modulator |
| Track low-pass (0xd8), for SFZ | CC103 = 64 minus the argument, once a start's low-pass is added to the argument. Values <= 6 mean off, and values from 64 up play the lowest cutoff |
| Biquad filter (0xb4/0xb5), for SFZ | CC104 = filter value, where 0 means off |
| Instrument and track envelope, LFO, initial pan and filter settings | Bank select (CC0) and program change |

#### Reverb time

Each game sets up the effects on its aux buses in its code. For the games below, citrusf2 takes
the effect on bus A from a table read from each game's code. A MIDI file with a note that sends
to that effect starts with a Reverb Time message (General MIDI 2): the time in which the effect
falls by 60 dB, from a run of ntdlib's model of it on an impulse. For a delay, that's the time in
which its repeats fall by 60 dB.

| Game | Effect on bus A | Reverb time |
|---|---|---|
| Pokémon X, in the field | nw::snd's reverb with a fused time of 4.6 s | 4.16 s |
| WarioWare Gold | nw::snd's reverb with a fused time of 0.8 s | 0.83 s |
| The Legend of Zelda: Ocarina of Time 3D | nn::snd's reverb with its defaults | 3.86 s |
| System Settings, Mii Maker and the Activity Log | nw::snd's reverb with its defaults, computed as nn::snd's reverb of 2011 | 3.86 s |
| StreetPass Mii Plaza | nw::snd's reverb with its defaults and a damping of 0.55 | 3.96 s |
| Ultimate Angler | nw::snd's reverb with its defaults | 3.86 s |
| Monster Manor | nw::snd's reverb with a fused time of 2 s | 2.02 s |
| Feed Mii and Ninja Launcher | nw::snd's reverb with a fused time of 2.5 s | 2.50 s |
| Nintendo eShop | nw::snd's reverb with a fused time of 2.5 s | 2.44 s |
| Swapnote | nw::snd's reverb with its defaults | 3.85 s |
| Animal Crossing: New Leaf, DJ K.K.'s club | nn::snd's reverb with a fused time of 1.2 s | 1.18 s |
| Mario Party: Island Tour | a delay of 165 ms, with a feedback of 0.45 | 1.35 s |
| Super Mario 3D Land | a delay of 200 ms, with a feedback of 0.4 | 1.46 s |

Flower Town and Luigi's Mansion run the reverb and the delay of the 3DS's DSP firmware on bus A.
ntdlib has no model of either. Their files keep the sends with no Reverb Time message, and a synth
plays its default time. citrusf2 reports the effect as an approximation, and the reverb time where
it's unknown. So do the files of a game whose effects citrusf2 doesn't know, with `--reverb`.

A MIDI channel can play only one note per key. Repeated strikes that overlap, common in drums,
get extra channels called layers, with matching controllers, up to the 16-channel limit.

A MIDI channel has one set of controllers for all its notes. Each of the game's notes keeps its
settings. So while notes that the game plays differently from the track's later notes still
sound, the track goes on to another channel if one is left. Those notes are release tails
that the track has detached, and notes still sounding when a note starts that sweeps,
starts at a raised velocity or requires a level of its own. A note whose pitch LFO changes while
it sounds goes on a channel of its own too. The channel's pitch bends follow the LFO (see "LFO
settings" under [Differences from the game](#differences-from-the-game)). Like a layer, each
channel gets a MIDI track named after the sequence track.

### SoundFont

Each distinct combination of bank instrument and track settings becomes a preset. Instrument
regions become zones with:

- Key and velocity ranges resolved by nw::snd's first-match rules.
- The region's sample, root key, tuning, linear volume and pan.
- Envelope parameters after track overrides, timed in 5 ms steps per 4.89 ms sound frame.
  nw::snd's attack is exponential in decibels. The linear SoundFont attack is fitted to it at
  0.55 of its duration. A note that the game releases during its attack gets a longer attack
  in a preset of its own. That attack reaches the game's level when the note is released, and
  the release starts from that level. SoundFont decays and releases fall 100 dB in 101.6 s at
  the slowest, and the game's slowest take up to six times as long. Such a decay gets a longer
  hold, up to SoundFont's limit of 18 s: half the time by which the game's decay reaches its
  sustain level later. The note is then as far above the game's level at the end of the hold as
  below it when its decay reaches the sustain level. Such a release plays at SoundFont's
  slowest. The SFZ files keep the game's times.
- Key groups mapped to exclusive classes.
- Loops repeated as needed to meet SoundFont padding rules: 8 samples before, at least 32
  within, and 32 after. This preserves playback.
- Continued playback for regions that ignore note-off. Their MIDI notes end when the game
  would release them, with release settings that also preserve decay after a repeated strike.

citrusf2 reads CSAR 2.x archives and embedded CSEQ, CBNK, CWAR and CWAV files. Supported wave
encodings are PCM8, PCM16, DSP-ADPCM and IMA-ADPCM. Banks and wave archives stored only in CGRP
groups are also supported. Groups can have wave archives of their own. Copies of a bank in
different groups can then reference different files. citrusf2 uses the first group's copy. The
copies play the same waves.

## SFZ files

SoundFont has one two-pole low-pass filter per voice. It cannot reproduce the game's high-pass
or band-pass presets and only approximates the one-pole track low-pass. SFZ supports all of
these. For SFZ players, citrusf2 also writes:

- `sfz/<sequence>/Track <n>.sfz`: instruments for MIDI `Track <n>` and its layers, for each
  active sequence track.
- `sfz/samples/`: 16-bit WAV samples shared by all sequences in the archive. Stereo channels
  are separate files, panned left and right.

SFZ players ignore MIDI channels, and each file contains one instrument. Load the MIDI in a DAW
and assign an SFZ player, such as sfizz, to each track with its matching file. The player tested
is sfizz 1.2.

Presets use program change, plus bank select (CC0) when a sequence has more than 128 presets.
Regions match the SoundFont, with these differences:

- **Filters.** sfizz's `lpf_1p` matches the track low-pass. `lpf_2p`, `hpf_2p` and `bpf_2p` match
  the biquad presets coefficient for coefficient at the DSP rate. When both filters are active,
  they run in series. CC103/CC104 and SFZ curves map track values to cutoff, resonance and gain,
  including changes during notes. An inactive low-pass stays at sfizz's maximum 20 kHz cutoff.
  That cutoff attenuates 10 kHz by about 0.5 dB and 16 kHz by 1 dB. SFZ has no biquad bypass
  equivalent to the game's value 0 or absent preset. Instead, CC104 selects filtered or
  unfiltered regions at note-on, and that choice lasts for the note. A note takes the choice
  that its sound frame ends with. The game's notes do the same. Each track uses its first biquad
  type. Later types are omitted and reported.
- **Envelopes.** As in the game, decays and releases fall linearly in dB. The documentation's
  curve falls by a factor of e^-8 over the specified time. That's 69.49 dB. The files give the
  game's time for that fall. Attack uses the SoundFont fit described above.
- **LFO.** SFZ uses a sine, matching the game, and supports pan LFO.
- **Pan.** A curve maps CC10 to `(value - 64) / 64`. That's the SoundFont convention that the
  MIDI output uses.
- **Level.** SFZ region `volume` restores any gain lost when scaling MIDI CC11. Playback then
  keeps the game's level.
- **Controllers.** CC7, CC10 and CC11 act at once, without sfizz's default 10 ms smoothing. A
  note whose track sets its volume or pan in the tick it starts then begins at that level and
  pan.
- **Loops.** sfizz crossfades the loop end with data before the loop start over at least 1 ms.
  Samples include 4 ms of repeated loop data before the start, and the crossfade can't be heard.
- **Key groups.** A note of a key group ends the group's other notes with the game's fade at
  release rate 126 (`off_mode=time` and `off_time`). A SoundFont's exclusive class can't set
  that fade.
- **Interpolation.** A region that selects linear interpolation on the DSP gets sfizz's linear
  one (`sample_quality=1`). One that selects none plays the nearest sample (`sample_quality=0`).
  The DSP does the same. Other regions use sfizz's default, a cubic interpolation. Cubic
  interpolation is the closest sfizz has to the DSP's polyphase filter.

Six sfizz 1.2.3 quirks affect playback:

- **Decays and releases.** sfizz ends them sooner than the documentation's curve. Over the
  specified time, sfizz falls by a factor of e^-9: 78.17 dB. Where the game has fallen 40 dB,
  sfizz has fallen 45 dB.
- **Sample rate.** Loading a file configures its filters for 48 kHz. A subsequent sample-rate
  change corrects them. At other rates, load files before setting the rate. `sfizz_render` and
  `sfizz_jack` set it first. `sfizz_render` defaults to 48 kHz unless told otherwise.
- **Streaming.** During offline rendering, streamed samples can fall silent after their
  preloaded portion. The files request full loading with `hint_ram_based=1`. sfizz prints
  "Unsupported value for hint_stealing: 1" for this. The message is harmless.
- **Mono samples.** sfizz pans a mono sample by the sin/cos law and then raises both sides by
  3 dB. Every sample of the files is mono. Every region therefore plays 3.0 dB above the game's
  level, at every pan. The balance of the mix stays the same. Lowering sfizz's volume by 3 dB
  gives the game's level.
- **Repeated keys.** A key group in sfizz never cuts a note of the same key as the new note. The
  documentation's `off_by` cuts it. A key of a group struck again therefore leaves the earlier
  note playing in sfizz. The game fades that note out at release rate 126.
- **Short decays and releases.** sfizz makes each decay and release last at least 6 ms. The
  documentation sets no such floor. A shorter time plays over 6 ms.

The opcodes follow their documentation at sfzformat.com, with these exceptions:

- **Long decays and releases.** A decay or release can last longer than the documented limit of
  100 s. The game's envelope falls that slowly. sfizz 1.2 plays the time as written.
- **Loud regions.** A region's `volume` can be above the documented limit of 6 dB. sfizz 1.2
  accepts volumes up to 48 dB.
- **Low resonances.** The game's biquad presets have resonances down to -46 dB. The documented
  range starts at 0 dB. Each biquad track's curve reaches resonances below 0 dB. sfizz 1.2 plays
  those resonances.
- **A wide resonance amount.** Biquad type 5 has steps down to -46 dB. A track of that type
  moves its resonance in units of 50 dB. The documentation gives the amount a range of -40 to
  40 dB.
- **High cutoffs.** A region pitched far up can get a low-pass cutoff above half the output's
  sample rate. The documentation gives half the rate as the limit.
- **No interpolation.** A region that selects no interpolation gets `sample_quality=0` (see
  "Interpolation" above). The documented range starts at 1.
- **Wide bends.** A track that bends by more than 96 semitones gets `bend_up` and `bend_down`
  beyond the documented limit of 9600 cents.

## Differences from the game

citrusf2 reports approximations for each sequence. Some behavior cannot be represented exactly
in MIDI, SoundFont or SFZ:

- **Per-note pitch.** Game sweeps, portamento and legato key changes affect individual notes.
  MIDI pitch bend affects the whole channel. When a note sweeps beside another note still
  sounding, the sweeping note goes on another channel (see "MIDI").
- **Legato.** Tie/mono normally continue the existing note, with pitch bend for key changes
  and CC11 for velocity changes. A note that legatos take above its velocity starts at the
  highest velocity they reach if the instrument plays the same region at that velocity. CC11
  lowers the note until then. Otherwise CC11 goes above 127 (see "Volume
  limits"). CC11 would lower any other note on the channel too. Beside another note's release,
  such a note goes on another channel (see "MIDI"). When no channel is left, a rising legato
  requires a new MIDI note. A changed envelope or LFO preset always requires one. The new note
  restarts the sample and envelope. The game would continue them.
- **Detached notes.** Toggling tie/mono, muting with release or restarting a track detaches its
  sounding notes. They finish releasing with their old settings. In MIDI they keep those on a
  channel of their own (see "MIDI"). When no channel is left, they stay on the track's channel
  and receive later changes. Changes affecting a detached note above -40 dB are reported.
- **Combined pan.** nw::snd adds region pan, track initial pan and track pan before applying
  its pan law. Synths receive track pan separately through CC10 and combine it with zone pan
  using the synth's pan law. For example, a region at +0.38 on a hard-left track is 6.3 dB left in
  the game but 14 dB left in FluidSynth.
- **Pan curves and modes.** citrusf2 always uses the default curve and dual mode. Other curves
  and balance mode, which pans stereo channels together, are reported.
- **LFO settings.** Notes keep the speed, range, type and delay their track has at the end of
  their note-on's tick. That's when the game first gives them to the note. The game updates
  these during playback. A note whose pitch LFO changes while it sounds goes on another channel
  (see "MIDI"). Its preset there has no LFO. The channel's pitch bend adds the game's LFO value
  in each sound frame. When no channel is left, the note keeps its note-on settings. citrusf2
  reports that. A note whose volume or pan LFO changes is reported too. Depth changes work
  through CC1.
- **Deep tremolo.** The game's volume LFO can lower a note as far as silence but raise it by
  no more than 6 dB. The SoundFont and SFZ LFOs swing as far up as down. A volume LFO deeper
  than 6 dB is kept to 6 dB and reported. Such an LFO then dips less than in the game.
- **SoundFont filters.** The two-pole low-pass closely matches the biquad low-pass. For the
  one-pole track filter, the two-pole one passes slightly more just above cutoff and less in the
  top octave. Its slope is twice as steep. Cutoffs are fitted by ntdlib's
  `tools/sequence_export/filter_tables.py`. High-pass and band-pass are omitted. Two active
  low-passes use the lower cutoff. SFZ has all these filters.
- **Track volumes from the game's code.** A game's code can mute, silence or turn down some
  tracks of a sequence as it plays. Some games change them as the game goes on. citrusf2 plays
  every track at the sequence's volumes. The exceptions are Island Tour's menu music and two of
  its minigame pieces, Ocarina of Time 3D's Lon Lon Ranch music, three jingles of WarioWare Gold,
  Animal Crossing: New Leaf's museum and café music, two pieces of Tomodachi Life, Mario Kart 7's
  Music Park beat, StreetPass Mii Plaza's SEQ_USAGI, some music of Ultimate Angler and Flower
  Town, and the music of System Settings, the Activity Log and Mii Maker (see "Sequence
  playback"). Those play in one of the game's states. Island Tour's menu music and the two
  minigame pieces, New Leaf's café music, the two pieces of Tomodachi Life, the Music Park beat,
  SEQ_USAGI, Mii Maker's music and Ultimate Angler's reeling music, ending and home ambience also
  get a file for each other set of tracks. No file changes its tracks over time.
- **Routing.** Surround pan and main send are omitted. Pan LFO is omitted from SoundFont but
  included in SFZ. A game's code puts the effects on effect buses A and B. A send to a bus
  without an effect reaches nothing. citrusf2 reports the sends. WarioWare Gold and The Legend
  of Zelda: Ocarina of Time 3D put a reverb on bus A. Pokémon X puts one there in the field.
  StreetPass Mii Plaza puts one there too. So do five of its add-on games: Ultimate Angler,
  Flower Town, Monster Manor, Feed Mii and Ninja Launcher. System Settings, Mii Maker, the
  Activity Log, Nintendo eShop and Swapnote put one there as well. Animal Crossing: New Leaf
  puts one there in DJ K.K.'s club. The game sends his music to it at 0.4 on top of each track's
  send. citrusf2 adds the same send. Mario Party: Island Tour, Super Mario 3D Land and Luigi's
  Mansion put a delay on bus A. For these games, citrusf2 writes send A as CC91, with the reverb
  time of the game's effect (see [Reverb time](#reverb-time)). The synth's reverb isn't the game's,
  and a synth plays a delay's send as reverb. The Plaza's sound test is the only place that plays Flower
  Town's `SOUNDLIST_` pieces, and it plays them dry: their CC91 stays at 0. For every other game,
  CC91 stays at 0, and a synth's default sends then add no reverb either. `--reverb` writes send
  A as CC91 for a game that puts a reverb or a delay on bus A and whose effects citrusf2 doesn't
  know. Warrior's Way puts its reverb on bus B. Mii Force, Slot Car Rivals, Market Crashers and Battleground Z
  put a reverb and a delay on bus B. Mii Trek puts no effect on either bus. The Legend of Zelda:
  Majora's Mask 3D puts nothing on bus A. Some games pick their effects for
  each scene. Animal Crossing: Happy Home Designer puts a reverb or a delay on bus A, by the room's
  ambient sound. The game sends the room's music to it at 0.38. The conversions play a room with
  the default ambient sound, "silence". That sound puts no effect on the bus. In a dream, New Leaf
  puts a delay on bus A in the town and its shops. The conversions play each sequence as it sounds
  outside a dream. Send B stays out. CC93 is a chorus send. MIDI has no controller for a delay.
- **Volume limits.** Archive sound volume, track volume, second/main volume and region volume
  can reach 255. MIDI CC7 expresses track volume up to 127. CC11 expresses the rest, also up to
  127. If
  necessary, all CC11 values are scaled equally. The tracks keep their balance, and the
  sequence's level falls. SoundFont also cannot amplify a sample: if any used region
  exceeds volume 127, every zone is attenuated equally to preserve region balance. citrusf2
  reports the reduction. SFZ restores the MIDI gain and keeps each region's original volume.
- **DSP output.** The DSP resamples each voice through one of three filters. The voice's rate
  decides which: the pitch times the wave's sample rate, over the output's 32,728 Hz. At a rate of 1
  or below, the filter loses about as much as the synths' interpolation. Above 1, and more above
  4/3, it cuts more of the highs. SoundFont zones and SFZ regions above a rate of 1 therefore have a
  low-pass whose cutoff tracks the key. ntdlib's `tools/sequence_export/resampling_filters.py` fits
  the cutoffs to the DSP's filters. The low-pass follows the rate at the zone's key, without bend,
  sweep or LFO. In the game, the filter changes whenever a bend, sweep or LFO moves the rate across
  1 or 4/3. A SoundFont preset whose filter changes during notes has no such low-pass. citrusf2
  reports the notes of such a preset above a rate of 1. In the SFZ files, a track that uses both the
  low-pass and the biquad has no filter left for it. Notes there that start with the biquad on get
  no resampling low-pass. Output limiting differs too. Region requests for linear or no
  interpolation are reported. The SFZ files follow them, and SoundFont synths use their usual
  interpolation.
- **Voice limits.** The game has 24 voices and drops notes when they run out. Synths usually have
  more. By default, citrusf2 keeps every note. `--voices N` drops notes as the game does. With
  `--voices`, if a track starts over 24 notes in one tick, citrusf2 keeps the first 24. The game
  keeps the newest. Without it, the limit is 1024 notes. After 24 legatos in a tick, the MIDI note
  continues with its existing preset and no gain above its starting level. Legatos that would
  otherwise require a new note are reported. The game's DSP has 24 voices too. A stereo note takes
  two of them. When they run out, the game drops more notes. citrusf2 keeps those notes with or
  without `--voices`.

SoundFont output follows the specification, apart from the zones' attenuation and the biquad
low-pass's resonance. Player differences remain:

- **Level.** FluidSynth runs the SoundFont low-pass filter on every note. That includes notes
  whose filter is open. The filter divides the level by the square root of its Q. FluidSynth
  converts the default resonance of 0 dB to a Q of 0.707. Every note therefore plays 1.5 dB
  louder than the SoundFont specifies. Multiplying FluidSynth's gain by 0.84 gives the specified
  level.
- **Reverb time.** BASSMIDI 2.4.16 follows the Reverb Time message in citrusf2's files. At
  1 kHz, its reverb falls in that time. Over all frequencies, it falls in 0.86 to 0.97 of the time.
  The Reverb Type message before it silences a reverb that still rings. A player that sends it
  again at the start of a loop cuts the tail there. TiMidity++ 2.15 follows both messages, but
  reads the time on another scale. FluidSynth 2.6.3 ignores both, and its reverb keeps one time.
- **Pan.** Pans are mapped from nw::snd's square-root law to FluidSynth's sin/cos law.
  TinySoundFont uses a square-root law, and its pans come out slightly narrower.
- **Envelopes.** Times follow the specification's 100 dB range. FluidSynth uses 96 dB. Decays
  and releases then fall 4% slower in decibels, and sustain levels are 4% shallower: -11.9 dB
  plays as -11.4 dB. FluidSynth also slows any release faster than 15.6 ms (-7200 timecents) to
  that time.
- **Tremolo.** In FluidSynth before 2.4.0, a volume LFO can't raise a note above full level. On
  a note that sustains at full level, a tremolo only dips. The game's tremolo swings as far up
  as down.
- **Attenuation.** FluidSynth, BASSMIDI and the E-mu chips apply 0.4 of a zone's initial
  attenuation. The specification calls for all of it. citrusf2 therefore writes 2.5 times a
  zone's attenuation in the generator, up to the generator's limit of 1440 cB. Those players
  play that limit as 57.6 dB. A modulator without a source contains any attenuation beyond
  57.6 dB. FluidSynth 2.4.5 and later apply that modulator. BASSMIDI and earlier versions of
  FluidSynth ignore it. A player that follows the specification plays every attenuated zone too
  quietly. TinySoundFont plays a quarter of the attenuation. Before 27 January 2025,
  TinySoundFont played 2.5 times the attenuation.
- **Low-pass level.** In FluidSynth, a note through the SoundFont's version of the biquad
  low-pass plays 0.85 dB below an unfiltered one. The game's filter lowers it by 0.5 dB.
- **Resonance.** FluidSynth, BASSMIDI and the E-mu chips play a resonance of r dB as r - 3 dB at
  the cutoff. The specification calls for r dB. citrusf2 writes the biquad low-pass's resonance
  for those players. A player that follows the specification plays 3 dB more at the cutoff.
- **Pitch.** FluidSynth rounds pitch down to whole cents. Fractional bends can be almost a
  cent flat. A long note's loop can then drift by up to 35 ms per minute against the game.
- **Key groups.** The game releases interrupted group notes at rate 126. They fade out in under
  40 ms. FluidSynth 2.4.3 and later cut such notes with -2000 timecents, about 0.3 s over the
  full envelope range. Earlier versions use -200 timecents, about 0.9 s. BASSMIDI ends them in
  about 4 ms.
- **Modulators.** BASSMIDI 2.4.16 ignores the CC1 and CC102 modulators. CC1 then gives the
  specification's default vibrato in every zone: 50 cents at CC1 127. A tremolo becomes that
  vibrato. Filters that change during a note stay open. TinySoundFont doesn't support SoundFont
  modulators. CC1 LFO depth and CC102 filter changes have no effect there.
- **Tempo changes.** FluidSynth rounds its position to the nearest MIDI tick at each change
  and restarts its clock there. This can advance playback by half a tick per change: 1/30 ms
  at 120 BPM with 7680 ticks per quarter note. TinySoundFont rounds tempo-change times down to
  milliseconds. Its playback runs ahead by about half a millisecond per change on average.
- **Note timing.** FluidSynth applies MIDI events at the start of each 64-sample render block.
  Notes can start up to 64 samples late, about 1.5 ms at 44.1 kHz.
- **Short notes.** FluidSynth holds every note for at least 10 ms (`synth.min-note-length`).
  Shorter notes therefore sound longer than in the game.
- **Program changes.** Apple's built-in synth, AUMIDISynth in macOS 27.2.1, resets a channel's
  volume, pan and expression (CC7, CC10 and CC11) when a program change selects another preset.
  AVMIDIPlayer and the players built on it, such as MinimalMIDIPlayer 1.13, use the same synth.
  MIDI 1.0 keeps the three controllers across a program change. A track in the MIDI files sets
  them at its start and selects its preset directly before its first note. In Apple's synth, the
  track therefore plays centred, at the default volume and expression, until the track sends them
  again. Each later change of preset does the same.

## Building

Requires C++20 and CMake 3.20 or later, with no other build dependencies. citrusf2 supports
macOS on Apple Silicon and Windows x64 with clang-cl. CI builds on both platforms and runs the
tests on Windows.

- **Windows:** install Visual Studio 2022 with "Desktop development with C++", including CMake.
  Add the "C++ Clang tools for Windows" component. Use Developer PowerShell or Developer Command
  Prompt.
- **macOS:** install Xcode command line tools (`xcode-select --install`) and CMake
  (`brew install cmake` or the installer from cmake.org).

citrusf2 builds on three libraries: seqlib, xsflib and ntdlib. The repository contains them as
Git submodules in `externals/`. Clone it with its submodules:

```sh
git clone --recursive <repository URL>
```

In a clone made without `--recursive`, run `git submodule update --init` first.

From the repository root:

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release
```

On Windows, the first command is `cmake -S . -B build -A x64 -T ClangCL`. It selects clang-cl
and 64-bit output.

`CMakePresets.json` has `release` and `debug` presets for the same steps, such as
`cmake --preset release`, `cmake --build --preset release` and `ctest --preset release`. The
presets require CMake 3.23 or later. They don't select clang-cl. On Windows, use the commands
above.

The executable is `build/citrusf2`, or `build/Release/citrusf2.exe` with Visual Studio. Xcode and
other multi-configuration generators also use `build/Release`. The Windows build links the
runtime statically. The executable then runs without runtime DLLs. CI uploads the Windows
executable as an artifact. macOS builds also produce `build/Citrusf2.app`. The app contains a
copy of the program, and you can move it elsewhere.

C++ formatting uses clang-format with the repository's `.clang-format`.

## Tests and tools

`ctest` runs the checks that require no game data: `citrusf2 --version`, the range of `--var` and a
unit test of the game profiles. The unit tests of the conversion are in seqlib and ntdlib. ntdlib
runs its converter tests with citrusf2's settings on synthetic 3DS sound archives. They cover the
archive and wave readers, the sequence player's timing, loops, legatos and limits, the envelope,
pitch and filter models, and the MIDI, SoundFont and SFZ files.

Other checks and tools:

- `-DCITRUSF2_TEST_ARCHIVE=path/to/archive.bcsar` adds a test that converts every sequence in
  that archive. Independent readers check each output file.
- seqlib's `seqlib_check` program checks the structure of SoundFont and MIDI files. Configure with
  `-DSEQLIB_BUILD_TOOLS=ON`, then build the `seqlib_check` target.
- ntdlib's `tools/sequence_export/filter_tables.py ctr <code.bin>` derives the SoundFont and SFZ
  filter tables from a locally supplied Pokémon X `code.bin`. Requires Python 3 and numpy.

The archive test and the filter tables require game files supplied separately. Neither citrusf2
nor ntdlib distributes them. Normal conversion requires only the input `.bcsar` archive. Some
games also keep sequences in group files (`.bcgrp`). Keep those beside the archive.

## Credits

The credits for the code that citrusf2 builds on are in the READMEs of its libraries.

## Licence

citrusf2 is under the [MIT](LICENSE) licence. The libraries it builds on, seqlib, xsflib and
ntdlib, are under the MIT licence too. One file of ntdlib is the exception: its DEFLATE decoder
is adapted from Mark Adler's puff and is under the zlib licence. `THIRD-PARTY-NOTICES.md` gives
their licence texts. Game data is not covered by this licence.
