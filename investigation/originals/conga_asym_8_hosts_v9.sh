#!/bin/bash

# ------------------ CONFIG ------------------

# Benchmarks (must match Python script)
benchmarks=("private_enterprise" "social_media_cloud" "commercial_cloud" "university")

# Loads: 1 → 9 (represents 0.1 → 0.9)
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

input_dir="/home/hsd/workspace/trafpy/examples/comparison_generator/8_hosts_v9(prob1)"
output_dir="/media/hsd/Storage/ns-3.48/conga_asym_8_hosts_v9(prob1)"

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

