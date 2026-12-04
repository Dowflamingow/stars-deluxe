#!/bin/sh
# Run the plugin's host tests (plain C++, no emulator) inside the Lima VM; they do not compile on macOS.
R="$(cd "$(dirname "$0")/.." && pwd)"
export PATH="$R/.local/lima/bin:$PATH" LIMA_HOME="$R/.local/lima/home"
[ "$(limactl list dkp --format '{{.Status}}')" = Running ] || limactl start dkp --tty=false >/dev/null 2>&1
limactl shell dkp sh -c "command -v g++ >/dev/null || (sudo apt-get update -qq && sudo apt-get install -y -qq g++ make) >/dev/null 2>&1
cd '$R/plugin' && make -C tests -j2 > /tmp/tests.log 2>&1; rc=\$?; grep -E 'FAIL|failed|failures| error:|Error [0-9]' /tmp/tests.log; exit \$rc"
