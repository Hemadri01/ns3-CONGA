#!/bin/bash
# Compare CONGA flowlet timeouts on the asymmetric 100 Mbit/s CDF workload.
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir"

# Keep these TCP controls identical to the ordinary CONGA batch scripts.
drain_time="${DRAIN_TIME:-30}"
tcp_conn_timeout_ms="${TCP_CONN_TIMEOUT_MS:-3000}"
tcp_sack="${TCP_SACK:-true}"
enable_large_dup_ack="${ENABLE_LARGE_DUP_ACK:-false}"
enable_large_syn_retries="${ENABLE_LARGE_SYN_RETRIES:-false}"
enable_fast_reconnection="${ENABLE_FAST_RECONNECTION:-false}"
enable_large_data_retries="${ENABLE_LARGE_DATA_RETRIES:-false}"
inter_run_delay="${INTER_RUN_DELAY:-0}"
routing_random_seed="${ROUTING_RANDOM_SEED:-1}"
conga_aware_asym="${CONGA_AWARE_ASYM:-true}"

# The values are in microseconds. Set CONGA_FLOWLET_TIMEOUTS_US to a
# space-separated list to run an intentional alternative sweep.
flowlet_timeouts_us=( ${CONGA_FLOWLET_TIMEOUTS_US:-500 1000 2000} )
benchmarks=("DM" "ENT")
loads=(1 2 3 4 5 6 7)

# The generated trace models healthy 100 Mbit/s links. asymCapacity2 reduces
# only Leaf 0 <-> Spine 0 to 50 Mbit/s during this simulation.
server_count="${SERVER_COUNT:-4}"
spine_count="${SPINE_COUNT:-2}"
leaf_count="${LEAF_COUNT:-2}"
spine_leaf_capacity="${SPINE_LEAF_CAPACITY_GBPS:-0.1}"
leaf_server_capacity="${LEAF_SERVER_CAPACITY_GBPS:-0.1}"

input_dir="${CDF_TRAFFIC_DIR:-${script_dir}/cdf_traffic_100mbps}"
output_dir="${CONGA_TIMEOUT_SWEEP_OUTPUT_DIR:-${script_dir}/conga_asym_timeout_sweep_100mbps}"
mkdir -p "$output_dir"

for benchmark in "${benchmarks[@]}"; do
    for load in "${loads[@]}"; do
        input_file="${input_dir}/${benchmark}_load_${load}.csv"
        [[ -f "$input_file" ]] || { echo "Missing generated trace: $input_file" >&2; exit 1; }

        for flowlet_timeout_us in "${flowlet_timeouts_us[@]}"; do
            output_file="${output_dir}/${benchmark}_load_${load}_Conga_timeout_${flowlet_timeout_us}us.csv"
            echo "CDF=${benchmark} load=0.${load} mode=Conga timeout=${flowlet_timeout_us}us asymmetry=Leaf0-Spine0 input=${input_file}"

            ./ns3 run "scratch/Conga_ECMP \
                --runMode=Conga \
                --randomSeed=${routing_random_seed} \
                --congaFlowletTimeout=${flowlet_timeout_us} \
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

            [[ "$inter_run_delay" == 0 ]] || sleep "$inter_run_delay"
        done
    done
done
