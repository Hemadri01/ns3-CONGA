#!/bin/bash
# Run one selected asymmetric RTT-routing CDF experiment at 10 Gbit/s.
set -euo pipefail
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
exec "$script_dir/run_cdf_10gbps.sh" rtt-asym
