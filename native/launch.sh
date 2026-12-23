#!/bin/sh
# Steam starts this; launch.py does the work
exec python3 "$(dirname "$0")/launch.py" "$@"
