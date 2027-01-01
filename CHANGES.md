# Changes to ACRE2's code

`acre2/` is `extensions/src/ACRE2Core` and `extensions/src/ACRE2Shared` of [ACRE2](https://github.com/IDI-Systems/acre2) 2.15.0.1066 (`e336ae3`), changed on 1 January 2027.

**To build without Windows, threads and exceptions**
- `compat.h`, `EntrantWorker.h`, `Lockable.h`, `ini.cpp`, `AcreSettings.cpp`, `RpcEngine.cpp`, `SoundPlayback.cpp`, `Wave.cpp`: files in memory, and no locks, worker thread or exceptions in WebAssembly
- `AcreDsp.h`, `NamedPipeServer.h`, `ping.h`: small fixes for another compiler
- `_CONSTANTS.h`: the version can be set when building

**Crashes and memory errors**
- `setMuted.h`: a message with an odd number of parts
- `TextMessage.cpp`: checks the right pointer
- `Wave.cpp`: a file that ends too early
- `BabbelEffect.h`, `FilterPosition.cpp`, `SoundMixer.cpp`, `SoundMonoChannel.cpp`, `Wave.cpp`: arrays freed as arrays

**Speed, with the same result**
- `AcreDsp.h`, `BabbelEffect.h`: sines from a table
- `SoundEngine.cpp`: no work for a volume of 1
