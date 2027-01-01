# ACRE2 for TBDSpeak

[ACRE2](https://github.com/IDI-Systems/acre2), the radio mod for Arma 3, with [TBDSpeak](https://tbdspeak.com) instead of TeamSpeak. The mod stays as it is: this plugin takes the place of ACRE2's TeamSpeak plugin and nothing else.

Not an official part of ACRE2. Please report problems with this plugin here, not to the ACRE2 team.

## Using it

TBDSpeak 0.1.0 and later installs the plugin by itself. Start TBDSpeak, then Arma with ACRE2 and CBA. Without TeamSpeak on the computer, add `-skipAcrePluginCopy` to Arma's launch options.

ACRE2's TeamSpeak plugin uses the same connection to the game. To play through TeamSpeak, switch this one off in **Settings › Plugins**.

## How it is done

The sound and radio code is ACRE2's own, compiled to WebAssembly, so it sounds the same. New is what connects it to TBDSpeak.

| Folder | |
| --- | --- |
| `acre2/` | ACRE2's `ACRE2Core` and `ACRE2Shared` of [2.15.0.1066](https://github.com/IDI-Systems/acre2/releases/tag/v2.15.0.1066), with the changes in [CHANGES.md](CHANGES.md) |
| `plugin/main/` | the connection to Arma, the microphone, the channel, messages to other players, settings |
| `plugin/audio/` | runs ACRE2's sound engine for each voice |
| `plugin/compat/` | the few parts of Windows that ACRE2 needs |
| `plugin/kit/` | headers of the [TBDSpeak plugin kit](https://github.com/ilbinek/tbdspeak-plugin-kit) (MIT) |
| `test/` | see below |

## What differs from TeamSpeak

- The sound is stereo, not surround.
- Several loud voices at once distort less.
- TBDSpeak's volume for a person is applied after the radio, not before.
- Letting go of the radio key while holding the normal one keeps you speaking directly.

## Building

    python build.py

makes `build/acre2-<version>.tbdplugin`. It needs Python 3.12 and downloads its compiler, the [WASI SDK](https://github.com/WebAssembly/wasi-sdk). The same source gives the same file on the same system.

## When ACRE2 has a new release

ACRE2 warns players when the plugin and the mod have different versions, so every release of ACRE2 needs one here. `test/upstream.py`, which GitHub runs once a day, fails until then and lists what has changed.

1. Bring the changes in `ACRE2Core` and `ACRE2Shared` into `acre2/`, and those in `ACRE2TS` into `plugin/main/` where it does the same.
2. Set `MOD_VERSION` in `build.py`, `COMMIT` in `test/native.py` and `version` in `plugin/package/plugin.json`.
3. Update `CHANGES.md` and run the tests.

## Tests

    node test/order.mjs build/acre2      # late, lost and swapped messages
    node test/hostile.mjs build/acre2    # broken and malicious messages
    node test/limits.mjs build/acre2     # what must be refused

`test/compare.mjs` plays 27 scenes to this plugin and to the original and compares every message and sample. It needs Windows, Visual Studio and a clone of ACRE2:

    python build.py --folder --mod-version 2.15.0.1066
    python test/native.py build/original --acre2 ../acre2
    python test/voice.py build/voice.raw
    node test/compare.mjs build/acre2 build/original/reference.exe build/voice.raw build/out

## Licence

[GPL-3.0](LICENSE), as ACRE2. ACRE2 is the work of the ACRE2 Team and its contributors.
