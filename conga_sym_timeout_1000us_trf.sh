#!/bin/bash
# Run the symmetric 100 Mbit/s CONGA CDF workload with a 1000 us flowlet timeout.
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
export CONGA_FLOWLET_TIMEOUTS_US=1000
exec "${script_dir}/conga_sym_timeout_sweep_trf.sh"
