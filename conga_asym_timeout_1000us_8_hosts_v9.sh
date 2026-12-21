#!/bin/bash
# Run only the 1000 us case of the original-trace asymmetric CONGA sweep.
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
export CONGA_FLOWLET_TIMEOUT_US=1000
exec "${script_dir}/conga_asym_timeout_sweep_8_hosts_v9.sh"
