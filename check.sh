#!/bin/sh
# FIENDBOX: the full check. The device build (SLICE off) is what ships: its size checks and its disassembly (the
# target-cost test) come from it. The host tests then need the generated data with SLICE on (--gen-only).
[ -z "$VIRTUAL_ENV" ] && [ -f "$HOME/.venv/bin/activate" ] && . "$HOME/.venv/bin/activate"
if ! python3 -c "import PIL, fontTools, numpy" 2>/dev/null; then
    echo "PYTHON PACKAGES MISSING: activate the virtual environment (source ~/.venv/bin/activate) or pip install pillow fonttools numpy"; exit 1
fi
if ! AC79_SDK=~/fw-AC79-ref ./build_device.sh > /tmp/device-build.log 2>&1; then
    echo "DEVICE BUILD FAILED:"; tail -25 /tmp/device-build.log; exit 1
fi
grep -E "FAIL|package|warning" /tmp/device-build.log
V=$(sed -n 's/^#define GHOULBOX_VERSION "\([^"]*\)".*/\1/p' firmware/src/core.h)
if ! strings -n 3 build/felucca.bin | grep -qx "$V"; then
    echo "STALE IMAGE: build/felucca.bin does not contain version $V"; exit 1
fi
echo "device image carries version $V"
if ! python3 tools/build.py --gen-only > /tmp/gen.log 2>&1; then
    echo "GENERATE FAILED:"; tail -15 /tmp/gen.log; exit 1
fi
HOST_ONLY=1 tests/run_tests.sh 2>&1 | tee /tmp/check.log | tail -3
grep -n "FAIL\|FIND" /tmp/check.log | head
