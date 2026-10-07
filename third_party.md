# Third-party code

Fetched at configure time, not stored in this repository.

| Project | Use | License |
|---|---|---|
| [CLAP](https://github.com/free-audio/clap) 1.2.10 | The plugin ABI | MIT |
| [clap-wrapper](https://github.com/free-audio/clap-wrapper) 0.16.0 | Builds the VST3, AUv2 and standalone versions from the CLAP | MIT |
| [VST3 SDK](https://github.com/steinbergmedia/vst3sdk) 3.8.0 | Used by clap-wrapper for the VST3 | MIT |
| [AudioUnitSDK](https://github.com/apple/AudioUnitSDK) 1.1.0 | Used by clap-wrapper for the AUv2 | Apache 2.0 |
| [choc](https://github.com/Tracktion/choc) | The editor's WebView, JSON | ISC |

The standalone app also uses RtAudio and RtMidi through clap-wrapper (MIT-style licenses).
