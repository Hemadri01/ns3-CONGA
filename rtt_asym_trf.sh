#!/bin/bash
# Run one selected RTT-routing policy against 100 Mbit/s CDF traffic with one
# spine-leaf link reduced to 50 Mbit/s.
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
inter_run_delay="${INTER_RUN_DELAY:-10}"

# Generated CDF workload families and the supported asymmetric load range.
benchmarks=("DM" "ENT")
loads=(1 2 3 4 5 6 7)

# The traces were generated for healthy 100 Mbit/s links. --asym below changes
# only the selected leaf-spine link to half of this capacity.
serverCount="${SERVER_COUNT:-4}"
spineCount="${SPINE_COUNT:-2}"
leafCount="${LEAF_COUNT:-2}"
spineLeafCapacity="${SPINE_LEAF_CAPACITY_GBPS:-0.1}"
leafServerCapacity="${LEAF_SERVER_CAPACITY_GBPS:-0.1}"

# Leaf-major link index: 1 means Leaf 0 <-> Spine 0.
asym="${ASYM_LINK:-1}"

input_dir="${CDF_TRAFFIC_DIR:-${script_dir}/cdf_traffic_100mbps}"
output_dir="${RTT_CDF_OUTPUT_DIR:-${script_dir}/rtt_asym_cdf_100mbps}"
mkdir -p "$output_dir"

# Keep the same policy choices as rtt_asym_8_hosts_v9.sh.
echo "========================================"
echo "Available Run Modes"
echo "========================================"
echo "1) WEIGHTED_ECMP"
echo "2) POWER_OF_2_RANDOM"
echo "3) POWER_OF_2_TOP2"
echo "4) LOWEST_RTT"
echo "========================================"

read -r -p "Choose run mode [1-4]: " choice

case "$choice" in
    1) run_mode="WEIGHTED_ECMP" ;;
    2) run_mode="POWER_OF_2_RANDOM" ;;
    3) run_mode="POWER_OF_2_TOP2" ;;
    4) run_mode="LOWEST_RTT" ;;
    *)
        echo "Invalid choice!" >&2
        exit 1
        ;;
esac

# Match the 8-host script: Random-Two uses its RTT-derived flowlet interval.
if [[ "$run_mode" == "POWER_OF_2_RANDOM" ]]; then
    timeout_values=("false")
    echo "Random-Two uses the RTT-derived flowlet timeout; fixed 500 us is excluded."
else
    timeout_values=("true" "false")
fi

max_asym=$((leafCount * spineCount))
if [ "$asym" -lt 1 ] || [ "$asym" -gt "$max_asym" ]; then
    echo "ERROR: asym must be between 1 and $max_asym" >&2
    exit 1
fi

echo
echo "Selected Run Mode: $run_mode"
echo
echo "Topology Configuration:"
echo "  Servers              : $serverCount"
echo "  Spines               : $spineCount"
echo "  Leafs                : $leafCount"
echo "  Spine-Leaf Capacity  : ${spineLeafCapacity} Gbps"
echo "  Leaf-Server Capacity : ${leafServerCapacity} Gbps"
echo "  Asym Link            : $asym (0.5 Gbps)"
echo "  Inter-run Delay      : ${inter_run_delay} s"
echo

for benchmark in "${benchmarks[@]}"; do
    for load in "${loads[@]}"; do
        input_file="${input_dir}/${benchmark}_load_${load}.csv"
        [[ -f "$input_file" ]] || { echo "Missing generated trace: $input_file" >&2; exit 1; }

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
            [[ "$inter_run_delay" == 0 ]] || sleep "$inter_run_delay"
        done
    done
done

echo
echo "========================================"
echo "All runs completed!"
echo "Finished at: $(date)"
echo "========================================"
