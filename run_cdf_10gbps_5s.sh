#!/bin/bash
# Run one 0-5 s CDF experiment with a matching link-utilization window.
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
case "${1:-}" in
    conga-sym|conga-asym|rtt-sym|rtt-asym) ;;
    *)
        echo "Usage: $0 {conga-sym|conga-asym|rtt-sym|rtt-asym}" >&2
        exit 2
        ;;
esac

export CDF_TRAFFIC_DIR="${CDF_TRAFFIC_DIR:-${script_dir}/cdf_traffic_10gbps_5s}"
export CDF_RUN_SUFFIX="_5s"
export CDF_MAX_LOAD=9
export LINK_UTIL_END=5
# Keep the normal FlowMonitor output and CONGA's application-delivery audit.
export CONGA_TRACE_DELIVERY=true
exec "$script_dir/run_cdf_10gbps.sh" "$1"
