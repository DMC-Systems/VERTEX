#!/bin/sh
# Run a command inside the pinned build image, from the repository root.
ROOT=$(cd "$(dirname "$0")/.." && pwd)
exec ${DOCKER:-docker} run --rm --init -v "$ROOT:/w" -w /w vertex-build bash -c "$*"
