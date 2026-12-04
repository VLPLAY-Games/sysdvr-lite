#!/usr/bin/env bash
# Update exactly this checkout; no implicit pull/switch to main or OPi binaries.
set -euo pipefail
exec bash "$(dirname -- "${BASH_SOURCE[0]}")/install.sh" --update "$@"
