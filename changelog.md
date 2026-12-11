# Changelog

All notable changes to Wavelength Trance. Versions follow semantic versioning.

## [0.1.3] - 2026-12-11

### Fixed
- Windows: the editor was empty when opened a second time (FL Studio). Closing it told WebView2 to hide, and reopening made the window visible without the message that tells WebView2 to show again; the editor now sends it every time it is shown.

## [0.1.2] - 2026-12-11

The Windows editor: it shows up, opens again without taking the host down, and fits scaled displays.

### Fixed
- Windows: the editor was an empty grey window. WebView2 on Windows starts up a moment after it is asked for, and the page was loaded before it was ready, so nothing loaded; the page now loads when WebView2 says it is ready.
- Windows: closing the editor and opening it again could crash the host (reported in FL Studio). The editor now stays alive between opens, hidden and taken out of the host's window, so it comes back at once instead of starting WebView2 again; a host that destroys its window first gets a new one.
- Windows: the editor sizes itself for display scaling (125%, 150% and so on), from the host's scale or else the system's, instead of a fixed pixel size that cramped the page.

## [0.1.1] - 2026-12-11

Windows: the CLAP and VST3 for 64-bit Windows, alongside the macOS build. Plus an icon, and fixes to the editor's status, the arp and even unison counts.

### Added
- Windows: the CLAP and VST3 for 64-bit Windows 10 or later (`wavelength-trance-windows.zip`), cross-compiled with llvm-mingw and checked under Wine, where every factory preset measures the same as on a Mac. The editor runs in Microsoft Edge WebView2; it hasn't been tried on real Windows hardware yet. No standalone app on Windows so far.
- An icon: the app, the CLAP, the VST3 and the Audio Unit show the editor's two waves in neon on a dark tile in Finder, Spotlight and the Dock, instead of a blank one. `assets/icon.svg` is the source; `scripts/make-icon.sh` builds `assets/icon.icns`.

### Fixed
- The editor shows the loaded preset's name, the output meter, the voice count, the trance gate's step and changes the host makes. The plugin's status report put dots where its JSON needed commas, so the page dropped every one.
- The arp no longer plays a chord's first note twice (at Octaves 1) when the chord's notes arrive together: they reach it one at a time, and the order restarted from the top after the first. A changed chord now carries on from the note that played last.
- A chord placed on a beat no longer fires two arp steps at once at tempos where a beat isn't a whole number of samples (140 BPM at 48 kHz): it arrives a fraction of a sample before the grid line, and the arp scheduled its second step on that line. The factory arps measure 0.1 to 0.4 dB quieter for it.
- Unison with an even number of voices no longer plays one of the middle pair at full level and the other at the Blend level, which leaned the image to one side. (The factory presets all use odd counts and sound the same.)

## [0.1.0] - 2026-10-11

The first release. A trance synthesizer as a CLAP, VST3, Audio Unit (AUv2) and standalone app for macOS (universal: Apple silicon and Intel, macOS 11 or later), plus the same engine and editor running in a web browser.

Highlights:
- Two unison oscillators (up to 9 voices each, a JP-8000-style supersaw, FM from A to B), a sub oscillator and stereo noise.
- Filters: a 4-pole ladder, a 303-style Acid mode, a state-variable filter (LP 12, BP 12, HP 12, notch) and a Vowel filter.
- Three envelopes, two LFOs, an 8-slot mod matrix (15 sources, 40 destinations) and four named macros per preset.
- An arpeggiator with a 16-step pattern of rests and accents, a 16-step trance gate, and sidechain-style pump.
- Effects: distortion (soft, hard, tube, wavefolder, bit crusher), chorus (classic or Juno-60 style ensemble), phaser, delay (ping-pong, stereo or mono), an FDN hall reverb, EQ, master width and an output limiter. The low end stays mono below about 110 Hz.
- 54 factory presets in ten categories, levelled so browsing doesn't jump in loudness; user presets as JSON `.wtpreset` files.
- An HTML editor in a WebView, and a computer-keyboard piano in the standalone app (Caps Lock).
- CLAP preset discovery, so hosts that read it (Bitwig Studio, Wavelength) list the factory and user presets and load them by name.

### Added
- The browser version (`web/`, built with Emscripten): the plugin's engine compiled to WebAssembly and run in an AudioWorklet, its own editor page unchanged, a loop player that plays each preset category's test pattern, the computer keyboard and an on-screen piano, Web MIDI, user presets kept in the browser, and Download preset for a `.wtpreset` the plugin loads. `web/smoke.mjs` renders every preset through it and compares it with the plugin.
- `scripts/build-release.sh`: the macOS universal build, signed ad hoc, zipped with the licences of everything linked in, and the browser demo as a second archive.
- A CLAP tail length (the amp release, the reverb's decay or the delay's repeats, whichever is longest), so offline renders and hosts that suspend idle plugins keep the tails.

### Fixed
- Stopping the transport no longer strands the arpeggiator: its clock carries on from the song position instead of jumping back to an old free-running position, which left a note hanging and the arp silent for up to minutes (or fired a burst of steps).
- The plugin no longer goes to sleep between delay echoes: it waits until the output has been silent for longer than an echo takes to come round, and a closed post-effects gate no longer hides a tail that is still ringing.
- A macro name with an emoji or accented letters is no longer cut in the middle of a character, which stopped the editor updating and could save garbage into the project.
- A deeply nested or oversized `.wtpreset` (or project state) is refused instead of crashing the host when the preset folder is read.
- Saving a user preset never overwrites a different one: a name that differs only in case (on a case-insensitive disk) or in a character file names can't hold gets a number, non-ASCII names keep their letters, and Windows device names (CON, NUL...) are avoided.
- A new chord no longer resets the free-running clock under a latched arp in a rest (it went silent for seconds).
- The sub oscillator stays in range at extreme pitches (a high key with transpose and bend made it run away and drown later notes in limiting).
- The reverb sends each side's input into the lines that side's output reads, as designed (a left-panned sound's early reverb came out on the right).
- The mono low end no longer smears the stereo image above 110 Hz: hard-panned sounds leaked into the other channel.
- The arp's rests and accents follow the song position while the host plays, as the readme says; turning Latch off keeps the arp playing only the keys still held.
- Wildcard note events: a note-off on channel -1 releases the note, and a choke for key -1 stops everything, the arp too. A note-off with a note id releases only that note when two overlap on one key.
- The bit crusher and the sustain glide sound the same at every sample rate.
- Factory presets load by name through preset discovery, so later versions can add presets anywhere in the bank; the editor fetches the preset list again when it changes (another instance saved one), and a host change that lands right after a knob edit is no longer lost.
- Value text and typed values work under a host's locale that writes a decimal comma, and unit suffixes are case-insensitive ("6K").
- The standalone app has a valid bundle identifier (`run.wavelength.trance.standalone`).
