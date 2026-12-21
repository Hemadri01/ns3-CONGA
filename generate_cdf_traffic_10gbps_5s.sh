#!/bin/bash
# Generate 0-5 s DM and ENT traffic in a separate directory for every load.
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
export CDF_LAUNCH_END_TIME=5
export CDF_TRAFFIC_DIR="${CDF_TRAFFIC_DIR:-${script_dir}/cdf_traffic_10gbps_5s}"
exec "$script_dir/generate_cdf_traffic_10gbps.sh"
