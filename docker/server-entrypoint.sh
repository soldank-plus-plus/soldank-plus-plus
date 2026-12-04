#!/bin/sh
set -eu

if [ "$#" -eq 0 ] && [ "${SOLDANK_PORT+x}" = x ]; then
    set -- --port "$SOLDANK_PORT"
fi

exec ./server "$@"
