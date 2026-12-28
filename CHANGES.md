# Changes to ACRE2's code

`acre2/` is `extensions/src/ACRE2Core` and `extensions/src/ACRE2Shared` of [ACRE2](https://github.com/IDI-Systems/acre2) at commit `549822e`, changed on 26 December 2026. The repository's second commit is exactly these changes.

**To build without Windows and threads**
- `compat.h`, `EntrantWorker.h`, `Lockable.h`, `ini.cpp`, `AcreSettings.cpp`, `SoundPlayback.cpp`, `Wave.cpp`: files in memory, no locks and no worker thread in WebAssembly
- `AcreDsp.h`, `NamedPipeServer.h`, `ping.h`: small fixes for another compiler
- `_CONSTANTS.h`: the version can be set when building

**Crashes and memory errors**
- `IMessage.h`, `TextMessage.*`, `ext_*.h`, `getClientID.h`, `loadSound.h`, `playSound.h`, `setMuted.h`, `setSetting.h`, `setTs3ChannelDetails.h`, `startRadioSpeaking.h`, `updateSpeakingData.h`: a message with missing or too many parts no longer crashes
- `Wave.cpp`: a sound file that claims to be larger than it is
- `BabbelEffect.h`, `FilterPosition.cpp`, `SoundMixer.cpp`, `SoundMonoChannel.cpp`: arrays freed as arrays

**Speed, with the same result**
- `AcreDsp.h`, `BabbelEffect.h`: sines from a table
- `SoundEngine.cpp`: no work for a volume of 1
