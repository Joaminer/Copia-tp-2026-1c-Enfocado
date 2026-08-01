#!/bin/bash
set -eu
REPO="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO/io"
exec ./bin/io config/io.config STDIN
