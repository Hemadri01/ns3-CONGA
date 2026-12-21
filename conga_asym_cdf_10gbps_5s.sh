#!/bin/bash
# Run all loads of one 5-second CDF workload on the asym fabric.
set -euo pipefail
script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir"

# ------------------ CONFIG ------------------
benchmark="${1:-}"
if [[ -z "$benchmark" ]]; then
    read -r -p "Workload [DM or ENT]: " benchmark
fi
benchmark="${benchmark^^}"
case "$benchmark" in
    DM|ENT) ;;
    *) echo "Usage: $0 {DM|ENT} [Conga|ECMP|both]" >&2; exit 2 ;;
esac
loads=(1 2 3 4 5 6 7 8 9)
mode_choice="${2:-both}"
case "$mode_choice" in
    both) run_modes=("Conga" "ECMP") ;;
    Conga|ECMP) run_modes=("$mode_choice") ;;
    *) echo "Mode must be Conga, ECMP, or both." >&2; exit 2 ;;
esac
if (( $# > 2 )); then
    echo "Usage: $0 {DM|ENT} [Conga|ECMP|both]" >&2
    exit 2
fi

# ------------------ TOPOLOGY AND TCP CONFIG ------------------
serverCount="${SERVER_COUNT:-4}"
spineCount="${SPINE_COUNT:-2}"
leafCount="${LEAF_COUNT:-2}"
spineLeafCapacity="${SPINE_LEAF_CAPACITY_GBPS:-10}"
leafServerCapacity="${LEAF_SERVER_CAPACITY_GBPS:-10}"
asymCapacity2=true
conga_aware_asym="${CONGA_AWARE_ASYM:-true}"
conga_flowlet_timeout_us="${CONGA_FLOWLET_TIMEOUT_US:-500}"
routing_random_seed="${ROUTING_RANDOM_SEED:-1}"
drain_time="${DRAIN_TIME:-30}"
tcp_conn_timeout_ms="${TCP_CONN_TIMEOUT_MS:-3000}"
tcp_sack="${TCP_SACK:-true}"
enable_large_dup_ack="${ENABLE_LARGE_DUP_ACK:-false}"
enable_large_syn_retries="${ENABLE_LARGE_SYN_RETRIES:-false}"
enable_fast_reconnection="${ENABLE_FAST_RECONNECTION:-false}"
enable_large_data_retries="${ENABLE_LARGE_DATA_RETRIES:-false}"

# ------------------ PATHS ------------------
input_dir="${CDF_TRAFFIC_DIR:-${script_dir}/cdf_traffic_10gbps_5s}"
output_dir="${script_dir}/conga_asym_cdf_10gbps_5s"

# ------------------ MAIN LOOP ------------------
for load in "${loads[@]}"; do
    input_file="${input_dir}/${benchmark}_load_${load}.csv"
    if [[ ! -s "$input_file" ]]; then
        echo "Missing input trace: $input_file" >&2
        exit 1
    fi
    for run_mode in "${run_modes[@]}"; do
        output_file="${output_dir}/${benchmark}_load_${load}_${run_mode}.csv"
        if [[ -s "$output_file" && -s "${output_file}.flows.csv" &&
              -s "${output_file}.flows.csv.audit.csv" ]]; then
            last_line="$(tail -n 1 "$output_file")"
            if [[ "$last_line" =~ ^[0-9]+,[0-9]+,[0-9.]+,[0-9]+,[0-9.]+$ ]]; then
                echo "SKIP completed: $output_file"
                continue
            fi
        fi
        if [[ -e "$output_file" || -e "${output_file}.flows.csv" ||
              -e "${output_file}.flows.csv.audit.csv" ]]; then
            echo "Incomplete output exists; inspect it before resuming: $output_file" >&2
            exit 1
        fi

        echo "----------------------------------------"
        echo "Workload : $benchmark"
        echo "Load     : 0.$load"
        echo "Mode     : $run_mode"
        echo "Topology : asym"
        echo "Input    : $input_file"
        echo "Output   : $output_file"
        echo "----------------------------------------"
        if [[ "${CDF_DRY_RUN:-false}" == true ]]; then
            continue
        fi
        mkdir -p "$output_dir"
        ./ns3 run "scratch/Conga_ECMP \
            --runMode=${run_mode} \
            --randomSeed=${routing_random_seed} \
            --congaFlowletTimeout=${conga_flowlet_timeout_us} \
            --serverCount=${serverCount} \
            --spineCount=${spineCount} \
            --leafCount=${leafCount} \
            --spineLeafCapacity=${spineLeafCapacity} \
            --leafServerCapacity=${leafServerCapacity} \
            --asymCapacity2=${asymCapacity2} \
            --congaAwareAsym=${conga_aware_asym} \
            --drainTime=${drain_time} \
            --utilEnd=5 \
            --tcpConnTimeoutMs=${tcp_conn_timeout_ms} \
            --tcpSack=${tcp_sack} \
            --enableLargeDupAck=${enable_large_dup_ack} \
            --enableLargeSynRetries=${enable_large_syn_retries} \
            --enableFastReConnection=${enable_fast_reconnection} \
            --enableLargeDataRetries=${enable_large_data_retries} \
            --traceDelivery=true \
            --inputFile=${input_file} \
            --outputFile=${output_file}"
        echo "Done -> $output_file"
    done
done

echo "All selected asym CONGA/ECMP runs completed."
