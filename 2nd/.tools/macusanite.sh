#!/bin/sh
# Run the vault's bundled Macusanite CLI against this vault.
# Needs Node 20+ on PATH, or set MACUSANITE_NODE to the node binary.
here=$(cd "$(dirname "$0")" && pwd)
exec "${MACUSANITE_NODE:-node}" "$here/macusanite/cli/macusanite.mjs" --vault "$here/.." "$@"
