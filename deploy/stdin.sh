#!/bin/bash
# levanta el io de STDIN en primer plano para tipear el texto a mano (pmp). ctrl-c para cortar.
set -eu
REPO="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO/io"
exec ./bin/io config/io.config STDIN
