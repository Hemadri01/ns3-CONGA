#!/bin/bash
# Generate deterministic 10 Gbit/s DM and ENT CDF workloads.
#
# The shorter launch window at high load keeps the number of simulated flows
# manageable while preserving the requested offered rate for each load.
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir"

server_count="${SERVER_COUNT:-4}"
spine_count="${SPINE_COUNT:-2}"
leaf_count="${LEAF_COUNT:-2}"
link_count="${LINK_COUNT:-1}"
spine_leaf_capacity="${SPINE_LEAF_CAPACITY_GBPS:-10}"
leaf_server_capacity="${LEAF_SERVER_CAPACITY_GBPS:-10}"
launch_start_time="${CDF_LAUNCH_START_TIME:-0}"
base_random_seed="${CDF_BASE_RANDOM_SEED:-12345}"
cdf_selection="${CDF_SELECTION:-DM,ENT}"
output_dir="${CDF_TRAFFIC_DIR:-${script_dir}/cdf_traffic_10gbps}"

run_generation() {
    local load_first="$1"
    local load_last="$2"
    local launch_end_time="$3"

    ./ns3 run "scratch/cdf_generator \
        --serverCount=${server_count} \
        --spineCount=${spine_count} \
        --leafCount=${leaf_count} \
        --linkCount=${link_count} \
        --spineLeafCapacity=${spine_leaf_capacity} \
        --leafServerCapacity=${leaf_server_capacity} \
        --launchStartTime=${launch_start_time} \
        --launchEndTime=${launch_end_time} \
        --loadFirst=${load_first} \
        --loadLast=${load_last} \
        --baseRandomSeed=${base_random_seed} \
        --cdf=${cdf_selection} \
        --outputDirectory=${output_dir}"
}

# A caller may request one common launch window for every load. Otherwise
# preserve the existing longer low-load and shorter high-load workloads.
if [[ -n "${CDF_LAUNCH_END_TIME:-}" ]]; then
    run_generation 1 9 "$CDF_LAUNCH_END_TIME"
else
    run_generation 1 4 30
    run_generation 5 9 15
fi
