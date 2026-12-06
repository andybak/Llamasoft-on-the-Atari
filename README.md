# Llamasoft on the Atari 3.0

![Llamasoft on the Atari](res/cover.png)

**Jeff Minter's Atari ST, Falcon and Jaguar games, remastered for modern screens and pads, with the original
game code running untouched underneath.**

(Until 3.0 this was *Llamasoft on the ST*. Then a Falcon game and a Jaguar cartridge moved in.)

New in 3.0:

- **Llamazap** (Atari Falcon030, 1993): Minter's Falcon shooter, 25 stages over five levels. Playing it
  properly used to mean a Falcon with an Atari Jaguar pad plugged in, because its power-ups are bought on the
  Jaguar pad's number keypad. Here it's complete on any pad, remastered like the ST games.
- **Defender 2000** (Atari Jaguar, 1996): Llamasoft's Jaguar remake of Defender (Classic, Plus and 2000 modes),
  with its own native renderer: smooth motion, wide screen and high-resolution art.
- **Savestates in every game**, real disk labels on the carousel, and a tidier settings panel.

Ten games from Llamasoft's Atari years. From the ST:

- **Llamatron: 2112**
- **Super Gridrunner**
- **Trip-A-Tron**, the light synthesiser
- **Revenge of the Mutant Camels**: the 1 MB STE version and the TT Megamix
- **Andes Attack**
- **Defender 2**: Defender, Defender II and Stargate
- **Photon Storm**
- **Hardcore**, Yak's unfinished evaluation demo

From the Falcon030 and the Jaguar:

- **Llamazap** (Falcon030)
- **Defender 2000** (Jaguar cartridge)

Top features:

- **An interpolated, unlocked frame rate:** sprites drawn at four times the ST's resolution and moving at
  your monitor's full refresh rate.
- **CRT+ and CRT++:** an accurate, beautiful CRT, or a Llamasoft-inspired psychedelic facelift.
- **Pad controls tuned by hand for every game:** each one designed and play-tested by a human for how these
  games feel on a modern controller.
- **Trip-A-Tron, fully working:** with a custom music-reactive module that plays along with whatever your
  PC is playing.
- **Per-game settings** a settings panel accessed with the Back button, enabling graphical tweaks on the fly and per-game control remapping.

All of it responds to the pad quicker than the games did on a real ST thanks to emulation run-ahead.

A hobby project, not affiliated with Jeff Minter or Llamasoft.

## The game is the original: the remaster sits on top

This isn't a remake, a rewrite or a reimplementation from memory. Each game is the original 68000 program,
byte for byte, running in a small Atari ST built into the app (for Llamazap, a small Falcon030; Defender 2000 runs
on an emulated Jaguar). Every wave, enemy pattern, sound and score is the game's own, computed the way it was in
1991.

The remaster sits on top of that and doesn't touch it. The app follows the game as it draws: each time it puts
a sprite on the screen, the remaster notes what it is and where it goes. Then it redraws those objects itself,
at 4x the resolution, interpolating them between the game's own positions. The game never knows: its memory,
its timing and its decisions are exactly what they'd be without the remaster.

Claude checked game by game:

- **Same picture:** with the remaster on, its picture composed at the ST's own resolution matches the
  original's pixel for pixel, over minutes of scripted play on every game.
- **Same game:** the game's memory with the remaster and run-ahead on is identical to a run without them.

Where we change something on purpose, it's listed below with the setting that turns it off.

## What's new in 3.0

### Llamazap, on any pad

Llamazap is Minter's 1993 shooter for the Atari Falcon030: 25 stages over five levels, each stage a different
style of shoot-'em-up, with Llamatron and Gridrunner turning up along the way. It was written for a Falcon with a Jaguar pad
plugged into its enhanced joystick port, and the pad's twelve-key number keypad is how you buy power-ups
mid-fight. That's what made it so awkward to play anywhere else. Here:

- **The app emulates a Falcon030 for it:** a 68030 at 16 MHz, 4 MB of memory, the VIDEL's 256-colour
  overscan modes, the blitter, and the Jaguar pad on the enhanced port. The game's DSP sound program is
  stood in for by our own mixer: its MOD music and effects, **in stereo**.
- **The keypad is gone, not lost:** hold **LB** and the game stops while a menu shows every power-up on
  offer, with the game's own icons, names and costs. Point the right stick at one and let go to buy it. Ships
  are picked with X, A and B, and R3 changes ship mid-game.
- **Twin stick on the Llamatron stages:** the right stick aims the three-way spread.
- **50 frames a second on every screen** (the original drew 25), with the **remaster and run-ahead**: an
  interpolated, unlocked frame rate, as for the ST games.
- **Its manual is included** (typed from the original's pages), and its manual-word protection check is
  answered for you.
- **START AT STAGE** in Settings lets you jump to any of the 25 stages. STOCK FALCON puts it back exactly as
  it was.
- Rumble, remapping, savestates and its own tuned CRT++ look, like the rest.

### Defender 2000, from the Jaguar

Llamasoft's 1996 Jaguar remake of Defender: Classic, Plus and Defender 2000 itself. It isn't an ST game, so it
runs as a program of its own (`d2k.exe`, on the Virtual Jaguar core) and the start screen launches it from a
Jaguar cartridge on the carousel. A native renderer draws the game's own objects:

- **Smooth motion:** the game updates 30 times a second; here everything moves at your display's rate.
- **Wide screen:** the game's world carries on past the 4:3 edges.
- **High-resolution art:** the cartridge's pictures, upscaled four times.
- CRT+ / CRT++, savestates, arcade thrust and reverse buttons, and its own settings menu on Back.

### Savestates, labels and a tidier panel

- **Savestates in every game:** four slots per game, kept on disk, from Settings or F2 / F4.
- **Real labels:** disks now wear scans of their real labels where they exist, and hand-drawn art where
  they don't.
- **The settings panel** puts savestates and the game's own settings first. B now only closes the panel; X
  leaves the game.

## The remaster

### CRT+ and CRT++

**CRT+** is an accurate, beautiful CRT, built for these games rather than borrowed:

- a soft electron beam, with scanlines that swell on bright colours just as a real tube's do
- an aperture-grille phosphor mask with colour bleed
- halation, the glow light makes as it scatters in the glass, computed from the picture in linear light,
  not painted on as a halo
- true blacks, and colour that blooms towards white at its brightest

The picture keeps its true size, in the shape it had on a UK TV in 1991.

**CRT++** is the Llamasoft-inspired facelift. It takes the feedback trails of Minter's light synths and later
games and puts them behind the action: bright things leave tinted trails that zoom, swirl and colour-cycle as
they fade. It adds a composite TV's colour bleed and a boosted glow. It's lurid, joyful, and on by default.

Each game ships with its own look, tuned by hand: the trail colour, length, zoom and glow suit that game. Every
setting can be tuned further in the settings panel, live, with the game paused behind it.

Both looks are also included as shader presets for **ShaderGlass and RetroArch** (`Extras\CRT shaders`, MIT
licence), so you can use them on everything else you play.

### An interpolated, unlocked frame rate

On a real ST these games updated the screen 13-25 times a second, and the busy waves stuttered. Here the
emulated processor gets more power during play, so every game draws all 50 of its frames a second. The game
logic still runs at exactly its original speed, because it was always timed by the 50 Hz display, not by how
fast the processor could draw.

The remaster then unlocks the frame rate entirely:

- Moving objects are drawn at **four times the ST's resolution**.
- They're **interpolated between the game's frames** at your monitor's refresh rate: 60, 120, 144, 240 Hz
  or more. Each object's position is worked out from a continuous clock for the exact moment a frame goes
  out, so the only limit is your display.
- On a variable refresh (G-Sync / FreeSync) screen every frame lands evenly.

It covers play, and also:

- title screens and attract demos
- the instruction scroller
- Photon Storm's bonus tunnel and warp
- Llamatron's wave-change zoom, which builds at the display's rate
- Camels' warp between oases
- Defender 2's end-of-wave screens
- Llamatron's high score entry, where the cursor glides between letters

Trip-A-Tron is the exception: it's a light synthesiser that paints straight into the screen, with no
sprites to interpolate, so it runs as it always did.

Some objects get more than interpolation:

- **Photon Storm's ship turns at its exact angle.** The ST could only show 16 pre-drawn steps.
- **Llamatron's analog shots fly at their true positions** rather than jumping a pixel at a time.

### Quicker than the real thing: run-ahead

Interpolating between frames normally costs a frame of delay. Run-ahead more than wins it back: every frame, a
copy of the machine runs one or two frames ahead with your controls, and you see that future. Measured on
Photon Storm with the default setting, the picture responds about **40 ms sooner than the original game did**
on its own hardware.

### Pad controls, tuned by hand for every game

These games were made for an ST joystick, a mouse and a keyboard. Each one has been given controls designed
for it, then play-tested on a real pad and the Steam Deck, and tuned until it felt right: dead zones,
response curves, how the thrust builds, which button does what. None of them is a generic joystick mapping.

- **Llamatron** is played the way it was meant, "Robotron style": left stick moves, right stick fires. Analog
  aim in any direction is an option. TEAM mode works with a second pad.
- **Photon Storm** becomes a true twin-stick shooter: steer and fly with the left stick, fire in any
  direction with the right. The original's smart bomb, boost and single-shot keys are on the triggers and
  shoulders.
- **Andes Attack and Defender 2** get arcade Defender controls: stick up and down, a reverse button, and
  analog thrust on the right trigger, where the squeeze sets your speed. Andes Attack's thrust builds frame
  for frame like the original's mouse button.
- **Super Gridrunner**, a mouse game, is steered with the stick, with a light inertia so the ship feels
  planted, and the nosecone on the shoulders.
- **The Mutant Camels** spit wherever the right stick points, in all 360 degrees.
- **Hardcore**'s guns follow the sticks.
- **Menus and high score names** all work from the pad, in every game.

Around all of that:

- **Remapping:** every button can be remapped per game in Settings.
- **Button names:** controls are shown as your pad names them (Xbox, PlayStation or Switch), with
  PlayStation's symbols drawn in.
- **Rumble:** read from the game itself: a lost life, a smart bomb, every kill, the Camels' pickups and
  Hardcore's puck.

### Trip-A-Tron, fully working, with a music-reactive module

Minter's 1988 light synthesiser runs complete:

- **It installs itself** on first use.
- **Its tool screens work:** the Sillyscope, Colour Cooker, sequencers, starfield editor and the rest, with
  their text labels drawn as GEM drew them.
- **Its KML programs run:** they're the scripts behind every effect.
- **Its manual is included:** in full, as text and PDF.

On a pad it becomes an instrument:

- the right trigger paints with pressure: a light squeeze for sparse pulses, a hard one for a flood
- effect and symmetry wheels on the shoulders, every key labelled with what it does in the loaded program
- a starfield you fly with the right stick
- gyro aiming on pads that have it

The **music module** is ours, after Minter's later "virtual light machines": it listens to whatever your PC is
playing and performs along with it.

- The light source dances to the bass and mids.
- Beats paint.
- Every few bars the palette and effect move on, and strong beats switch the symmetry.

Your own input always wins, so it's a duet, not a screensaver.

Trip-A-Tron's harshest flashing palettes are calmed into gentle pulses.

### Standalone native Trip-A-Tron port

In the ST emulator, hold **Option** (Mac) or **Alt** and press a number-row digit **0–9** to send the corresponding numeric keypad key to Trip-A-Tron. This also works with KML scripts assigned to keypad keys.

Build the `tripatron` CMake target and launch `build\tripatron.exe` on Windows or `build/Trip-A-Tron.app` on macOS. On Mac, place the original `game/Trip-A-Tron/TRIP1.TOS` next to the app (or inside `Contents/Resources`) to use the demo gallery. The native instrument runs
directly on Windows and needs no Atari disk. It implements three pattern types from the manual's Pattern
Edit chapter. With the collection's Atari data present, it opens the original demo banks automatically. **Decay** adds successive levels and shifts the colours
of the earlier points. **Expandor** moves each point along its own velocity vector until its lifetime
expires. **Line** repeats a colour mask from the cursor towards the centre of the canvas. Continuous painting starts a pattern every 20 ms. The window draws at its output resolution, with
Expandor motion interpolated between steps. The native player runs KML on eight channels at 50 ticks per second. Scripts use 320 × 200 coordinates and draw at the canvas resolution.

#### Playing and editing KML

1. Open **Scripts & Examples**. The browser opens on **KMLDEMO** if no bank is loaded. Click **Play** beside **Spinning line fan**, click its thumbnail, or press its original key, **1**. Use **Next** and **Back** to browse. **Stop** stops playback. **Unload** releases the keyboard assignments.
2. Select **DEMO1**, **DEMO2** or **FOR1024K** for the other original sets. The example buttons read the collection's Trip-A-Tron data. To use your own files, click **Open...** and choose a `.KML` bank or an `.EWE` macro with its companion files.
3. Click a card’s **View KML** to see that program’s source. **View KML** opens the editor with that key selected, and **Edit bank** opens the last triggered program. Select any of the 128 programs, edit its commands, and click **Apply and run**. Use **Key**, **Runs program** and **Channel** to change a binding. **Save bank as...** writes an Atari-format `.KML` file. Opening the editor with no bank loaded starts a blank bank.
4. For MIDI-driven scripts, select the MIDI input and output in the editor. The Mac version lists CoreMIDI sources and destinations, including virtual ports. `SYNTH` and `POLY` read notes and pitch bend. `SEND` and `LINK` exchange cursor positions between native players using a SysEx packet.

#### Dot shapes

Open **Dot settings...** in the relevant tool’s panel to choose **Square**, **Circle**, or **Soft circle**. Pattern editors place the button below size or lifetime controls. Sillyscope shows it for the selected trace in **Dots** mode, and Starfield places it on **Colour & trail**. **Dot size** sets the size in original ST pixels for Sillyscope and Line patterns. **Size scale** multiplies existing width and height for Decay, Expandor, and Starfield. **Softness** controls the feathered edge of a Soft circle from 0 (hard) to 100 (fully feathered). Each tool and Sillyscope trace has independent settings, saved in native patches. Unequal width and height produce ellipses.

#### Live Sillyscope

1. In **Scripts & Examples**, choose **DEMO2**, play **Cross-swept laser** (key **1**), then click **Sillyscope**. To start a fresh trace with no bank loaded, open **Tools → Sillyscope**.
2. Select **Trace 1** or **Trace 2** and switch it **On** to draw. The **Trace** tab controls the base waveforms, sweep, trail, and colour. **Geometry** controls amplitude, centre position, and phase. A fresh scope starts with sine-wave modulation of X phase at speed 1 and amount 128, so it animates immediately. Colour starts on wave 1 at speed 8 and amount 7, distributing palette slots 1–14 across the trace. A constant setup draws a static shape.
3. Open **Modulation** and click **Parameter** to see all ten targets and their current assignments. Choose a target, then a source waveform **1–8**. Each target has its own wave, speed, amount, and phase offset. **Speed** advances the modulator, **Amount** sets its range, and **Phase deg** adds a fixed offset from 0–359 degrees. The phase control stays still while **Now** shows the changing output. New live assignments use **Shared clock**, which keeps equal-speed modulators aligned regardless of when you select them. Their individual phase offsets establish the separation. **Independent** preserves a separate moving playhead. Shared clocks pause with their trace. Changing shared speed selects a new rate against the same timeline and can jump phase. Original KML oscillators keep their original independent timing until you explicitly change them. **Speed** supports hundredths below **1**, tenths from **1–10**, and whole steps above **10**, with extra slider travel around zero. Use the **− / +** buttons for precise steps. **Speed 0** pauses the modulator and negative speed reverses it. At 50 frames per second, speed **1** takes **5.12 seconds** per cycle, **0.5** takes **10.24 seconds**, **0.25** takes **20.48 seconds**, and **0.1** takes **51.2 seconds**. Colour in **Across scan** runs 32 times faster. Fractional rates use an exact accumulator and shared timeline. Fractional spatial modulation also interpolates wave samples, preserves fractional phase/sweep/amplitude/centre values, and draws at subpixel positions instead of snapping to original Atari pixels. **Now** shows fractional values where applicable. Palette indices and trail counts remain discrete. Original integer KML sampling and rendering are unchanged. For **Colour**, the timing button switches between **Across scan** (advance at every point, 32 times per frame) and **Over time** (advance once per frame). New live colour waveform assignments use **Over time**, which avoids skipping most colours when a zero-sweep beam places all 32 points on top of each other. The adjacent clock button toggles shared/independent timing. Native KML colour retains **Across scan** until explicitly edited. **Fixed value** holds the current output and preserves the waveform settings. **Waveform** restores them. **Reset target** releases only the selected parameter back to KML. The X/Y wave selectors on **Trace** choose the shapes being drawn. The source wave on **Modulation** changes the selected parameter over time. All selectors use the same eight editable wave tables.
4. Pick a colour or switch between **Dots** and **Lines**. Each adjustment takes control of that setting while KML continues driving the others. **Follow KML** releases all live edits on the selected trace. Live edits last until you release them, stop playback, or load another bank.
5. With a trace running, click **Edit** in the **Symmetry** strip. **Pre-sym** selects copies before the main plot effects, and **Post-sym** selects copies afterwards. **Dots** follow both stages when enabled. **Lines** always use the selected Pre-sym points, even when Pre-sym is off, and skip Post-sym and the other plot effects. Try **Four-way** on Pre-sym, switch it **Off**, then switch the trace between **Lines** and **Dots**. The dock and KML share these settings for both traces.


For a moving beam around a circle, choose sine for both **Trace** waves, set both sweeps to **0**, use equal Geometry amplitudes (for example **80**), and centre both axes at **0**. Zero sweep puts all 32 points of each frame at one location. Under **Modulation**, assign rising sawtooth (fresh slot **3**) to **X phase** and **Y phase**, with **Shared clock**, speed **1**, and amount **128** on both. Set their **Phase deg** offsets to **0** and **90**. The ramps advance both trace phases steadily with a 64-step separation, so the sine waves move a dot around a circle. Use **Dots**, choose a visible dot size, and raise trail length to retain an arc of previous positions. For a coloured beam trail, assign **Colour** to sine (fresh slot **1**), **Over time**, speed **1**, and amount **7**. Use rising saw (slot **3**) to visit the palette indices in order instead of moving back and forth through them. Speed **4** completes a revolution in about 1.28 seconds. Sweep **8** instead draws the whole circle in every frame, which looks static. Wave tables loaded from KML may use different slot numbers or shapes.

#### Waveform Builder and Oscillator FX

1. A fresh session fills slots **1–8** with sine, triangle, rising sawtooth, falling sawtooth, square, pulse, rectified sine, and sine with a third harmonic. Both Sillyscope axes initially select **slot 1**. The wave clocks start in **Loop** mode at **10×**, with **0°** phase and **10%** amplitude on each destination. Open **Tools → Waveform Builder**, select wave **1–8**, and drag across the graph. Each wave has 256 signed samples. The shape buttons replace the selected wave. Click **Try in scope** to see it drive a trace. To edit an original example, play **DEMO2 → Cross-swept laser**, open **Sillyscope**, then click **Waves** to draw directly into the trace's X wave.
2. To add a sine wave to the mouse position, open **Tools → Oscillator FX**. In **FX routing**, select **Wave 1**, then choose **Destination → KML cursor X**, **Mouse X** and **Raw**. Drag **Amplitude %** fully left to keep the brush on the pointer. Click **+** once for **1%**, which moves the brush one Atari pixel to either side. **25%** gives a swing of about 32 pixels. **Reverse** flips the direction. Move onto the canvas to see the brush crosshair oscillate. Hold the left mouse button and drag vertically to paint a sine wave. For independent vertical sine modulation, select **Wave 2**, choose **Sine** in **Draw wave**, then return to **FX routing** and choose **Destination → KML cursor Y** with **Mouse Y**. For a circular motion in Atari coordinates, keep the two sine waves at the same speed and amplitude and set Wave 2’s **Clock → Phase (deg)** to **90**.
   The cursor routes set the position of each new stroke. **Drawing X offset** and **Drawing Y offset** shift existing marks too. For these destinations, use **Constant** with a value of **0** to add only the wave.
   The destination list labels active routes with their wave number. Select a free destination to move the current route there, or use **Add route** to drive another destination with the same wave. To free a destination for another wave, select it on its assigned wave and click **Off**.
3. In **Clock**, **Phase (deg)** shifts the selected wave live. **90°** advances by a quarter of the 256-sample waveform and **180°** by half. **Loop** starts automatically, including unused waves when you open Oscillator FX from a bundled demo. **Restart** returns a running loop to its selected phase offset. Raise **Multiplier** to speed up the selected wave. With a full 256-sample loop and **Ticks / step** at **1**, **8×** gives 1.56 Hz and **16×** gives 3.13 Hz. **Bounce** reverses at each end. **One-shot** waits for **Trigger** or a KML `GATE` command. In **FX routing**, each destination has its own base, wave, transform and amplitude. Choose **Off** to disconnect it. The clock and wave are shared by every destination that uses that slot.
4. In **Draw wave**, use **Save bank...** to keep all eight waves, their clocks and the routes together. Banks save in the original Atari `.WAV` format unless a wave uses an accelerated clock, has a nonzero phase, or a route is set to **0%**. Those settings are stored in a native trailer. **Open bank...** loads them into the current session while KML keeps playing. Loading another demo also loads that demo's wave settings.

#### Live Starfield

1. Open **Tools → Starfield** to start a fresh starfield with no bank loaded. To edit an original example, open **Scripts & Examples → DEMO2**, press **Z** for **Sine-wave star trail**, then click **Starfield**.
2. On **Emitter**, choose **Click to place** or **Follow mouse**. In placed mode, drag the center to move it or the edges to resize it. The **Width** and **Height** sliders work in either mode. **Point** collapses the area and **Full canvas** expands it. **Random** scatters new stars across the area, **Sweep** visits a grid row by row, and **Orbit** takes 32 emissions to go around an ellipse. Each star keeps its own trajectory when the emitter moves.
3. Under **Motion**, change the X, Y and Z velocities. **Spin deg/s** rotates each star around the starfield pivot before depth projection. Zero stops rotation. **+** adds one degree per second. **Reverse** changes direction. **Fine 360** covers up to one turn per second and **Full 9000** covers the original speed range. KML retains its original units of 1/256 turn per 20 ms tick. **Interval** sets the time between automatic emissions in those ticks.
4. Under **Colour & trail**, choose the palette range, star dimensions and **Trail length**. A length of **0** shows only the head. **127** keeps about 2.5 seconds of movement at 50 ticks per second. The **Symmetry** dock mirrors each star and its full trail, including stars already on screen. **Stop emission** lets existing stars finish. **Clear stars** removes them immediately. **Follow KML** gives control of the settings back to the running program.

#### Video Sequencer (VSEQ)

1. Open **Tools → Video Sequencer**. With a KML demo running, click **Capture live frame**. While painting, press **Ctrl+Enter** on Windows or **Cmd+Return** on macOS to capture under the pointer. Each frame keeps the canvas resolution and colours from that moment.
2. Click a thumbnail to inspect it on the canvas. **Prev** and **Next** step through the sequence. **Move earlier**, **Move later**, and **Remove** act on the selected frame.
3. Set the frame rate and click **Play**. **Loop** repeats the sequence, and **Pause** holds the current frame. **Live canvas** returns to the running instrument. Captures stay available when you switch tools or KML banks during the session and are cleared when you quit.

#### Painting and pattern controls

1. Hold the left mouse button and move to paint. Release it and click **Loop last** (or press **L**).
   The gesture repeats at the speed you drew it. Paint another stroke to replace the loop.
   **B** switches between continuous painting and burst timing. The default burst alternates one
   paint tick with one rest tick. Click **Timing** in the Gesture strip (or press **T**) to adjust
   **Paint** and **Rest** in 20 ms ticks. Changing a duration switches to timed mode. Zero rest paints
   continuously. Zero paint with a nonzero rest suppresses new patterns. The cycle display follows
   the gesture, and each stroke or loop pass starts on its first tick.

   The original demo has 30 Decay patterns, 60 Expandors and 16 Line masks. At startup the app
   reads `DEMO.PAT` from the collection's `game/Trip-A-Tron/TRIP1.TOS` relative to the executable.
   You can also put an extracted `DEMO.PAT` beside the executable or use **Files → Open patch or Atari file...**
   to import an Atari `.PAT`. Import replaces the three banks and keeps the current palette.
   Without Atari data, the app starts with one native example per type.

   Click **Bank** in the Pattern strip to see the slots for the current pattern type. Click a
   thumbnail to switch the live pattern, or use **[** and **]** while painting or looping.
   **Duplicate** copies the current slot so you can edit a variation. **New blank** starts an
   empty pattern. Click **Edit pattern** to work on the selected slot. Decay, Expandor and Line
   each have 64 slots and remember their own selection. **Remove** renumbers the slots that follow.
2. In **Expandor**, click **Add** to start a point at the centre, **Duplicate** to copy the
   selected point, or **Remove** to delete it. A pattern holds up to 16 points. Select a numbered
   tab below the grid and use the arrows to reach more points. Drag the hollow square to move the
   starting position or the arrowhead to change velocity. The swatches set the point's starting
   colour. **Pattern lifetime** sets how many velocity steps the pattern takes.

   Click **Rotate** to turn the whole Expandor pattern. Choose **Positions**, **Velocities**, or
   **Both**, select an angle, then click **Turn left** or **Turn right**. Positions turn around the
   crosshair. Click the grid to place it or **Centre pivot** to reset it. Velocity arrows turn around
   their own starting points. If a turn would exceed the editor bounds, try a smaller angle or a
   different pivot. **Edit points** returns to the point editor.

   In **Decay**, select a level thumbnail and click grid cells to add or remove marks. Right-click a
   mark's centre to edit its colour, width and height. Click **Levels** to insert a blank level after
   the selection, duplicate the selected level or remove it. **Edit marks** returns to the selected
   grid. A pattern can have 1–16 levels. Each level lasts one smoothing delay, including empty levels.

   In **Decay**, click **Rotate** and choose the current level or **All levels**. The grid previews
   the marks in that selection. Click a cell to set the pivot, choose an angle, then click **Turn
   left** or **Turn right**. Each mark keeps its size and colour as its centre moves. If two marks
   on one level would share a cell or a centre would leave the grid, choose another angle or pivot.

   In **Line**, select a step in the repeating mask, then click a colour or **Gap**. Rotate the mask
   to shift its colours along the line. **Maximum length** limits how far it draws from your cursor.
   **Endpoint** starts at the canvas centre. Raise it to connect to an earlier position in the same
   stroke (20 ms per step). **Line hold** sets how long each emitted line stays visible and shares
   the smoothing delay with the other patterns. Use the minus and plus buttons for single steps.
3. Click **Palette** and select a swatch to edit its RGB values. To blend between two colours,
   select the first, click **Fill gradient**, then click the other endpoint.

   Select cycle range **A**, **B**, **C** or **D** and drag across the lower swatches to set its span.
   Each range has its own speed, direction and play/pause button. A starts playing by default.
   Overlapping ranges rotate colours in A–D order. **Pause all** or **C** freezes the combined palette.

   Click **Edit** in the **Symmetry** strip to choose a preset or switch individual copies on and off.
   The outlined square marks the original pointer position. Try **Quarter-turns** on a looping stroke
   to see four rotated copies, or **Eight-way** to add their reflections. Click the preset name in the
   strip to bypass symmetry and click **Off** to restore your selection. Close the side panel with its
   cross, or press **Tab** to hide or restore all controls.
4. **1 / 2 / 3** select Decay / Expandor / Line, **M** toggles reflection, **C** toggles cycling, and **Space**
   clears both the canvas and the recorded gesture. **F1** shows help, **F11** toggles fullscreen,
   and **Esc** quits.
5. **Undo** and **Redo** in the editor header step through the last 64 edits. A slider or arrow drag counts as one edit. **Ctrl+Z** undoes and **Ctrl+Y** or **Ctrl+Shift+Z** redoes (on Mac, **Cmd+Z** and **Cmd+Shift+Z**), including while a gesture loops. Opening a patch starts a fresh history.
6. Open **Files** in the bottom strip. **Save patch as** (**Ctrl+S** or **Cmd+S** on Mac) stores the three pattern banks and their selected slots, the palette,
   cycle settings, active pattern, symmetry selection, burst timing and smoothing delay in a named `.tripatch` file. **Open patch or Atari file...**
   (**Ctrl+O** or **Cmd+O** on Mac) recalls them. A recorded gesture stays in the session, so you can audition patches with the same stroke.
   Older patches open with their patterns in slot 1 of each bank.

### Kinder on eyes and ears

- **Flashes:** the full-screen white flashes and red strobes are removed. Some of them could be a real risk
  for photosensitive players. Trip-A-Tron's aggressive palettes pulse gently instead, and Hardcore starts
  with its strobes off. Gameplay is untouched.
- **Volume:** every game is brought to the same broadcast loudness (EBU R128), with a master volume, so
  switching games doesn't blast you.

### A proper home for them

- **The start screen:** the disks sit on a carousel with hand-written labels. The game you're pointing at
  plays live behind it.
- **How-to-play and docs:** each game has a how-to-play page and its own docs:
  - Yak's notes from the disks
  - Gridrunner's GAME SECRETS pages
  - the full Trip-A-Tron manual (text and PDF)
  - Photon Storm's manual
- **Settings:** one panel, reachable from any game, with the game paused behind it so you see what each
  change does.
- **Steam:** the program can add itself to your Steam library with its own art, and it plays on the Steam
  Deck.
- **Your own disks:** drop any other ST disk image into `game\` and it gets a disk of its own on the carousel.

## Respecting the originals: everything we changed, and how to undo it

| Change | Why | The original |
|---|---|---|
| All the speed-ups (CPU, frame rate, remaster) | - | Settings, the game's section: STOCK ST (your controls stay) |
| 50 frames a second in play | the ST couldn't keep up; the game's speed is unchanged | `--cpu=1`, or per game `grid_50fps=0`, `d2_50fps=0`, `photonstorm_50fps=0` |
| The remaster (4x, interpolated unlocked frame rate) | modern displays | F8 / Settings: the ST's own picture |
| Run-ahead | lower latency than the original | F7 / Settings: 0 |
| CRT+ / CRT++ | the look | F9 / Settings: off |
| Screen flashes removed or calmed | photosensitivity | `--flashes`, `trip_calm_background=0`, `hc_strobes=1`; Llamatron's kill flash alone: Settings, KILL FLASH (white, or a softer blue) |
| Photon Storm at any angle | twin-stick play | Y on its title: the original 16 directions |
| Llamatron analog aim | twin-stick play | off by default (RB on its title) |
| Andes Attack / Defender 2 arcade controls | pads have no mouse | Settings: CONTROL SCHEME; mouse and keyboard work as on the ST |
| Gridrunner: snakes shown 1.5 s before they drop | in the original they lurk half-hidden under the top rail, where shots can't reach, then drop with little warning | `--entry-lane` |
| Gridrunner: the level select unlocks the level you died on | the original unlocked the one before | `grid_unlock_level_died=0` |
| Defender 2 in its 60 Hz mode | the game's own option, as the arcade ran | `defender2_60hz=0` |
| Llamazap at 50 frames a second, remaster, run-ahead | as the ST games | Settings, LLAMAZAP: STOCK FALCON (the 68030's own 16 MHz, 25 a second) |
| Llamazap: the manual's word check answered | the code book isn't to hand | (a skip, not a choice) |
| Llamazap: power-ups bought from a menu (LB) | pads have no keypad | the keyboard's digits are still the keypad |
| Photon Storm: no crash in the warp | the original divides by zero about one warp in ten and crashes the ST | (a fix, not a choice) |
| The cracked releases' prompts and nag screens | these are the copies distributed today | their trainers are offered as options |

Nothing else changes: the enemies, waves, scoring, difficulty, sound and music are the originals'.

## Playing

Download the zip from [Releases](../../releases), unpack it anywhere and run `llamatron.exe`. Nothing to
install. The included `README.txt` has every game's controls and the settings. Settings and high scores are
kept in `userdata\` next to the exe.

The ST games come from the disks Jeff Minter distributes on his own site. Llamatron, Trip-A-Tron and Revenge were
shareware: "please spread this game everywhere". Some came on crack compilation disks; only the Llamasoft
games' own files are kept. Llamazap and Defender 2000 are long out of sale and are included as historic
artefacts.

## How it works

The app is a high-level Atari ST (and, for Llamazap, Falcon030): the 68000 runs on the [Musashi](https://github.com/kstenerud/Musashi)
interpreter, and the shifter, YM2149 sound chip, MFP timers, keyboard processor, STE DMA sound and enough of
TOS and GEM are emulated in C++. Defender 2000 runs on a patched [Virtual
Jaguar](https://github.com/libretro/virtualjaguar-libretro) core with our own renderer on top. The disks are read straight from .msa, .st and Pasti .stx images. SDL 3
handles video, sound and pads.

The remaster hooks each game's own drawing routines: sprite blitters, dot plotters, line and terrain drawers.
Each sprite's image is decoded once, by running the game's own routine on a scratch copy of the machine, then
cached as a texture. Objects are matched between frames and interpolated, and the CRT is a multi-pass GPU
shader chain. `CLAUDE.md` and `REMASTER.md` have the full notes, down to the addresses.

## Building from source

Requirements: Windows, Visual Studio 2026 with the C++ workload and its Clang/LLVM tools (CMake and Ninja
come with it), Python 3 (only for the tools).

```
git clone --recursive https://github.com/jedeyesniv-art/Llamasoft-on-the-Atari
cd Llamasoft-on-the-Atari
cmd /c build.bat
```

That gives `build\llamatron.exe`, `build\d2k.exe` and `build\tripatron.exe`. The collection looks for the disk images in `game\` next to the exe, the exe's folder,
or the nearest `Private\` folder up the tree. `Tools\package_portable.ps1 -Release` builds the release zip.

## Credits and licence

The games are (c) Jeff Minter / Llamasoft:

- Defender 2 was published by Arcadia (1990), Photon Storm by Arc (1990).
- Llamazap: (c) 1993 Atari Corp. Defender 2000: (c) 1995 Williams Electronic Games, licensed to Atari
  Corporation; Llamasoft's game, 1996.
- Llamazap's manual was typed in from the original's pages for this project.
- Trip-A-Tron's manual was transcribed by James "Piku" Grimwood (2003).
- Photon Storm's manual was typed in by Parasite of LSD.

This project's code is MIT No Attribution (see `LICENSE`); the CRT shader presets in `crt-shaders\` are MIT.
Third-party code: SDL (zlib), Musashi (MIT-style), SoftFloat 2b, ayumi levels (MIT), miniaudio (public
domain / MIT-0). `d2k.exe` includes the Virtual Jaguar core, so it is GPL-3 as a whole (its source is in this
repository: `src/d2k`, `third_party/virtualjaguar`). See `licenses\THIRD-PARTY-NOTICES.txt`.

Thanks, Yak. These games are as mad and as brilliant as they were in 1991 (and 1993, and 1996).
