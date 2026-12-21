#!/bin/bash
# Generate deterministic DM and ENT CDF workloads for the routing experiments.
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir"

server_count="${SERVER_COUNT:-4}"
spine_count="${SPINE_COUNT:-2}"
leaf_count="${LEAF_COUNT:-2}"
link_count="${LINK_COUNT:-1}"
# This batch models the healthy fabric at 100 Mbit/s.  The asymmetric runner
# reuses these traces and halves one spine-leaf link to 50 Mbit/s.
spine_leaf_capacity="${SPINE_LEAF_CAPACITY_GBPS:-0.1}"
leaf_server_capacity="${LEAF_SERVER_CAPACITY_GBPS:-0.1}"
launch_start_time="${CDF_LAUNCH_START_TIME:-0}"
launch_end_time="${CDF_LAUNCH_END_TIME:-50}"
load_first="${LOAD_FIRST:-1}"
load_last="${LOAD_LAST:-9}"
base_random_seed="${CDF_BASE_RANDOM_SEED:-12345}"
cdf_selection="${CDF_SELECTION:-DM,ENT}"
# Keep generated 100 Mbit/s traces separate from the previous 1 Gbit/s batch.
output_dir="${CDF_TRAFFIC_DIR:-${script_dir}/cdf_traffic_100mbps}"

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
