#include "ns3/core-module.h"
#include "../scratch/cdf.c"
#include <string>
#include <iostream>
#include <iomanip>
#include <fstream>
#include <stdexcept>


#define LINK_CAPACITY_BASE    1000000000          // 1Gbps





// Port from Traffic Generator
// Acknowledged to https://github.com/HKUST-SING/TrafficGenerator/blob/master/src/common/common.c
double poission_gen_interval(double avg_rate)
{
    if (avg_rate > 0)
       return -logf(1.0 - (double)rand() / RAND_MAX) / avg_rate;
    else
       return 0;
}

template<typename T>
T rand_range (T min, T max)
{
    return min + ((double)max - min) * rand () / RAND_MAX;
}




void generateTrafficCSV(
    const std::string &outputFile,
    int SERVER_COUNT,
    int LEAF_COUNT,
    double requestRate,
    struct cdf_table *cdfTable,
    double START_TIME,
    double FLOW_LAUNCH_END_TIME)
{
    std::ofstream file(outputFile);

    if (!file.is_open())
    {
        throw std::runtime_error("Could not open output CSV file.");
    }

    // CSV header
    file << "index,flowid,src,dst,size,start,establishment,second_index\n";

    long flowCount = 0;

    for (int fromLeafId = 0; fromLeafId < LEAF_COUNT; fromLeafId++)
    {
        for (int i = 0; i < SERVER_COUNT; i++)
        {
            int fromServerIndex = fromLeafId * SERVER_COUNT + i;

            double startTime =
                START_TIME + poission_gen_interval(requestRate);

            while (startTime < FLOW_LAUNCH_END_TIME)
            {
                int destServerIndex = fromServerIndex;

                // Make sure destination is on another leaf
                while (destServerIndex >= fromLeafId * SERVER_COUNT && destServerIndex < fromLeafId * SERVER_COUNT + SERVER_COUNT)
                {
                    destServerIndex = rand_range(0, SERVER_COUNT * LEAF_COUNT);
                }

                // Generate flow size from CDF
                uint32_t flowSize = gen_random_cdf(cdfTable);

                // Write CSV record
                file << flowCount << ","
                     << "flow_" << flowCount << ","
                     << fromServerIndex << ","
                     << destServerIndex << ","
                     << flowSize << ","
                     << std::setprecision(12)
                     << startTime << ","
                     << 0 << ","
                     << 0
                     << "\n";

                flowCount++;

                // Next flow arrival
                startTime += poission_gen_interval(requestRate);
            }
        }
    }

    file.close();

    std::cout << "Generated "
              << flowCount
              << " flows into "
              << outputFile
              << std::endl;
}















//int main( int argc, char *argv[])
//{
//
//    std::string cdfFileName = "examples/load-balance/DCTCP_CDF.txt";
//    double spineLeafCapacity = 10;
//    double leafServerCapacity = 10;
//    double load = 0.1;
//    unsigned randomSeed = 0;
//    int SERVER_COUNT = 4; // Change 8
//    int SPINE_COUNT = 2;  // Change 4
//    int LEAF_COUNT = 2;   // Change 4
//    int LINK_COUNT = 1;   // Change 1
//    uint64_t SPINE_LEAF_CAPACITY = spineLeafCapacity * LINK_CAPACITY_BASE;
//    uint64_t LEAF_SERVER_CAPACITY = leafServerCapacity * LINK_CAPACITY_BASE;
//    long flowCount = 0;
//    long totalFlowSize = 0;
//
//
//
//    double oversubRatio = static_cast<double>(SERVER_COUNT * LEAF_SERVER_CAPACITY) / (SPINE_LEAF_CAPACITY * SPINE_COUNT * LINK_COUNT);
//    NS_LOG_INFO ("Over-subscription ratio: " << oversubRatio);
//
//    NS_LOG_INFO ("Initialize CDF table");
//    struct cdf_table* cdfTable = new cdf_table ();
//    init_cdf (cdfTable);
//    load_cdf (cdfTable, cdfFileName.c_str ());
//
//    NS_LOG_INFO ("Calculating request rate");
//    double requestRate = load * LEAF_SERVER_CAPACITY * SERVER_COUNT / oversubRatio / (8 * avg_cdf (cdfTable)) / SERVER_COUNT;
//    NS_LOG_INFO ("Average request rate: " << requestRate << " per second");
//
//    NS_LOG_INFO ("Initialize random seed: " << randomSeed);
//    if (randomSeed == 0)
//    {
//        srand ((unsigned)time (NULL));
//    }
//    else
//    {
//        srand (randomSeed);
//    }
//
//
//
//
//
//}





int main(int argc, char *argv[])
{
    std::string cdfFileName = "scratch/DM_CDF.txt";

    std::string outputFile = "cdf_traffic/traffic_DM_load_1.csv";

    double spineLeafCapacity = 0.1;
    double leafServerCapacity = 0.1;
    double load = 0.1;

    unsigned randomSeed = 12345;

    int SERVER_COUNT = 4;
    int SPINE_COUNT = 2;
    int LEAF_COUNT = 2;
    int LINK_COUNT = 1;

    // The simulation starting and ending time
    double START_TIME = 0.0;
    double END_TIME = 200;

    uint64_t SPINE_LEAF_CAPACITY = spineLeafCapacity * LINK_CAPACITY_BASE;

    uint64_t LEAF_SERVER_CAPACITY = leafServerCapacity * LINK_CAPACITY_BASE;

    double oversubRatio = static_cast<double>(SERVER_COUNT * LEAF_SERVER_CAPACITY)/(SPINE_LEAF_CAPACITY * SPINE_COUNT * LINK_COUNT);

    std::cout << "Over-subscription ratio: " << oversubRatio << std::endl;


    // Load CDF
    struct cdf_table *cdfTable = new cdf_table();

    init_cdf(cdfTable);

    load_cdf(cdfTable, cdfFileName.c_str());

    std::cout << "\n===== Loaded CDF =====\n";

    for (int i = 0; i < cdfTable->num_entry; i++)
    {
        std::cout << i
                  << ": value = " << cdfTable->entries[i].value
                  << ", cdf = " << cdfTable->entries[i].cdf
                  << std::endl;
    }

    std::cout << "======================\n\n";


    // Calculate request rate
    double requestRate = load * LEAF_SERVER_CAPACITY * SERVER_COUNT / oversubRatio / (8 * avg_cdf(cdfTable)) / SERVER_COUNT;

    std::cout << "Request rate: " << requestRate << " flows/sec/server" << std::endl;

    std::cout << "CDF Average: " << avg_cdf(cdfTable) << " bytes" << std::endl;


    // Random seed
    if (randomSeed == 0)
    {
        srand((unsigned)time(NULL));
    }
    else
    {
        srand(randomSeed);
    }


    // Generate traffic
    generateTrafficCSV(
        outputFile,
        SERVER_COUNT,
        LEAF_COUNT,
        requestRate,
        cdfTable,
        START_TIME,       // START_TIME
        END_TIME       // FLOW_LAUNCH_END_TIME
    );


    delete cdfTable;

    return 0;
}


