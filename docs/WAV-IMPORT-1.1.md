# 1.1 WAV import — development only

Owner decision: preserve frozen 1.0.0 in Final. Develop only on NEU branch develop/v1.1-wav-import; no public/private ROM or proprietary files copied. Original DOSBox-X/EMU8000, original driver, fast resident bank transport, class ID, parameter IDs and existing bank state v1–v6 remain unchanged.

## Milestone 1: non-RT conversion

WAV RIFF PCM16/24 or IEEE float32 (including supported extensible layouts), mono/stereo, direct sample rates 400–50000 Hz. Exact PCM16; deterministic round-and-saturate for higher resolution; no normalization. First preset bank 0/program 0; default root MIDI 60; optional integer unity note and single valid indefinite forward loop from smpl. No unsupported loop, pitch-fraction or high-rate approximation. Reject invalid data, unsupported encodings, too short samples and >28 MiB including 46 zero sample guards per channel. Maximum input 64 MiB. Stereo linked pair plus pan, actual original-driver joint triggering not verified. Sample length and loop margins from SoundFont specification (https://www.synthfont.com/SFSPEC21.PDF); do not infer playback correctness from structure.

## Next integration (not implemented)

- Extend compiled CMake dialog (not stale original P165 stub) with SF2/WAV picker; no change to faceplate. Non-RT worker prepares SF2; use the existing validated-byte/guest-ACK bank path. Preserve old bank on preflight or rejected transaction.
- Snapshot imported immutable SF2 plus name, digest and source-kind at the same accepted-state publication. State v7 only for WAV imports; keep existing v1–6 bytes unchanged for standard banks. Save payload length and exact digest; validate bounds, stream return and exact transferred count, full SF2 preflight and digest before any state mutation. Restore from embedded bytes independently of original WAV file and temporary files. No persistent filesystem dependency. Avoid copying big bank under audio/runtime lock; no audio-thread parsing/allocation/I/O. Host dirty notification on GUI thread after actual commit, even if program remains 0; no dirty echo on recall. Test autosave during pending bank change.
- High-rate sample conversion: separately choose and validate anti-aliasing SRC. Do not silently relabel or decimate. Drag/drop optional after basic flow.
- Test actual resident guest with authorized originals: distinct stereo tones and asymmetric transients, pitch across keys, unlooped duration and note-off, valid loops, repeated loads, rollback, recall after source deletion, two independent instances, offline/realtime/automation, ROM/SF2 regressions, CPU deadlines, real audio and Studio Pro. No final release until these pass.

## Evidence

Portable test target WavToSf2Test added with independent RIFF field and PCM checks, exact existing SF2 preflight and catalog, malformed/unsupported/NaN rejection, unchanged output and RAM boundary. Windows native playback and full integration NOT RUN. No Windows build until targeted converter checks pass.

Engineering reading checkpoint: prior completed ledger at docs/AUDIT-CONTINUATION-READING-LEDGER.md, current Engineering 9c25c35b2fcd1f97fc1db2149365c72bdb0a2cd8. START-HERE reread; compared mandatory blobs to 53b10bd4, only ENGINEERING-GUARDRAILS changed (18 appended lines, inspected lines 3165–EOF). Reopened QA/RELEASE-QA, PROFESSIONAL-PLUGIN-BEHAVIOR, AUDIO-FIXTURES, SOURCE-BASELINE-GATE. Frozen Final CURRENT/AGENTS and exact source inventory inspected. New requirement: accepted vs pending state, exact stream counts/results, preserve payload across recall failure and later save. Prior current implementation paths reviewed. No FULL AUDIT claim.
