Evidence for docs/COMPANION.md, phase 1 (the probe). Addresses are redacted (a.b.c.d).

host-curl.txt      curl against the probe in the host build while the game runs
host-pacing.txt    host frame pacing with the thread: A none, B idle, C 100 req/s, D max rate
                   (tools/companion/probe/host-pacing.sh)
ryujinx-curl.txt   the NRO in Ryujinx: curl from Linux, through the LAN address, an event stream,
                   the guest's companion: lines and the clean thread exit
ryujinx-frames.txt frames.csv of the NRO in Ryujinx with and without the thread
                   (tools/companion/probe/ryu-series.sh)
robustness.txt     the one-thread listener against silent, garbage, reset and simultaneous clients
                   (tools/companion/probe/robustness.py)
leak-check.txt     tools/dist/leak-check.py on the NRO that carries the probe: 0 bytes
perf-gates.txt     the host gates on the build that carries the probe, with it off: all 13 pass
