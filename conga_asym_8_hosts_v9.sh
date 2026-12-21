#!/bin/bash
set -euo pipefail
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir"
# Validated TCP baseline. Environment variables allow an intentional override.
drain_time="${DRAIN_TIME:-30}"
tcp_conn_timeout_ms="${TCP_CONN_TIMEOUT_MS:-3000}"
tcp_sack="${TCP_SACK:-true}"
enable_large_dup_ack="${ENABLE_LARGE_DUP_ACK:-false}"
enable_large_syn_retries="${ENABLE_LARGE_SYN_RETRIES:-false}"
enable_fast_reconnection="${ENABLE_FAST_RECONNECTION:-false}"
enable_large_data_retries="${ENABLE_LARGE_DATA_RETRIES:-false}"
# Keep CONGA's congestion metric consistent with the intentionally reduced
# Leaf 0 <-> Spine 0 link.  Set CONGA_AWARE_ASYM=false only to reproduce the
# capacity-unaware experiment.
conga_aware_asym="${CONGA_AWARE_ASYM:-true}"

# ------------------ CONFIG ------------------

# Benchmarks (must match Python script)
benchmarks=("private_enterprise" "social_media_cloud" "commercial_cloud" "university")

# Loads: 1 → 9 (represents 0.1 → 0.7)
loads=(1 2 3 4 5 6 7)

# ------------------ TOPOLOGY CONFIG ------------------

# Number of servers
serverCount=4

# Number of spine switches
spineCount=2

# Number of leaf switches
leafCount=2

# Spine <-> Leaf link capacity in Gbps
spineLeafCapacity=0.1

# Leaf <-> Server link capacity in Gbps
leafServerCapacity=0.1

# ------------------ PATHS ------------------

input_dir="${script_dir}/8_hosts_v9(prob1)"
output_dir="${script_dir}/conga_asym_8_hosts_v9(prob1)"

# Create output directory if not exists
mkdir -p "$output_dir"

# ------------------ MAIN LOOP ------------------

for benchmark in "${benchmarks[@]}"; do
    for load in "${loads[@]}"; do

        input_file="${input_dir}/${benchmark}_load_${load}.csv"

        # Loop through run modes
        for run_mode in "Conga" "ECMP"; do

            output_file="${output_dir}/${benchmark}_load_${load}_${run_mode}.csv"

            echo "----------------------------------------"
            echo "Benchmark              : $benchmark"
            echo "Load                   : 0.$load"
            echo "Mode                   : $run_mode"
            echo "Servers                : $serverCount"
            echo "Spines                 : $spineCount"
            echo "Leafs                  : $leafCount"
            echo "Spine-Leaf Capacity    : ${spineLeafCapacity} Gbps"
            echo "Leaf-Server Capacity   : ${leafServerCapacity} Gbps"
            echo "Asym Capacity 2        : true"
            echo "CONGA Aware Asymmetry  : ${conga_aware_asym}"
            echo "TCP ConnTimeout         : ${tcp_conn_timeout_ms} ms"
            echo "TCP SACK                : ${tcp_sack}"
            echo "Drain Time              : ${drain_time} s"
            echo "Input                  : $input_file"
            echo "Output                 : $output_file"
            echo "----------------------------------------"

            ./ns3 run "scratch/Conga_ECMP \
                --runMode=${run_mode} \
                --serverCount=${serverCount} \
                --spineCount=${spineCount} \
                --leafCount=${leafCount} \
                --spineLeafCapacity=${spineLeafCapacity} \
                --leafServerCapacity=${leafServerCapacity} \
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

            echo "Done -> $output_file"

            echo "Waiting 60 seconds before next simulation..."
            sleep 60
        done

    done
done

echo
echo "========================================"
echo "All runs completed!"
echo "Finished at: $(date)"
echo "========================================"
