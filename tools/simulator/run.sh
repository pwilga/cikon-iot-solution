#!/bin/sh
# Builds the simulator and starts it in front, the arguments go to the simulator
set -e

dir=$(cd "$(dirname "$0")" && pwd)

cmake -S "$dir" -B "$dir/build" > /dev/null
cmake --build "$dir/build" -j8

pkill -x simulator || true
nohup "$dir/build/simulator" "$@" > "$dir/build/simulator.log" 2>&1 &
pid=$!

# A window opened from the background does not come to the front by itself
if [ "$(uname)" = Darwin ]; then
    for _ in 1 2 3 4 5 6 7 8 9 10; do
        if osascript -e "tell application \"System Events\" to set frontmost of (first process whose unix id is $pid) to true" > /dev/null 2>&1; then
            exit 0
        fi
        sleep 0.5
    done
    echo "Could not bring the window to the front, check Automation and Accessibility in System Settings > Privacy & Security" >&2
fi
