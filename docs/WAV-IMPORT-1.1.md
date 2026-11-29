# 1.1 WAV import — development only

Owner decision: preserve frozen 1.0.0 in Final. Develop only on NEU branch develop/v1.1-wav-import; no public/private ROM or proprietary files copied. Original DOSBox-X/EMU8000, original driver, fast resident bank transport, class ID, parameter IDs and existing bank state v1–v6 remain unchanged.

## Milestone 1: non-RT conversion

WAV RIFF PCM16/24 or IEEE float32 (including supported extensible layouts), mono/stereo, direct sample rates 400–50000 Hz. Exact PCM16; deterministic round-and-saturate for higher resolution; no normalization. First preset bank 0/program 0; default root MIDI 60; optional integer unity note and single valid indefinite forward loop from smpl. No unsupported loop, pitch-fraction or high-rate approximation. Reject invalid data, unsupported encodings, too short samples and >28 MiB including 46 zero sample guards per channel. Maximum input 64 MiB. Stereo linked pair plus pan, actual original-driver joint triggering not verified. Sample length and loop margins from SoundFont specification (https://www.synthfont.com/SFSPEC21.PDF); do not infer playback correctness from structure.

## Milestone 2 — host integration candidate (NOT VERIFIED)

- Extend compiled CMake dialog (not stale original P165 stub) with SF2/WAV picker; no change to faceplate. Non-RT worker prepares SF2; use the existing validated-byte/guest-ACK bank path. Preserve old bank on preflight or rejected transaction.
- Snapshot imported immutable SF2 plus name, digest and source-kind at the same accepted-state publication. State v7 only for WAV imports; keep existing v1–6 bytes unchanged for standard banks. Save payload length and exact digest; validate bounds, stream return and exact transferred count, full SF2 preflight and digest before any state mutation. Restore from embedded bytes independently of original WAV file and temporary files. No persistent filesystem dependency. Avoid copying big bank under audio/runtime lock; no audio-thread parsing/allocation/I/O. Host dirty notification on GUI thread after actual commit, even if program remains 0; no dirty echo on recall. Test autosave during pending bank change.
- High-rate sample conversion: separately choose and validate anti-aliasing SRC. Do not silently relabel or decimate. Drag/drop optional after basic flow.
- Test actual resident guest with authorized originals: distinct stereo tones and asymmetric transients, pitch across keys, unlooped duration and note-off, valid loops, repeated loads, rollback, recall after source deletion, two independent instances, offline/realtime/automation, ROM/SF2 regressions, CPU deadlines, real audio and Studio Pro. No final release until these pass.

## Evidence

Portable test target WavToSf2Test added with independent RIFF field and PCM checks, exact existing SF2 preflight and catalog, malformed/unsupported/NaN rejection, unchanged output and RAM boundary. Windows native playback and full integration NOT RUN. No Windows build until targeted converter checks pass.

Engineering reading checkpoint: prior completed ledger at docs/AUDIT-CONTINUATION-READING-LEDGER.md, current Engineering 9c25c35b2fcd1f97fc1db2149365c72bdb0a2cd8. START-HERE reread; compared mandatory blobs to 53b10bd4, only ENGINEERING-GUARDRAILS changed (18 appended lines, inspected lines 3165–EOF). Reopened QA/RELEASE-QA, PROFESSIONAL-PLUGIN-BEHAVIOR, AUDIO-FIXTURES, SOURCE-BASELINE-GATE. Frozen Final CURRENT/AGENTS and exact source inventory inspected. New requirement: accepted vs pending state, exact stream counts/results, preserve payload across recall failure and later save. Prior current implementation paths reviewed. No FULL AUDIT claim.

Portable conversion run 46297163052 completed SUCCESS (optimized and ASan/UBSan). Initial run 46297085795 failed on pre-existing u8path deprecation with -Werror, corrected test flags only. Milestone 2 adds compiled SF2/WAV dialog, shared immutable embedded snapshot, v7 stream read/write and digest, old v1–6 compatibility, host dirty on editor idle after accepted change. Native state probe constructs an independent v7 state using a canonical synthetic bank and nonexistent WAV path; checks fresh restore, exact saved bytes, truncated/corrupt/oversized rollback, instance isolation and return to v6. Native state run pending. Actual GUI import, original-guest PCM and real DAW/host dirty behavior still NOT RUN. If editor closes before next idle, pending dirty notification waits for a new view; must test/resolve before release. High rate SRC/drag-drop not implemented. No engine/driver/ROM/approved art changes.

Native run 46298142379 failed compilation (MSVC C2664, setState passed embedded snapshot in cancellation argument position). Corrected call to include explicit nullptr cancellation before embedded snapshot; no playback, state or runtime behavior tested by the failed run. Targeted retry only.

Native state run 46300423562 on 92b5710 SUCCESS: actual Windows component synthetic v7 missing-source, corruption/truncation/oversize rollback, fresh instance isolation, legacy SF2 v6 regression, sample identity and loop bounds; failures=0. New actual GUI import gate exercises real file dialog, 16-bit stereo WAV PCM oracle, source deletion and exact fresh-component restore; exports v7 state and asset-free candidate for local original-guest PCM probe (distinct channel frequencies, pitch octave, held one-shot end). No original assets or engine built/uploaded. Actual playback remains NOT RUN pending candidate and local runtime; 1.0 preserved. Local Wine boot repaired by adding missing Wine-packaged zlib1.dll; baseline 1.0 module/legacy recall works, original runtime activation still fails; not a new-import failure.

Run 46301470081: native module compilation, existing synthetic bank-state tests and test-host build PASS. Real native GUI picker step timed out after 120 seconds following successful editor attach (1000x708); no GUI-import or playback evidence. Artifact 15325818695, ZIP SHA256 9d50a014d9b78cbd1361810f4cdeb9caf0a1c37daf6f3f6da0c1ab62dfea8cc7, available without original assets. Test driver had treated posted IDOK as completion, without monitoring the modal return or bounding cleanup. Actual reason the dialog did not return is unverified. Corrected test-only driver verifies filename edit contents, keeps watching until actual modal return, logs submission, cancels remaining test-process dialogs and has external 35s watchdog. Retry compiles host only and reuses pinned exact already-built module; no production or engine changes. Native GUI and real playback still NOT RUN/PASS until evidence.

Run 46302645458: pinned original module retrieval/hash and test-host compilation PASS; actual Windows modal dialog failed to complete after 3 verified filename submissions and bounded watchdog cancellation. No GUI-derived state, import, or PCM evidence from that run. No further speculative modal retries. Next test substitutes only GetOpenFileNameW in the loaded exact product's import table within the disposable test host, checks real filter and cancel/accept, then exercises the actual button, worker, PCM data, source-deletion and native state recall. This is explicitly NOT actual OS dialog interaction, which remains a separate Studio Pro/manual gate. Product module remains byte-identical; no plugin or engine rebuild. Original guest playback remains NOT VERIFIED.

## 29 November — actual imported WAV through original guest

Native run [46305133919](https://github.com/challanger2000/125A-AWE64-Gold-VST3-NEU/actions/runs/46305133919) SUCCESS; actual loaded VST3 button with controlled GetOpenFileNameW return, filter and cancel/accept, exact stereo sample and header oracle, delete fixture and fresh-component byte-exact recall. Real modal OS interaction remains NOT VERIFIED. Artifact 15327153171 SHA256 9ba86eeec19416d3ddad39d93db592e78c77f9fce702bdfbf7014bc38ad0907e verified locally. Product 0bf9d7c2a9d4002ca531da2b1f58a58a138612ca module SHA256 3bf415c15a45cc9a93029dafa8bbd2b2ba8c41c8836fca0a776462229f1ec096; host ce4615327c6fd7c09df3fb0853438bc92b7acd20. Actual native GUI-derived v7 state SHA256 5b0e3ee8fba3a8e3b44f12829895d0b759de6f693d31c314f9d05880dd949b6a. Private owner baseline ZIP verified 6308f3a239823f0071630765a1a696a0442bd46b029c7f7e4f4e3952387dc9d8; Engine verified 11353683854937df4690355b88fb85cfbac3395d1fc14a3021097909121a4ad4, five original runtime assets copied unchanged only into disposable local test directory.

Actual local Wine 10.0, Xvfb, SDL dummy audio/video, AWE64_ORIGINAL_CREATIVE_ONLY=1 (OPL and PC speaker excluded), host 44100 Hz, 512 frames, --wav-play native-imported-state.bin. No original WAV available; actual original-guest restored PCM. Results:

```
WAV_PCM KEY=60 CH=0 RMS=0.039214 TAIL=0.00012207 CHANNEL_RATIO=117.812 TONE_FRACTION=1.00042
WAV_PCM KEY=60 CH=1 RMS=0.0412418 TAIL=0.00012207 CHANNEL_RATIO=117.315 TONE_FRACTION=0.999985
WAV_PCM KEY=72 CH=0 RMS=0.0425033 TAIL=0.00012207 CHANNEL_RATIO=1478.6 TONE_FRACTION=1.00023
WAV_PCM KEY=72 CH=1 RMS=0.0487544 TAIL=0.00012207 CHANNEL_RATIO=1501.7 TONE_FRACTION=1.0001
REAL_VST3_WAV_EMBEDDED_ORIGINAL_STEREO_PITCH_ONESHOT_PASS
Exit 0
```

PASS in this exact local original guest scope: stereo separation, C4/octave pitches, held one-shot end and actual embedded playback. NOT VERIFIED: native Windows original guest/ASIO/Studio Pro, interactive OS picker, active WAV import and switching, loops/early note-off across formats, full validator/Test Lab on 1.1, dirty notification across editor close, high-rate SRC. No FULL AUDIT or release authorization. No Engine rebuild; stable Final 1.0 unchanged.

## 29 November — resident SF2 regression and loop counterprobe

Same actual 1.1 product module 0bf9d7c and host ce46153, original runtime unchanged, local Wine/Xvfb 44.1 kHz/512. Existing independent MakeRamSampleSf2.build() and build(resident_b=True) generate different 441/735 Hz looping program-0 banks. Real VST3 active ROM->SF2->SF2 B->SF2 A, previous note held at each switch. Results:

```
RESIDENT_TONE HZ=441 RMS=0.0275148 IDLE=5.78452e-05 RATIO=117.627
RESIDENT_CHANGE INDEX=1 MS=94.3564 STATE=MATCH
RESIDENT_TONE HZ=735 RMS=0.0289381 IDLE=6.10352e-05 RATIO=119.835
RESIDENT_CHANGE INDEX=2 MS=83.4402 STATE=MATCH
RESIDENT_TONE HZ=441 RMS=0.0275143 IDLE=9.15527e-05 RATIO=118.23
REAL_VST3_RESIDENT_SWITCH_PCM_STATE_PASS
Exit 0
```
Sparse invalid state, legacy external state migration and voice-control state tests also pass in this run. No actual active WAV import claimed: this is a legacy SF2 regression, not a GUI WAV-switch proof.

Adversarial one-shot test oracle: copy native-imported-state.bin, change ONLY the two SF2 sampleModes generators from 0 to 1 and loop bounds to [300,132000) relative to each channel (whole periods for both tones), recalculate SHA-256, keep original fixture and source-deleted path unchanged. Actual embedded restore and playback through original guest:

```
WAV_PCM KEY=60 CH=0 RMS=0.0391708 TAIL=0.0392193 CHANNEL_RATIO=117.821 TONE_FRACTION=0.998891
WAV_PCM KEY=60 CH=1 RMS=0.0411962 TAIL=0.0412357 CHANNEL_RATIO=116.985 TONE_FRACTION=0.998445
WAV_PCM KEY=72 CH=0 RMS=0.0425083 TAIL=0.0424936 CHANNEL_RATIO=1475.83 TONE_FRACTION=1.00019
WAV_PCM KEY=72 CH=1 RMS=0.0487536 TAIL=0.0487378 CHANNEL_RATIO=1474.24 TONE_FRACTION=0.999994
SYNTHETIC_VST3_HOST_PCM_FAILURE: WAV PCM stereo pitch or one-shot contract
Exit 1 (EXPECTED negative control)
```
Both channels continue at held-note tail windows (where unlooped fixture settled to RMS 0.00012207). This proves original guest honors embedded loop mode and existing one-shot oracle detects unexpected continued playback. It is not a PASS of the one-shot test on the intentionally altered fixture, nor a full end-to-end WAV smpl metadata import test. Native OS modal, active WAV import/recall, exact loop boundary and early note-off, editor-close dirty notification, native Windows ASIO/Studio Pro, full validator/Test Lab remain NOT VERIFIED. No source/engine changes, no CI build.

## 29 November — actual unmodified modal dialog and closing-editor correction candidate

Local exact product 0bf9d7c, host ce46153, Wine/Xvfb actual GetOpenFileNameW (no boundary hook): actual filename submitted once, modal returned, full stereo sample oracle and source-deleted recall PASS, exit 0. Saved state SHA256 630e6ca89505b9d0cff91099fbc1ef19d078753b8ef20266f26988ab39ca99b2. Native Windows modal interaction remains not verified, not a known product failure.

Source review identified that an accepted asynchronous import may never notify IComponentHandler2 if the editor closes before its next idle. New candidate uses existing VSTGUI UI-thread timer owned by controller, not view; no audio/worker SDK callbacks. Timer samples completion before accepted-state read, stops before dispatch on completion, releases on terminate/destruct. Recall clears dirty pending only on success. Native host now checks IComponentHandler2 exact once, correct UI thread, immediate view close and no recall echo. Additional private active WAV test exercises actual GUI callback with controlled dialog return, held-note switch, WAV smpl root64 and loop, swapped stereo channels, save during switch, deletion, note release and live A/B recall. Consolidated native build stages validator and exact module for private local original tests; no Engine rebuild, no private assets in CI. New candidate NOT VERIFIED until tests run. Engineering revision eb2a10c130db7d3b5ab17d418a47716baa76789e: compared prior 9c25c35, seven appended guardrail lines inspected, no other changed files; inspected exact pinned VSTGUI timer and SDK IComponentHandler2 implementation.

## 29 November — completion candidate actual test receipts

Native run 46306891665 SUCCESS, failures=0, WAV_HOST_DIRTY_UI_THREAD_ONCE_NO_RECALL_ECHO closeAfter=1 PASS, REAL_VST3_WAV_BUTTON_DIALOG_BOUNDARY_EXACT_STEREO_PCM_SOURCE_DELETED_RECALL_PASS. Artifact 15328332593 SHA256 2134784a15f022f9358610a7f91c71fd1532b52180e4d7391da0e7f4f8e43c22. Locally examined actual module SHA256 145a58c54cd7b6fd831ed606e8ff55f3b212024c36cffb7ad7517752273f225b and Engine SHA256 11353683854937df4690355b88fb85cfbac3395d1fc14a3021097909121a4ad4, product 8e8b2a89d753b871e6181a83957d25f136fc26b2. Actual local Wine original guest logs active-wav.log and active-wav.exit confirm exit 0, stereo original imported one-shot/root and octave, real active button import (controlled OS picker return), held-note isolation, loop metadata, C4->root64 switched tones, release silence, source deletion, A/B recall, 161.262 ms switch and 13 saves of the prior accepted bank. SDK validator.log and validator.exit: 47 tests passed, 0 tests failed, exit 0 (Wine, full private original runtime). Independent Test Lab P02 host artifact 14707102816: selftest PASS, --render-state-save exit 0, original 529997-byte v7 re-save SHA256 equals input 5b0e3ee8fba3a8e3b44f12829895d0b759de6f693d31c314f9d05880dd949b6a. Four-bar 44100/512 processing succeeded but MIDI events=0 and render silent: NO independent functional PCM assertion. Independent 125A Plugin Tester v0.3.3 artifact 14651343198 verified ZIP SHA256 6b1da7e56acea7a3c735480fbfeced38ba46057adaafbcd67b415e7c67d04511: partial local reports fresh state, GUI lifecycle and IO/event probe PASS; generic concurrent editable parameter oracle NOT TESTED; overall run interrupted at 40s host timeout, no final QA result, not a PASS or proved plugin defect. Native original modal/ASIO/Studio Pro final acceptance and full independent QA remain pending. No new product source/engine changes or release package. Deferred PCB dim and ISA audition are outside WAV scope.

## 29 November — native owner QA of WAV baseline; GUI follow-up (candidate)

Owner-uploaded 125A Plugin Tester v0.3.3 report for the private 1.1.0-dev bundle: 41 PASS / 0 WARNING / 0 FAIL, exit 0; independent Steinberg validator 47/47. State probe default 61 bytes byte-identical; not a new independent embedded WAV PCM test. Multi-instance controller edit and dual-view notification oracles NOT TESTED; no native ASIO/Studio Pro functional acceptance recorded. Prior original-guest WAV evidence remains tied to product 8e8b2a8, not the new binary.

Owner authorized board dimmer and four ISA contact audition regions. Preserve original faceplate pixels, LCD and contact visibility; 0% original, 100% dim setting applies 60% black opacity to PCB only. Reuse 58px hardware knob; instance-local UI preference survives view reopening, not project serialization. Four contacts C1/C2/C3/C4 (MIDI 36/48/60/72 in Studio One naming), one finite 600ms audition at velocity 100, routed through the existing channel-1 MIDI producer. New preview suppressed during host channel-1 notes/controllers/sustain, loading, offline processing or experimental demand mode. Host events have priority; release before real notes. View destruction, bank switch, deactivate and recovery cancel audition. No ROM/engine/driver/PNG/WAV converter, project byte format, or parameter-ID changes. Host must actually process audio for preview.

Portable exact-source policy test executed locally g++ C++20 -O2 -Wall -Wextra -Werror -DNDEBUG and ASan/UBSan PASS (header blob 6299a2d0d43a0d713a8532149a414fdb5e88ef06; test blob a82dd8eae2ee905ccad8c6183f8e241c03d58070). This proves policy logic, not the GUI, actual guest PCM, suspension or host behavior. Native build, existing WAV regression, 100/150% DPI hit regions, visual dim contrast and view reopen, four actual pitches, host MIDI collision/release, source-deleted recall, two independent instances, offline isolation and Studio Pro NOT RUN for this candidate. No release approval. Frozen 1.0.0 unchanged.
