/**
 * @file
 * @brief Generate deterministic cross-leaf Poisson workloads from the CONGA CDFs.
 *
 * Each output trace uses the column names consumed by the existing validation
 * tools while retaining the positional six-column format read by both routing
 * experiment drivers.  The generated workload is independent of a routing
 * policy and can therefore be reused unchanged for CONGA, ECMP, and RTT runs.
 */

#include "cdf.c"

#include "ns3/core-module.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace ns3;

namespace
{

constexpr uint64_t LINK_CAPACITY_BASE = 1000000000; ///< One Gbit/s in bit/s.

/** One CDF input selected for a traffic-generation batch. */
struct CdfSpec
{
    std::string name; ///< Short workload name used in output filenames.
    std::filesystem::path path; ///< CDF text file.
};

/** Statistics recorded alongside one generated workload trace. */
struct TrafficSummary
{
    uint64_t flowCount{0}; ///< Number of generated application flows.
    uint64_t totalBytes{0}; ///< Total requested application payload bytes.
    double firstStart{std::numeric_limits<double>::quiet_NaN()}; ///< First flow start time.
    double lastStart{std::numeric_limits<double>::quiet_NaN()}; ///< Last flow start time.
};

/**
 * Return a pseudo-random value in [0, 1).
 *
 * Dividing by RAND_MAX + 1 avoids both an infinite exponential inter-arrival
 * time and an endpoint index equal to the number of hosts.
 *
 * @return Uniform pseudo-random value in [0, 1).
 */
double
UniformUnit()
{
    return static_cast<double>(std::rand()) / (static_cast<double>(RAND_MAX) + 1.0);
}

/**
 * Draw the next Poisson inter-arrival interval.
 *
 * @param averageRate Mean arrivals per second.
 * @return Non-negative interval in seconds.
 */
double
PoissonInterval(double averageRate)
{
    return averageRate > 0.0 ? -std::log1p(-UniformUnit()) / averageRate : 0.0;
}

/**
 * Draw a host index in [0, upperExclusive).
 *
 * @param upperExclusive Number of eligible host indices.
 * @return Uniformly selected host index.
 */
uint32_t
UniformIndex(uint32_t upperExclusive)
{
    NS_ABORT_MSG_IF(upperExclusive == 0, "Cannot select from an empty host set");
    return static_cast<uint32_t>(UniformUnit() * upperExclusive);
}

/**
 * Convert a comma-separated CDF selection into validated input descriptions.
 *
 * @param cdfDirectory Directory containing DM_CDF.txt and ENT_CDF.txt.
 * @param selection Comma-separated CDF names, for example "DM,ENT".
 * @return Selected CDF files in the requested order.
 */
std::vector<CdfSpec>
SelectCdfs(const std::string& cdfDirectory, const std::string& selection)
{
    std::vector<CdfSpec> result;
    std::stringstream stream(selection);
    std::string token;
    while (std::getline(stream, token, ','))
    {
        token.erase(std::remove_if(token.begin(), token.end(), [](unsigned char character) {
                        return std::isspace(character);
                    }),
                    token.end());
        std::transform(token.begin(), token.end(), token.begin(), [](unsigned char character) {
            return static_cast<char>(std::toupper(character));
        });
        NS_ABORT_MSG_IF(token != "DM" && token != "ENT",
                        "--cdf must contain only DM and/or ENT, not '" << token << "'");
        NS_ABORT_MSG_IF(std::any_of(result.begin(), result.end(), [&token](const CdfSpec& spec) {
                            return spec.name == token;
                        }),
                        "--cdf contains " << token << " more than once");
        result.push_back({token, std::filesystem::path(cdfDirectory) / (token + "_CDF.txt")});
    }
    NS_ABORT_MSG_IF(result.empty(), "--cdf must select at least one CDF");
    return result;
}

/**
 * Check that a loaded CDF can describe a probability distribution.
 *
 * @param table Loaded CDF table.
 * @param path CDF path used in diagnostic messages.
 */
void
ValidateCdf(const cdf_table& table, const std::filesystem::path& path)
{
    NS_ABORT_MSG_IF(table.num_entry <= 0, "CDF contains no entries: " << path);
    double previousValue = -std::numeric_limits<double>::infinity();
    double previousCdf = 0.0;
    for (int index = 0; index < table.num_entry; ++index)
    {
        const cdf_entry& entry = table.entries[index];
        NS_ABORT_MSG_IF(!std::isfinite(entry.value) || !std::isfinite(entry.cdf),
                        "CDF has a non-finite entry: " << path);
        NS_ABORT_MSG_IF(entry.value < previousValue || entry.cdf < previousCdf || entry.cdf < 0.0 ||
                            entry.cdf > 1.0,
                        "CDF must have non-decreasing values and probabilities in [0, 1]: " << path);
        previousValue = entry.value;
        previousCdf = entry.cdf;
    }
    NS_ABORT_MSG_IF(std::abs(previousCdf - 1.0) > 1e-12,
                    "CDF must end at cumulative probability 1: " << path);
}

/**
 * Generate one cross-leaf workload and return its realized traffic summary.
 *
 * @param outputFile CSV trace to write.
 * @param serverCount Number of servers per leaf.
 * @param leafCount Number of leaves.
 * @param requestRate Target arrival rate per server in flows/s.
 * @param table CDF used to sample flow sizes.
 * @param startTime Beginning of the launch window in seconds.
 * @param launchEndTime End of the launch window in seconds.
 * @return Count, bytes, and first/last flow times for the generated trace.
 */
TrafficSummary
GenerateTrafficCsv(const std::filesystem::path& outputFile,
                   uint32_t serverCount,
                   uint32_t leafCount,
                   double requestRate,
                   cdf_table* table,
                   double startTime,
                   double launchEndTime)
{
    std::ofstream file(outputFile);
    NS_ABORT_MSG_IF(!file, "Could not open output CSV file: " << outputFile);

    // These names make the output directly compatible with compare_checked.py
    // and compare_readme_figures.ipynb. The routing drivers read the same first
    // six fields positionally, so no routing-parser change is needed.
    file << "index,flow_id,sn,dn,flow_size,event_time,establishment,second_index\n";
    file << std::setprecision(17);

    TrafficSummary summary;
    const uint32_t hostCount = serverCount * leafCount;
    for (uint32_t sourceLeaf = 0; sourceLeaf < leafCount; ++sourceLeaf)
    {
        for (uint32_t sourceOffset = 0; sourceOffset < serverCount; ++sourceOffset)
        {
            const uint32_t source = sourceLeaf * serverCount + sourceOffset;
            double flowStart = startTime + PoissonInterval(requestRate);
            while (flowStart < launchEndTime)
            {
                uint32_t destination = source;
                do
                {
                    destination = UniformIndex(hostCount);
                } while (destination / serverCount == sourceLeaf);

                const double sampledSize = gen_random_cdf(table);
                NS_ABORT_MSG_IF(!std::isfinite(sampledSize) || sampledSize < 0.0 ||
                                    sampledSize > std::numeric_limits<uint32_t>::max(),
                                "CDF produced an invalid flow size");
                // A zero-size CDF sample occurs only at the mathematical CDF
                // endpoint. Ensure a valid BulkSend MaxBytes value if rand()
                // happens to select that endpoint exactly.
                const uint64_t flowSize =
                    std::max<uint64_t>(1, static_cast<uint64_t>(sampledSize));

                file << summary.flowCount << ",flow_" << summary.flowCount << ',' << source << ','
                     << destination << ',' << flowSize << ',' << flowStart << ",0,0\n";
                if (summary.flowCount == 0)
                {
                    summary.firstStart = flowStart;
                }
                summary.lastStart = flowStart;
                ++summary.flowCount;
                summary.totalBytes += flowSize;
                flowStart += PoissonInterval(requestRate);
            }
        }
    }
    return summary;
}

/**
 * Write reproducibility and realized-load information beside a generated trace.
 *
 * @param path Manifest path.
 * @param spec CDF description.
 * @param seed Seed used for this CDF/load pair.
 * @param targetLoad Requested normalized load.
 * @param serverCount Number of servers per leaf.
 * @param spineCount Number of spines.
 * @param leafCount Number of leaves.
 * @param linkCount Parallel links per leaf-spine pair.
 * @param spineLeafCapacityGbps Spine-leaf rate in Gbit/s.
 * @param leafServerCapacityGbps Leaf-server rate in Gbit/s.
 * @param launchStart Launch-window start in seconds.
 * @param launchEnd Launch-window end in seconds.
 * @param meanFlowBytes Mean CDF flow size in bytes.
 * @param requestRate Target arrival rate per server in flows/s.
 * @param summary Realized trace summary.
 */
void
WriteManifest(const std::filesystem::path& path,
              const CdfSpec& spec,
              uint32_t seed,
              double targetLoad,
              uint32_t serverCount,
              uint32_t spineCount,
              uint32_t leafCount,
              uint32_t linkCount,
              double spineLeafCapacityGbps,
              double leafServerCapacityGbps,
              double launchStart,
              double launchEnd,
              double meanFlowBytes,
              double requestRate,
              const TrafficSummary& summary)
{
    std::ofstream manifest(path);
    NS_ABORT_MSG_IF(!manifest, "Could not open workload manifest: " << path);
    const double launchDuration = launchEnd - launchStart;
    const double expectedAggregateBps = requestRate * serverCount * leafCount * meanFlowBytes * 8.0;
    const double realizedAggregateBps =
        launchDuration > 0.0 ? summary.totalBytes * 8.0 / launchDuration : 0.0;

    manifest << "CDF,Seed,TargetLoad,ServerCount,SpineCount,LeafCount,LinkCount,"
                "SpineLeafCapacityGbps,LeafServerCapacityGbps,LaunchStartS,LaunchEndS,"
                "CdfMeanBytes,RequestRateFlowsPerSecondPerServer,ExpectedAggregateBps,"
                "GeneratedFlows,GeneratedBytes,RealizedAggregateBps,FirstStartS,LastStartS\n";
    manifest << std::setprecision(17) << spec.name << ',' << seed << ',' << targetLoad << ','
             << serverCount << ',' << spineCount << ',' << leafCount << ',' << linkCount << ','
             << spineLeafCapacityGbps << ',' << leafServerCapacityGbps << ',' << launchStart << ','
             << launchEnd << ',' << meanFlowBytes << ',' << requestRate << ','
             << expectedAggregateBps << ',' << summary.flowCount << ',' << summary.totalBytes << ','
             << realizedAggregateBps << ',' << summary.firstStart << ',' << summary.lastStart << '\n';
}

} // namespace

/** Generate one DM and/or ENT trace for every requested offered load. */
int
main(int argc, char* argv[])
{
    uint32_t serverCount = 4;
    uint32_t spineCount = 2;
    uint32_t leafCount = 2;
    uint32_t linkCount = 1;
    double spineLeafCapacity = 0.1;
    double leafServerCapacity = 0.1;
    double launchStartTime = 0.0;
    double launchEndTime = 200.0;
    uint32_t loadFirst = 1;
    uint32_t loadLast = 9;
    uint32_t baseRandomSeed = 12345;
    std::string cdfDirectory = "scratch";
    std::string cdfSelection = "DM,ENT";
    std::string outputDirectory = "cdf_traffic";

    CommandLine commandLine;
    commandLine.AddValue("serverCount", "Servers per leaf", serverCount);
    commandLine.AddValue("spineCount", "Number of spine switches", spineCount);
    commandLine.AddValue("leafCount", "Number of leaf switches", leafCount);
    commandLine.AddValue("linkCount", "Parallel links per leaf-spine pair", linkCount);
    commandLine.AddValue("spineLeafCapacity", "Spine-leaf capacity in Gbit/s", spineLeafCapacity);
    commandLine.AddValue("leafServerCapacity", "Leaf-server capacity in Gbit/s", leafServerCapacity);
    commandLine.AddValue("launchStartTime", "First possible traffic-launch time in seconds", launchStartTime);
    commandLine.AddValue("launchEndTime", "Traffic-launch cutoff time in seconds", launchEndTime);
    commandLine.AddValue("loadFirst", "First integer offered load, where 1 means 0.1", loadFirst);
    commandLine.AddValue("loadLast", "Last integer offered load, where 9 means 0.9", loadLast);
    commandLine.AddValue("baseRandomSeed", "Base workload seed", baseRandomSeed);
    commandLine.AddValue("cdfDirectory", "Directory containing DM_CDF.txt and ENT_CDF.txt", cdfDirectory);
    commandLine.AddValue("cdf", "Comma-separated CDF selection: DM, ENT, or DM,ENT", cdfSelection);
    commandLine.AddValue("outputDirectory", "Directory for generated CSV traces", outputDirectory);
    commandLine.Parse(argc, argv);

    NS_ABORT_MSG_IF(serverCount == 0 || spineCount == 0 || leafCount < 2 || linkCount == 0,
                    "The generator needs positive topology counts and at least two leaves");
    NS_ABORT_MSG_IF(spineLeafCapacity <= 0.0 || leafServerCapacity <= 0.0,
                    "Link capacities must be positive");
    NS_ABORT_MSG_IF(launchEndTime <= launchStartTime,
                    "launchEndTime must be greater than launchStartTime");
    NS_ABORT_MSG_IF(loadFirst == 0 || loadLast > 9 || loadFirst > loadLast,
                    "Loads must be integer values in the inclusive range [1, 9]");

    const std::vector<CdfSpec> cdfs = SelectCdfs(cdfDirectory, cdfSelection);
    const uint64_t spineLeafCapacityBps =
        static_cast<uint64_t>(spineLeafCapacity * LINK_CAPACITY_BASE);
    const uint64_t leafServerCapacityBps =
        static_cast<uint64_t>(leafServerCapacity * LINK_CAPACITY_BASE);
    const double oversubscription = static_cast<double>(serverCount * leafServerCapacityBps) /
                                   (spineLeafCapacityBps * spineCount * linkCount);
    NS_ABORT_MSG_IF(oversubscription <= 0.0, "Calculated non-positive oversubscription ratio");

    std::filesystem::create_directories(outputDirectory);
    std::cout << "Generating " << cdfs.size() << " CDF family or families for loads " << loadFirst
              << " through " << loadLast << "\n";
    std::cout << "Output directory: " << std::filesystem::absolute(outputDirectory) << "\n";
    std::cout << "Oversubscription ratio: " << oversubscription << "\n";

    for (uint32_t loadIndex = loadFirst; loadIndex <= loadLast; ++loadIndex)
    {
        const double targetLoad = loadIndex / 10.0;
        for (uint32_t cdfIndex = 0; cdfIndex < cdfs.size(); ++cdfIndex)
        {
            const CdfSpec& spec = cdfs[cdfIndex];
            NS_ABORT_MSG_IF(!std::filesystem::is_regular_file(spec.path),
                            "CDF file does not exist or is not a regular file: " << spec.path);
            cdf_table table;
            init_cdf(&table);
            load_cdf(&table, spec.path.string().c_str());
            ValidateCdf(table, spec.path);
            const double meanFlowBytes = avg_cdf(&table);
            NS_ABORT_MSG_IF(meanFlowBytes <= 0.0, "CDF has a non-positive mean: " << spec.path);

            const double requestRate = targetLoad * leafServerCapacityBps * serverCount /
                                       oversubscription / (8.0 * meanFlowBytes) / serverCount;
            const uint32_t seed = baseRandomSeed + cdfIndex * 100 + loadIndex;
            std::srand(seed);

            const std::filesystem::path outputFile =
                std::filesystem::path(outputDirectory) /
                (spec.name + "_load_" + std::to_string(loadIndex) + ".csv");
            const TrafficSummary summary = GenerateTrafficCsv(outputFile,
                                                               serverCount,
                                                               leafCount,
                                                               requestRate,
                                                               &table,
                                                               launchStartTime,
                                                               launchEndTime);
            WriteManifest(outputFile.string() + ".manifest.csv",
                          spec,
                          seed,
                          targetLoad,
                          serverCount,
                          spineCount,
                          leafCount,
                          linkCount,
                          spineLeafCapacity,
                          leafServerCapacity,
                          launchStartTime,
                          launchEndTime,
                          meanFlowBytes,
                          requestRate,
                          summary);
            free_cdf(&table);

            std::cout << spec.name << " load " << targetLoad << ": " << summary.flowCount
                      << " flows, " << summary.totalBytes << " requested bytes, seed " << seed
                      << " -> " << outputFile << "\n";
        }
    }
    return 0;
}
