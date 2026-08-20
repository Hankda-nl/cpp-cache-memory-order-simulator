#include <algorithm>
#include <cstdint>
#include <deque>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace {

constexpr const char* kVersion = "1.0.0";

struct CacheLine {
    bool valid = false;
    bool dirty = false;
    std::uint64_t tag = 0;
};

struct CacheStats {
    std::uint64_t accesses = 0;
    std::uint64_t reads = 0;
    std::uint64_t writes = 0;
    std::uint64_t hits = 0;
    std::uint64_t misses = 0;
    std::uint64_t evictions = 0;
    std::uint64_t dirty_evictions = 0;
    std::uint64_t memory_reads = 0;
    std::uint64_t memory_writes = 0;
};

enum class WritePolicy {
    WriteBack,
    WriteThrough,
};

struct CacheConfig {
    std::uint64_t capacity_bytes = 64;
    std::uint64_t line_size_bytes = 16;
    WritePolicy write_policy = WritePolicy::WriteBack;
    bool fault_skip_dirty_writeback = false;
};

class DirectMappedCache {
  public:
    explicit DirectMappedCache(CacheConfig config) : config_(config) {
        if (config_.capacity_bytes == 0 || config_.line_size_bytes == 0) {
            throw std::invalid_argument("capacity and line size must be positive");
        }
        if (config_.capacity_bytes % config_.line_size_bytes != 0) {
            throw std::invalid_argument("capacity must be a multiple of line size");
        }
        const std::uint64_t line_count = config_.capacity_bytes / config_.line_size_bytes;
        if (line_count == 0) {
            throw std::invalid_argument("cache must contain at least one line");
        }
        lines_.resize(static_cast<std::size_t>(line_count));
    }

    void access(char operation, std::uint64_t address) {
        ++stats_.accesses;
        if (operation == 'R') {
            ++stats_.reads;
        } else if (operation == 'W') {
            ++stats_.writes;
        } else {
            throw std::invalid_argument("operation must be R or W");
        }

        const std::uint64_t block = address / config_.line_size_bytes;
        const std::uint64_t index = block % lines_.size();
        const std::uint64_t tag = block / lines_.size();
        CacheLine& line = lines_.at(static_cast<std::size_t>(index));

        if (line.valid && line.tag == tag) {
            ++stats_.hits;
        } else {
            ++stats_.misses;
            ++stats_.memory_reads;  // Both policies use write-allocate.
            if (line.valid) {
                ++stats_.evictions;
                if (config_.write_policy == WritePolicy::WriteBack && line.dirty) {
                    ++stats_.dirty_evictions;
                    if (!config_.fault_skip_dirty_writeback) {
                        ++stats_.memory_writes;
                    }
                }
            }
            line.valid = true;
            line.dirty = false;
            line.tag = tag;
        }

        if (operation == 'W') {
            if (config_.write_policy == WritePolicy::WriteBack) {
                line.dirty = true;
            } else {
                line.dirty = false;
                ++stats_.memory_writes;
            }
        }
    }

    [[nodiscard]] const CacheStats& stats() const { return stats_; }

    [[nodiscard]] std::uint64_t dirty_lines_at_end() const {
        return static_cast<std::uint64_t>(std::count_if(
            lines_.begin(), lines_.end(), [](const CacheLine& line) { return line.valid && line.dirty; }));
    }

    [[nodiscard]] std::uint64_t line_count() const {
        return static_cast<std::uint64_t>(lines_.size());
    }

  private:
    CacheConfig config_;
    std::vector<CacheLine> lines_;
    CacheStats stats_;
};

struct Store {
    char variable = 'x';
    int value = 0;
};

struct LitmusState {
    int pc0 = 0;
    int pc1 = 0;
    int x = 0;
    int y = 0;
    int r0 = 0;
    int r1 = 0;
    bool r0_set = false;
    bool r1_set = false;
    std::deque<Store> buffer0;
    std::deque<Store> buffer1;
};

enum class MemoryModel {
    SequentialConsistency,
    TsoLike,
};

std::string state_key(const LitmusState& state) {
    std::ostringstream stream;
    stream << state.pc0 << ',' << state.pc1 << ',' << state.x << ',' << state.y << ','
           << state.r0_set << ',' << state.r0 << ',' << state.r1_set << ',' << state.r1 << '|';
    for (const Store& store : state.buffer0) {
        stream << store.variable << ':' << store.value << ',';
    }
    stream << '|';
    for (const Store& store : state.buffer1) {
        stream << store.variable << ':' << store.value << ',';
    }
    return stream.str();
}

int read_with_forwarding(const LitmusState& state, int thread, char variable) {
    const std::deque<Store>& buffer = thread == 0 ? state.buffer0 : state.buffer1;
    for (auto iterator = buffer.rbegin(); iterator != buffer.rend(); ++iterator) {
        if (iterator->variable == variable) {
            return iterator->value;
        }
    }
    return variable == 'x' ? state.x : state.y;
}

void apply_store_to_memory(LitmusState& state, const Store& store) {
    if (store.variable == 'x') {
        state.x = store.value;
    } else {
        state.y = store.value;
    }
}

std::vector<LitmusState> next_states(const LitmusState& state, MemoryModel model) {
    std::vector<LitmusState> next;

    if (state.pc0 == 0) {
        LitmusState candidate = state;
        if (model == MemoryModel::SequentialConsistency) {
            candidate.x = 1;
        } else {
            candidate.buffer0.push_back(Store{'x', 1});
        }
        candidate.pc0 = 1;
        next.push_back(candidate);
    } else if (state.pc0 == 1) {
        LitmusState candidate = state;
        candidate.r0 = model == MemoryModel::SequentialConsistency
                           ? candidate.y
                           : read_with_forwarding(candidate, 0, 'y');
        candidate.r0_set = true;
        candidate.pc0 = 2;
        next.push_back(candidate);
    }

    if (state.pc1 == 0) {
        LitmusState candidate = state;
        if (model == MemoryModel::SequentialConsistency) {
            candidate.y = 1;
        } else {
            candidate.buffer1.push_back(Store{'y', 1});
        }
        candidate.pc1 = 1;
        next.push_back(candidate);
    } else if (state.pc1 == 1) {
        LitmusState candidate = state;
        candidate.r1 = model == MemoryModel::SequentialConsistency
                           ? candidate.x
                           : read_with_forwarding(candidate, 1, 'x');
        candidate.r1_set = true;
        candidate.pc1 = 2;
        next.push_back(candidate);
    }

    if (model == MemoryModel::TsoLike && !state.buffer0.empty()) {
        LitmusState candidate = state;
        const Store store = candidate.buffer0.front();
        candidate.buffer0.pop_front();
        apply_store_to_memory(candidate, store);
        next.push_back(candidate);
    }
    if (model == MemoryModel::TsoLike && !state.buffer1.empty()) {
        LitmusState candidate = state;
        const Store store = candidate.buffer1.front();
        candidate.buffer1.pop_front();
        apply_store_to_memory(candidate, store);
        next.push_back(candidate);
    }

    return next;
}

struct LitmusResult {
    std::size_t states_explored = 0;
    std::set<std::pair<int, int>> outcomes;
};

LitmusResult explore_store_buffering(MemoryModel model) {
    std::vector<LitmusState> worklist{LitmusState{}};
    std::set<std::string> visited;
    LitmusResult result;

    while (!worklist.empty()) {
        LitmusState state = worklist.back();
        worklist.pop_back();
        const std::string key = state_key(state);
        if (!visited.insert(key).second) {
            continue;
        }

        ++result.states_explored;
        const bool finished = state.pc0 == 2 && state.pc1 == 2 && state.buffer0.empty() &&
                              state.buffer1.empty();
        if (finished) {
            result.outcomes.insert({state.r0, state.r1});
            continue;
        }
        std::vector<LitmusState> candidates = next_states(state, model);
        worklist.insert(worklist.end(), candidates.begin(), candidates.end());
    }
    return result;
}

std::map<std::string, std::string> parse_options(int argc, char* argv[], int start_index) {
    std::map<std::string, std::string> options;
    for (int index = start_index; index < argc; ++index) {
        const std::string key = argv[index];
        if (key.rfind("--", 0) != 0) {
            throw std::invalid_argument("expected option beginning with --, got: " + key);
        }
        if (index + 1 >= argc) {
            throw std::invalid_argument("missing value for option: " + key);
        }
        options[key] = argv[++index];
    }
    return options;
}

std::string required_option(const std::map<std::string, std::string>& options,
                            const std::string& key) {
    const auto iterator = options.find(key);
    if (iterator == options.end()) {
        throw std::invalid_argument("missing required option: " + key);
    }
    return iterator->second;
}

std::uint64_t parse_unsigned(const std::string& text, const std::string& label) {
    std::size_t consumed = 0;
    std::uint64_t value = 0;
    try {
        value = std::stoull(text, &consumed, 0);
    } catch (const std::exception&) {
        throw std::invalid_argument("invalid " + label + ": " + text);
    }
    if (consumed != text.size()) {
        throw std::invalid_argument("invalid " + label + ": " + text);
    }
    return value;
}

std::string write_policy_name(WritePolicy policy) {
    return policy == WritePolicy::WriteBack ? "write-back" : "write-through";
}

void write_text(const std::string& output_path, const std::string& text) {
    if (output_path.empty() || output_path == "-") {
        std::cout << text;
        return;
    }
    std::ofstream output(output_path);
    if (!output) {
        throw std::runtime_error("cannot open output file: " + output_path);
    }
    output << text;
}

std::string cache_result_json(const CacheConfig& config, const DirectMappedCache& cache) {
    const CacheStats& stats = cache.stats();
    const double hit_rate = stats.accesses == 0
                                ? 0.0
                                : static_cast<double>(stats.hits) /
                                      static_cast<double>(stats.accesses);
    std::ostringstream json;
    json << "{\n"
         << "  \"schema_version\": 1,\n"
         << "  \"tool_version\": \"" << kVersion << "\",\n"
         << "  \"mode\": \"cache\",\n"
         << "  \"configuration\": {\n"
         << "    \"mapping\": \"direct-mapped\",\n"
         << "    \"capacity_bytes\": " << config.capacity_bytes << ",\n"
         << "    \"line_size_bytes\": " << config.line_size_bytes << ",\n"
         << "    \"line_count\": " << cache.line_count() << ",\n"
         << "    \"write_policy\": \"" << write_policy_name(config.write_policy) << "\",\n"
         << "    \"write_allocate\": true,\n"
         << "    \"fault_injection\": \""
         << (config.fault_skip_dirty_writeback ? "skip-dirty-writeback" : "none") << "\"\n"
         << "  },\n"
         << "  \"stats\": {\n"
         << "    \"accesses\": " << stats.accesses << ",\n"
         << "    \"reads\": " << stats.reads << ",\n"
         << "    \"writes\": " << stats.writes << ",\n"
         << "    \"hits\": " << stats.hits << ",\n"
         << "    \"misses\": " << stats.misses << ",\n"
         << "    \"hit_rate\": " << std::fixed << std::setprecision(6) << hit_rate << ",\n"
         << "    \"evictions\": " << stats.evictions << ",\n"
         << "    \"dirty_evictions\": " << stats.dirty_evictions << ",\n"
         << "    \"memory_reads\": " << stats.memory_reads << ",\n"
         << "    \"memory_writes\": " << stats.memory_writes << ",\n"
         << "    \"dirty_lines_at_end\": " << cache.dirty_lines_at_end() << "\n"
         << "  }\n"
         << "}\n";
    return json.str();
}

std::string litmus_result_json(MemoryModel model, const LitmusResult& result) {
    const std::string model_name =
        model == MemoryModel::SequentialConsistency ? "sc" : "tso-like";
    std::ostringstream json;
    json << "{\n"
         << "  \"schema_version\": 1,\n"
         << "  \"tool_version\": \"" << kVersion << "\",\n"
         << "  \"mode\": \"litmus\",\n"
         << "  \"litmus_test\": \"store-buffering\",\n"
         << "  \"model\": \"" << model_name << "\",\n"
         << "  \"states_explored\": " << result.states_explored << ",\n"
         << "  \"unique_outcomes\": " << result.outcomes.size() << ",\n"
         << "  \"contains_r0_0_r1_0\": "
         << (result.outcomes.count({0, 0}) != 0 ? "true" : "false") << ",\n"
         << "  \"outcomes\": [\n";
    std::size_t index = 0;
    for (const auto& outcome : result.outcomes) {
        json << "    {\"r0\": " << outcome.first << ", \"r1\": " << outcome.second << "}";
        if (++index != result.outcomes.size()) {
            json << ',';
        }
        json << '\n';
    }
    json << "  ]\n"
         << "}\n";
    return json.str();
}

void run_cache(const std::map<std::string, std::string>& options) {
    CacheConfig config;
    if (options.count("--capacity") != 0) {
        config.capacity_bytes = parse_unsigned(options.at("--capacity"), "capacity");
    }
    if (options.count("--line-size") != 0) {
        config.line_size_bytes = parse_unsigned(options.at("--line-size"), "line size");
    }
    if (options.count("--write-policy") != 0) {
        const std::string policy = options.at("--write-policy");
        if (policy == "write-back") {
            config.write_policy = WritePolicy::WriteBack;
        } else if (policy == "write-through") {
            config.write_policy = WritePolicy::WriteThrough;
        } else {
            throw std::invalid_argument("write policy must be write-back or write-through");
        }
    }
    if (options.count("--fault-inject") != 0) {
        const std::string fault = options.at("--fault-inject");
        if (fault != "skip-dirty-writeback") {
            throw std::invalid_argument("fault injection must be skip-dirty-writeback");
        }
        config.fault_skip_dirty_writeback = true;
    }

    const std::string trace_path = required_option(options, "--trace");
    const std::string output_path =
        options.count("--output") != 0 ? options.at("--output") : std::string("-");
    std::ifstream trace(trace_path);
    if (!trace) {
        throw std::runtime_error("cannot open trace file: " + trace_path);
    }

    DirectMappedCache cache(config);
    std::string line;
    std::size_t line_number = 0;
    while (std::getline(trace, line)) {
        ++line_number;
        const std::size_t comment = line.find('#');
        if (comment != std::string::npos) {
            line.erase(comment);
        }
        std::istringstream stream(line);
        std::string operation_text;
        if (!(stream >> operation_text)) {
            continue;
        }
        if (operation_text != "R" && operation_text != "W") {
            throw std::runtime_error("trace line " + std::to_string(line_number) +
                                     ": operation must be R or W");
        }
        std::string address_text;
        if (!(stream >> address_text)) {
            throw std::runtime_error("trace line " + std::to_string(line_number) +
                                     ": missing address");
        }
        const std::uint64_t address = parse_unsigned(address_text, "trace address");
        if (operation_text == "W") {
            std::string value_text;
            if (!(stream >> value_text)) {
                throw std::runtime_error("trace line " + std::to_string(line_number) +
                                         ": write is missing a value");
            }
            static_cast<void>(parse_unsigned(value_text, "write value"));
        }
        std::string extra;
        if (stream >> extra) {
            throw std::runtime_error("trace line " + std::to_string(line_number) +
                                     ": unexpected token: " + extra);
        }
        cache.access(operation_text.front(), address);
    }

    write_text(output_path, cache_result_json(config, cache));
}

void run_litmus(const std::map<std::string, std::string>& options) {
    const std::string model_text = required_option(options, "--model");
    MemoryModel model;
    if (model_text == "sc") {
        model = MemoryModel::SequentialConsistency;
    } else if (model_text == "tso" || model_text == "tso-like") {
        model = MemoryModel::TsoLike;
    } else {
        throw std::invalid_argument("model must be sc or tso");
    }
    const std::string output_path =
        options.count("--output") != 0 ? options.at("--output") : std::string("-");
    const LitmusResult result = explore_store_buffering(model);
    write_text(output_path, litmus_result_json(model, result));
}

void print_usage(const char* executable) {
    std::cout
        << "Memory Model Simulator " << kVersion << "\n\n"
        << "Usage:\n"
        << "  " << executable
        << " cache --trace FILE [--capacity BYTES] [--line-size BYTES]\n"
        << "      [--write-policy write-back|write-through]\n"
        << "      [--fault-inject skip-dirty-writeback] [--output FILE|-]\n"
        << "  " << executable << " litmus --model sc|tso [--output FILE|-]\n";
}

}  // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc < 2 || std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h") {
            print_usage(argv[0]);
            return argc < 2 ? 1 : 0;
        }
        if (std::string(argv[1]) == "--version") {
            std::cout << kVersion << '\n';
            return 0;
        }

        const std::string command = argv[1];
        const std::map<std::string, std::string> options = parse_options(argc, argv, 2);
        if (command == "cache") {
            run_cache(options);
        } else if (command == "litmus") {
            run_litmus(options);
        } else {
            throw std::invalid_argument("unknown command: " + command);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 2;
    }
}
