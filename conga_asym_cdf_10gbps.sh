#!/bin/bash
# Run one selected asymmetric CONGA or ECMP CDF experiment at 10 Gbit/s.
# Delivery tracing defaults off; set CONGA_TRACE_DELIVERY=true to enable it.
set -euo pipefail
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
exec "$script_dir/run_cdf_10gbps.sh" conga-asym
