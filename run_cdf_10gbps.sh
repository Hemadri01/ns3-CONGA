#!/bin/bash
# Run one selected 10 Gbit/s CDF simulation selected by its first argument.
#
# Supported scenarios are conga-sym, conga-asym, rtt-sym, and rtt-asym. The
# script asks for one workload, load, and routing policy so a terminal runs one
# simulation at a time. Batch callers can set CDF_WORKLOAD_CHOICE,
# CDF_LOAD_INDEX, and CDF_ALGORITHM_CHOICE to select the same menu options.
set -euo pipefail

script_dir="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
cd "$script_dir"

batch="${1:-}"
conga_trace_delivery="${CONGA_TRACE_DELIVERY:-false}"
conga_output_suffix=""
run_suffix="${CDF_RUN_SUFFIX:-}"
if [[ "$batch" == conga-* ]]; then
    case "$conga_trace_delivery" in
        true) ;;
        false) conga_output_suffix="_no_delivery" ;;
        *)
            echo "CONGA_TRACE_DELIVERY must be true or false." >&2
            exit 2
            ;;
    esac
fi
case "$batch" in
    conga-sym)
        driver="scratch/Conga_ECMP"
        output_dir="${CONGA_CDF_OUTPUT_DIR:-${script_dir}/conga_sym_cdf_10gbps${run_suffix}${conga_output_suffix}}"
        load_last=9
        asymmetric=false
        max_load=9
        ;;
    conga-asym)
        driver="scratch/Conga_ECMP"
        output_dir="${CONGA_CDF_OUTPUT_DIR:-${script_dir}/conga_asym_cdf_10gbps${run_suffix}${conga_output_suffix}}"
        load_last=7
        asymmetric=true
        max_load=7
        ;;
    rtt-sym)
        driver="scratch/rtt_1"
        output_dir="${RTT_CDF_OUTPUT_DIR:-${script_dir}/rtt_sym_cdf_10gbps${run_suffix}}"
        load_last=9
        asymmetric=false
        max_load=9
        ;;
    rtt-asym)
        driver="scratch/rtt_1"
        output_dir="${RTT_CDF_OUTPUT_DIR:-${script_dir}/rtt_asym_cdf_10gbps${run_suffix}}"
        load_last=7
        asymmetric=true
        max_load=7
        ;;
    *)
        echo "Usage: $0 {conga-sym|conga-asym|rtt-sym|rtt-asym}" >&2
        exit 2
        ;;
esac

# Batch runners may use every generated 5-second load, including asymmetric
# loads 0.8 and 0.9. Existing interactive scripts keep their old limits.
if [[ -n "${CDF_MAX_LOAD:-}" ]]; then
    if ! [[ "$CDF_MAX_LOAD" =~ ^[1-9]$ ]]; then
        echo "CDF_MAX_LOAD must be an integer from 1 to 9." >&2
        exit 2
    fi
    max_load="$CDF_MAX_LOAD"
fi

drain_time="${DRAIN_TIME:-30}"
util_end="${LINK_UTIL_END:-10}"
tcp_conn_timeout_ms="${TCP_CONN_TIMEOUT_MS:-3000}"
tcp_sack="${TCP_SACK:-true}"
conga_flowlet_timeout_us="${CONGA_FLOWLET_TIMEOUT_US:-500}"
conga_aware_asym="${CONGA_AWARE_ASYM:-true}"
routing_random_seed="${ROUTING_RANDOM_SEED:-1}"
server_count="${SERVER_COUNT:-4}"
spine_count="${SPINE_COUNT:-2}"
leaf_count="${LEAF_COUNT:-2}"
spine_leaf_capacity="${SPINE_LEAF_CAPACITY_GBPS:-10}"
leaf_server_capacity="${LEAF_SERVER_CAPACITY_GBPS:-10}"
input_dir="${CDF_TRAFFIC_DIR:-${script_dir}/cdf_traffic_10gbps}"

workload_choice="${CDF_WORKLOAD_CHOICE:-}"
if [[ -z "$workload_choice" ]]; then
    read -r -p "Workload [1=DM, 2=ENT]: " workload_choice
fi
case "$workload_choice" in
    1) workload="DM" ;;
    2) workload="ENT" ;;
    *)
        echo "Workload must be 1 (DM) or 2 (ENT)." >&2
        exit 2
        ;;
esac

load="${CDF_LOAD_INDEX:-}"
if [[ -z "$load" ]]; then
    read -r -p "Load index [1-${max_load}] (1 means 0.1): " load
fi
if ! [[ "$load" =~ ^[0-9]+$ ]] || (( load < 1 || load > max_load )); then
    echo "Load must be an integer from 1 to ${max_load}." >&2
    exit 2
fi

if [[ "$driver" == "scratch/Conga_ECMP" ]]; then
    algorithm_choice="${CDF_ALGORITHM_CHOICE:-}"
    if [[ -z "$algorithm_choice" ]]; then
        read -r -p "Algorithm [1=CONGA, 2=ECMP]: " algorithm_choice
    fi
    case "$algorithm_choice" in
        1) run_mode="Conga" ;;
        2) run_mode="ECMP" ;;
        *)
            echo "Algorithm must be 1 (CONGA) or 2 (ECMP)." >&2
            exit 2
            ;;
    esac
else
    echo "Algorithm:"
    echo "  1) Weighted-ECMP, fixed 500 us timeout"
    echo "  2) Weighted-ECMP, RTT-derived timeout"
    echo "  3) Random-Two, RTT-derived timeout"
    algorithm_choice="${CDF_ALGORITHM_CHOICE:-}"
    if [[ -z "$algorithm_choice" ]]; then
        read -r -p "Choose algorithm [1-3]: " algorithm_choice
    fi
    case "$algorithm_choice" in
        1)
            run_mode="WEIGHTED_ECMP"
            timeout_true=true
            ;;
        2)
            run_mode="WEIGHTED_ECMP"
            timeout_true=false
            ;;
        3)
            run_mode="POWER_OF_2_RANDOM"
            timeout_true=false
            ;;
        *)
            echo "Algorithm must be an integer from 1 to 3." >&2
            exit 2
            ;;
    esac
fi

mkdir -p "$output_dir"
echo "Scenario: $batch"
echo "Healthy fabric: ${spine_leaf_capacity} Gbit/s spine-leaf, ${leaf_server_capacity} Gbit/s leaf-server"
echo "Input traces: $input_dir"
echo "Output directory: $output_dir"
echo "Link utilization window: 0-${util_end} s"
if [[ "$driver" == "scratch/Conga_ECMP" ]]; then
    echo "Application delivery tracing: $conga_trace_delivery"
fi

input_file="${input_dir}/${workload}_load_${load}.csv"
[[ -f "$input_file" ]] || {
    if [[ "$run_suffix" == "_5s" ]]; then
        echo "Missing generated trace: $input_file. Run generate_cdf_traffic_10gbps_5s.sh first." >&2
    else
        echo "Missing generated trace: $input_file. Run generate_cdf_traffic_10gbps.sh first." >&2
    fi
    exit 1
}

if [[ "$driver" == "scratch/Conga_ECMP" ]]; then
    output_file="${output_dir}/${workload}_load_${load}_${run_mode}.csv"
    if [[ "$conga_trace_delivery" == false ]] &&
       [[ -e "${output_file}.flows.csv" || -e "${output_file}.flows.csv.audit.csv" ]]; then
        echo "Existing delivery sidecars found for $output_file; choose a clean output directory." >&2
        exit 1
    fi
    command="${driver} \
        --runMode=${run_mode} \
        --randomSeed=${routing_random_seed} \
        --congaFlowletTimeout=${conga_flowlet_timeout_us} \
        --serverCount=${server_count} \
        --spineCount=${spine_count} \
        --leafCount=${leaf_count} \
        --spineLeafCapacity=${spine_leaf_capacity} \
        --leafServerCapacity=${leaf_server_capacity} \
        --drainTime=${drain_time} \
        --utilEnd=${util_end} \
        --tcpConnTimeoutMs=${tcp_conn_timeout_ms} \
        --tcpSack=${tcp_sack} \
        --traceDelivery=${conga_trace_delivery} \
        --inputFile=${input_file} \
        --outputFile=${output_file}"
    if [[ "$asymmetric" == true ]]; then
        command+=" --asymCapacity2=true --congaAwareAsym=${conga_aware_asym}"
    fi
else
    output_file="${output_dir}/${workload}_load_${load}_${run_mode}_timeout_${timeout_true}_RTT.csv"
    command="${driver} \
        --runMode=${run_mode} \
        --setAlpha=0.125 \
        --setTimeouttrue=${timeout_true} \
        --serverCount=${server_count} \
        --spineCount=${spine_count} \
        --leafCount=${leaf_count} \
        --spineLeafCapacity=${spine_leaf_capacity} \
        --leafServerCapacity=${leaf_server_capacity} \
        --drainTime=${drain_time} \
        --utilEnd=${util_end} \
        --tcpConnTimeoutMs=${tcp_conn_timeout_ms} \
        --tcpSack=${tcp_sack} \
        --inputFile=${input_file} \
        --outputFile=${output_file}"
    if [[ "$asymmetric" == true ]]; then
        command+=" --asym=1"
    fi
fi

echo "CDF=${workload} load=0.${load} mode=${run_mode} input=${input_file}"
./ns3 run "$command"
echo "Completed: $output_file"
