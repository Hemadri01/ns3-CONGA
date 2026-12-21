#!/bin/bash
# Run the asymmetric 100 Mbit/s CONGA CDF workload with a 2000 us flowlet timeout.
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
export CONGA_FLOWLET_TIMEOUTS_US=2000
exec "${script_dir}/conga_asym_timeout_sweep_trf.sh"
