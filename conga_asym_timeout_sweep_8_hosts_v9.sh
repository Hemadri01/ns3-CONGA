#!/bin/bash
# Run one CONGA flowlet-timeout experiment over the original 8-host traces.
#
# Set CONGA_FLOWLET_TIMEOUT_US before invoking this script.  The small wrapper
# scripts next to this file set the three intended values and can be run in
# separate terminals at the same time.  Each timeout writes a distinct result
# file, so concurrent runs do not overwrite one another.
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir"

: "${CONGA_FLOWLET_TIMEOUT_US:?Set CONGA_FLOWLET_TIMEOUT_US to one timeout in microseconds.}"
if ! [[ "$CONGA_FLOWLET_TIMEOUT_US" =~ ^[0-9]+$ ]] || (( CONGA_FLOWLET_TIMEOUT_US == 0 )); then
    echo "CONGA_FLOWLET_TIMEOUT_US must be a positive integer in microseconds." >&2
    exit 2
fi

# Keep every TCP setting equal to conga_asym_8_hosts_v9.sh so that the timeout
# is the only intentional difference from the existing 500 us CONGA results.
drain_time="${DRAIN_TIME:-30}"
tcp_conn_timeout_ms="${TCP_CONN_TIMEOUT_MS:-3000}"
tcp_sack="${TCP_SACK:-true}"
enable_large_dup_ack="${ENABLE_LARGE_DUP_ACK:-false}"
enable_large_syn_retries="${ENABLE_LARGE_SYN_RETRIES:-false}"
enable_fast_reconnection="${ENABLE_FAST_RECONNECTION:-false}"
enable_large_data_retries="${ENABLE_LARGE_DATA_RETRIES:-false}"
conga_aware_asym="${CONGA_AWARE_ASYM:-true}"

# These jobs are deliberately run in separate terminals.  Do not add an idle
# gap within each job unless the host needs one for resource management.
inter_run_delay="${INTER_RUN_DELAY:-0}"

# Original traffic traces and topology used by conga_asym_8_hosts_v9.sh.
benchmarks=("private_enterprise" "social_media_cloud" "commercial_cloud" "university")
loads=(1 2 3 4 5 6 7)
server_count=4
spine_count=2
leaf_count=2
spine_leaf_capacity=0.1
leaf_server_capacity=0.1

input_dir="${INPUT_DIR:-${script_dir}/8_hosts_v9(prob1)}"
output_dir="${CONGA_TIMEOUT_SWEEP_OUTPUT_DIR:-${script_dir}/conga_asym_timeout_sweep_8_hosts_v9(prob1)}"
mkdir -p "$output_dir"

for benchmark in "${benchmarks[@]}"; do
    for load in "${loads[@]}"; do
        input_file="${input_dir}/${benchmark}_load_${load}.csv"
        output_file="${output_dir}/${benchmark}_load_${load}_Conga_timeout_${CONGA_FLOWLET_TIMEOUT_US}us.csv"

        [[ -f "$input_file" ]] || {
            echo "Missing input trace: $input_file" >&2
            exit 1
        }

        echo "Benchmark=${benchmark} load=0.${load} mode=Conga timeout=${CONGA_FLOWLET_TIMEOUT_US}us asymmetry=Leaf0-Spine0"
        echo "Input:  $input_file"
        echo "Output: $output_file"

        ./ns3 run "scratch/Conga_ECMP \
            --runMode=Conga \
            --congaFlowletTimeout=${CONGA_FLOWLET_TIMEOUT_US} \
            --serverCount=${server_count} \
            --spineCount=${spine_count} \
            --leafCount=${leaf_count} \
            --spineLeafCapacity=${spine_leaf_capacity} \
            --leafServerCapacity=${leaf_server_capacity} \
            --asymCapacity2=true \
            --congaAwareAsym=${conga_aware_asym} \
            --drainTime=${drain_time} \
            --tcpConnTimeoutMs=${tcp_conn_timeout_ms} \
            --tcpSack=${tcp_sack} \
            --enableLargeDupAck=${enable_large_dup_ack} \
            --enableLargeSynRetries=${enable_large_syn_retries} \
            --enableFastReConnection=${enable_fast_reconnection} \
            --enableLargeDataRetries=${enable_large_data_retries} \
            --inputFile=${input_file} \
            --outputFile=${output_file}"

        echo "Done: $output_file"
        [[ "$inter_run_delay" == 0 ]] || sleep "$inter_run_delay"
    done
done

echo "Completed CONGA timeout ${CONGA_FLOWLET_TIMEOUT_US} us at $(date)."
