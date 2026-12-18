Evidence for docs/COMPANION.md. Addresses are redacted (192.0.2.7).

v1, phase 2 (2026-12-16):
phone-LANG-field-{party,where,trainer,bag}-day.png, phone-LANG-battle-{battle,party}-day.png
tablet-... same names           390x844 and 820x1180 screenshots of the page served by the host build with the
                                game held in the field (Route 102) and in a wild battle, English (en) and
                                Portuguese (ptbr). The themes: -day is the page's Day theme; -night and -sun
                                are its other two (phone-en-field-party, battle-battle, phone-ptbr-... and
                                tablet-en-... carry them); no suffix is Auto (the browser reported a light
                                system). Regenerate: tools/evidence/companion.sh [BUILD] [OUT]
server-LANG-STATE.log           the game's companion: lines in those runs
state-*.json                    real snapshots (docs/COMPANION.md 4.1) from tests/companion/state.sh,
                                COMPANION_FIXTURES=docs/evidence/companion tests/companion/state.sh BUILD
ryujinx-nx.txt                  tests/companion/run-nx.sh: the NRO under Ryujinx served the same snapshots as the
                                host build (byte for byte after seq), the guest's companion: lines, a clean exit
ryujinx-curl-v1.txt             the real curl binary against that NRO (loopback and the LAN address), at the first hold
frames-ab.txt                   the frame-cost A/B on the G2 segment in Ryujinx (docs/COMPANION.md 7)

Phase 1, the probe (its scripts were removed with the probe; see `git show 0fd2efa`):
host-curl.txt      curl against the probe in the host build while the game runs
host-pacing.txt    host frame pacing with the thread: A none, B idle, C 100 req/s, D max rate
ryujinx-curl.txt   the NRO in Ryujinx: curl from Linux, through the LAN address, an event stream,
                   the guest's companion: lines and the clean thread exit
ryujinx-frames.txt frames.csv of the NRO in Ryujinx with and without the thread
robustness.txt     the one-thread listener against silent, garbage, reset and simultaneous clients
leak-check.txt     tools/dist/leak-check.py on the NRO that carries the probe: 0 bytes
perf-gates.txt     the host gates on the build that carries the probe, with it off: all 13 pass
