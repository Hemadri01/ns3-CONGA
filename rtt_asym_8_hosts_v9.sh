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

# ------------------ CONFIG ------------------

# Benchmarks (must match Python script)
benchmarks=("private_enterprise" "social_media_cloud" "commercial_cloud" "university")

# Loads: 1 → 9 (represents 0.1 → 0.7)
loads=(1 2 3 4 5 6 7)

# Timeout values are selected after the routing policy is chosen.  Random-Two
# uses its measured RTT as the flowlet interval; the fixed 500 us policy is
# intentionally excluded because it produces incomplete TCP flows.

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

# Leaf-spine link to fail
# Range: 1 - (leafCount * spineCount)
# Leaf Major ordering
asym=1

# ------------------ PATHS ------------------

input_dir="${script_dir}/8_hosts_v9(prob1)"
output_dir="${script_dir}/rtt_asym_8_hosts_v9(prob1)"

# Create output directory if not exists
mkdir -p "$output_dir"

# ------------------ SELECT RUN MODE ------------------

echo "========================================"
echo "Available Run Modes"
echo "========================================"
echo "1) WEIGHTED_ECMP"
echo "2) POWER_OF_2_RANDOM"
echo "3) POWER_OF_2_TOP2"
echo "4) LOWEST_RTT"
echo "========================================"

read -p "Choose run mode [1-4]: " choice

case $choice in
    1)
        run_mode="WEIGHTED_ECMP"
        ;;
    2)
        run_mode="POWER_OF_2_RANDOM"
        ;;
    3)
        run_mode="POWER_OF_2_TOP2"
        ;;
    4)
        run_mode="LOWEST_RTT"
        ;;
    *)
        echo "Invalid choice!"
        exit 1
        ;;
esac

if [[ "$run_mode" == "POWER_OF_2_RANDOM" ]]; then
    timeout_values=("false")
    echo "Random-Two uses the RTT-derived flowlet timeout; fixed 500 us is excluded."
else
    timeout_values=("true" "false")
fi

echo
echo "Selected Run Mode: $run_mode"
echo
echo "Topology Configuration:"
echo "  Servers             : $serverCount"
echo "  Spines              : $spineCount"
echo "  Leafs               : $leafCount"
echo "  Spine-Leaf Capacity : ${spineLeafCapacity} Gbps"
echo "  Leaf-Server Capacity: ${leafServerCapacity} Gbps"
echo "  Asym Link           : $asym"
echo

# ------------------ VALIDATE ASYM ------------------

max_asym=$((leafCount * spineCount))

if [ "$asym" -lt 1 ] || [ "$asym" -gt "$max_asym" ]; then
    echo "ERROR: asym must be between 1 and $max_asym"
    exit 1
fi

# ------------------ MAIN LOOP ------------------

for benchmark in "${benchmarks[@]}"; do
    for load in "${loads[@]}"; do

        input_file="${input_dir}/${benchmark}_load_${load}.csv"

        # Loop through timeout settings
        for timeoutTrue in "${timeout_values[@]}"; do

            output_file="${output_dir}/${benchmark}_load_${load}_${run_mode}_timeout_${timeoutTrue}_RTT.csv"

            echo "----------------------------------------"
            echo "Benchmark : $benchmark"
            echo "Load      : 0.$load"
            echo "Run Mode  : $run_mode"
            echo "Timeout   : $timeoutTrue"
            echo "Servers   : $serverCount"
            echo "Spines    : $spineCount"
            echo "Leafs     : $leafCount"
            echo "SL Cap.   : ${spineLeafCapacity} Gbps"
            echo "LS Cap.   : ${leafServerCapacity} Gbps"
            echo "Asym Link : $asym"
            echo "TCP ConnTimeout: ${tcp_conn_timeout_ms} ms"
            echo "TCP SACK       : ${tcp_sack}"
            echo "Drain Time     : ${drain_time} s"
            echo "Input     : $input_file"
            echo "Output    : $output_file"
            echo "----------------------------------------"

            ./ns3 run "scratch/rtt_1 \
                --runMode=${run_mode} \
                --setAlpha=0.125 \
                --setTimeouttrue=${timeoutTrue} \
                --serverCount=${serverCount} \
                --spineCount=${spineCount} \
                --leafCount=${leafCount} \
                --spineLeafCapacity=${spineLeafCapacity} \
                --leafServerCapacity=${leafServerCapacity} \
                --asym=${asym} \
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
            sleep 10
        done

    done
done

echo
echo "========================================"
echo "All runs completed!"
echo "Finished at: $(date)"
echo "========================================"
