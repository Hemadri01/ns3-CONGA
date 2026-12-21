#!/bin/bash
# Run only the 2000 us case of the original-trace asymmetric CONGA sweep.
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
export CONGA_FLOWLET_TIMEOUT_US=2000
exec "${script_dir}/conga_asym_timeout_sweep_8_hosts_v9.sh"
