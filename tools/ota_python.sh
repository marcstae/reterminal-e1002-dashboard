#!/bin/bash
# Prints the Python for the update tools: .venv with the "cryptography" package (set up on first use).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
V="$ROOT/.venv"
if ! "$V/bin/python3" -c "import cryptography" 2>/dev/null; then
  echo "Richte .venv für die Update-Werkzeuge ein (Python-Paket cryptography) ..." >&2
  python3 -m venv "$V" >&2
  "$V/bin/pip" install -q --upgrade pip "cryptography>=44" >&2
fi
echo "$V/bin/python3"
