#!/bin/bash
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
exec "${PYTHON:-python3}" -I -X utf8 "$here/register.py" "$@"
