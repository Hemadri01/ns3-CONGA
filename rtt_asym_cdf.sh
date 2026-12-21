#!/bin/bash
# Run the supported RTT-routing policies against generated asymmetric CDF traces.
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir"

drain_time="${DRAIN_TIME:-30}"
tcp_conn_timeout_ms="${TCP_CONN_TIMEOUT_MS:-3000}"
tcp_sack="${TCP_SACK:-true}"
enable_large_dup_ack="${ENABLE_LARGE_DUP_ACK:-false}"
enable_large_syn_retries="${ENABLE_LARGE_SYN_RETRIES:-false}"
enable_fast_reconnection="${ENABLE_FAST_RECONNECTION:-false}"
enable_large_data_retries="${ENABLE_LARGE_DATA_RETRIES:-false}"
inter_run_delay="${INTER_RUN_DELAY:-0}"

server_count="${SERVER_COUNT:-4}"
spine_count="${SPINE_COUNT:-2}"
leaf_count="${LEAF_COUNT:-2}"
# The trace was generated for 100 Mbit/s links.  --asym below halves only the
# selected spine-leaf link, leaving the offered workload unchanged.
spine_leaf_capacity="${SPINE_LEAF_CAPACITY_GBPS:-0.1}"
leaf_server_capacity="${LEAF_SERVER_CAPACITY_GBPS:-0.1}"
load_first="${LOAD_FIRST:-1}"
load_last="${LOAD_LAST:-7}"
asym_link="${ASYM_LINK:-1}"
workloads=( ${CDF_WORKLOADS:-DM ENT} )
input_dir="${CDF_TRAFFIC_DIR:-${script_dir}/cdf_traffic_100mbps}"
output_dir="${RTT_CDF_OUTPUT_DIR:-${script_dir}/rtt_asym_cdf_100mbps}"
mkdir -p "$output_dir"

for workload in "${workloads[@]}"; do
    for ((load = load_first; load <= load_last; ++load)); do
        input_file="${input_dir}/${workload}_load_${load}.csv"
        [[ -f "$input_file" ]] || { echo "Missing generated trace: $input_file" >&2; exit 1; }
        for run_mode in WEIGHTED_ECMP POWER_OF_2_RANDOM; do
            if [[ "$run_mode" == POWER_OF_2_RANDOM ]]; then
                timeout_values=(false)
            else
                timeout_values=(true false)
            fi
            for timeout_true in "${timeout_values[@]}"; do
                output_file="${output_dir}/${workload}_load_${load}_${run_mode}_timeout_${timeout_true}_RTT.csv"
                echo "CDF=${workload} load=0.${load} mode=${run_mode} timeout=${timeout_true} asym=${asym_link} input=${input_file}"
                ./ns3 run "scratch/rtt_1 \
                    --runMode=${run_mode} \
                    --setAlpha=0.125 \
                    --setTimeouttrue=${timeout_true} \
                    --serverCount=${server_count} \
                    --spineCount=${spine_count} \
                    --leafCount=${leaf_count} \
                    --spineLeafCapacity=${spine_leaf_capacity} \
                    --leafServerCapacity=${leaf_server_capacity} \
                    --asym=${asym_link} \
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
done
