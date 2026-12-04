#!/bin/sh
# Build plugin/usum-onescreen.3gx on the Mac, inside the devkitARM container in a Lima VM.
# One-time setup is in docs/PROTOTYPE.md ("Plugin toolchain"). Output: plugin/usum-onescreen.3gx
R="$(cd "$(dirname "$0")/.." && pwd)"
export PATH="$R/.local/lima/bin:$PATH" LIMA_HOME="$R/.local/lima/home"
limactl list -q 2>/dev/null | grep -qx dkp || { echo "no Lima VM named dkp"; exit 1; }
[ "$(limactl list dkp --format '{{.Status}}')" = Running ] || limactl start dkp --tty=false >/dev/null 2>&1
exec limactl shell dkp nerdctl run --rm --platform linux/amd64 -v "$R/plugin:/src" -w /src devkitpro/devkitarm:latest \
  sh -c 'sh tools/ci/install-deps.sh .ci-pkgs >/tmp/deps.log 2>&1 || { tail -20 /tmp/deps.log; exit 1; }; make "$@"' sh "$@"
