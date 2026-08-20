#include <cstdint>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

enum class WritePolicy {
    WriteBack,
    WriteThrough,
};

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

class DirectMappedCache {
  public:
    DirectMappedCache(std::uint64_t capacity, std::uint64_t line_size, WritePolicy policy)
        : line_size_(line_size), policy_(policy) {
        if (capacity == 0 || line_size == 0 || capacity % line_size != 0) {
            throw std::invalid_argument(
                "capacity and line size must be positive, and capacity must be a multiple of line size");
        }
        lines_.resize(static_cast<std::size_t>(capacity / line_size));
    }

    void access(char operation, std::uint64_t address) {
        if (operation != 'R' && operation != 'W') {
            throw std::invalid_argument("operation must be R or W");
        }

        ++stats_.accesses;
        operation == 'R' ? ++stats_.reads : ++stats_.writes;

        const std::uint64_t block = address / line_size_;
        const std::uint64_t index = block % lines_.size();
        const std::uint64_t tag = block / lines_.size();
        CacheLine& line = lines_.at(static_cast<std::size_t>(index));

        if (line.valid && line.tag == tag) {
            ++stats_.hits;
        } else {
            ++stats_.misses;
            ++stats_.memory_reads;

            if (line.valid) {
                ++stats_.evictions;
                if (policy_ == WritePolicy::WriteBack && line.dirty) {
                    ++stats_.dirty_evictions;
                    ++stats_.memory_writes;
                }
            }

            line.valid = true;
            line.dirty = false;
            line.tag = tag;
        }

        if (operation == 'W') {
            if (policy_ == WritePolicy::WriteBack) {
                line.dirty = true;
            } else {
                ++stats_.memory_writes;
            }
        }
    }

    const CacheStats& stats() const {
        return stats_;
    }

  private:
    std::uint64_t line_size_;
    WritePolicy policy_;
    std::vector<CacheLine> lines_;
    CacheStats stats_;
};

std::uint64_t parse_number(const std::string& text) {
    std::size_t parsed = 0;
    const std::uint64_t value = std::stoull(text, &parsed, 0);
    if (parsed != text.size()) {
        throw std::invalid_argument("invalid number: " + text);
    }
    return value;
}

WritePolicy parse_policy(const std::string& text) {
    if (text == "write-back") {
        return WritePolicy::WriteBack;
    }
    if (text == "write-through") {
        return WritePolicy::WriteThrough;
    }
    throw std::invalid_argument("write policy must be write-back or write-through");
}

void run_trace(const std::string& trace_path, DirectMappedCache& cache) {
    std::ifstream input(trace_path);
    if (!input) {
        throw std::runtime_error("cannot open trace file: " + trace_path);
    }

    std::string line;
    std::size_t line_number = 0;
    while (std::getline(input, line)) {
        ++line_number;
        const std::size_t first = line.find_first_not_of(" \t\r\n");
        if (first == std::string::npos || line[first] == '#') {
            continue;
        }

        std::istringstream row(line);
        char operation = '\0';
        std::string address_text;
        std::string extra;
        if (!(row >> operation >> address_text) || (row >> extra)) {
            throw std::runtime_error("invalid trace format at line " +
                                     std::to_string(line_number));
        }

        try {
            cache.access(operation, parse_number(address_text));
        } catch (const std::exception& error) {
            throw std::runtime_error("line " + std::to_string(line_number) + ": " +
                                     error.what());
        }
    }
}

void print_stats(const CacheStats& stats, const std::string& policy) {
    std::cout << "policy=" << policy << '\n'
              << "accesses=" << stats.accesses << '\n'
              << "reads=" << stats.reads << '\n'
              << "writes=" << stats.writes << '\n'
              << "hits=" << stats.hits << '\n'
              << "misses=" << stats.misses << '\n'
              << "evictions=" << stats.evictions << '\n'
              << "dirty_evictions=" << stats.dirty_evictions << '\n'
              << "memory_reads=" << stats.memory_reads << '\n'
              << "memory_writes=" << stats.memory_writes << '\n';
}

void print_usage(const char* program) {
    std::cerr << "Usage: " << program
              << " TRACE [--capacity BYTES] [--line-size BYTES] "
                 "[--write-policy write-back|write-through]\n";
}

}  // namespace

int main(int argc, char* argv[]) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    const std::string trace_path = argv[1];
    std::uint64_t capacity = 64;
    std::uint64_t line_size = 16;
    std::string policy_text = "write-back";

    try {
        for (int index = 2; index < argc; ++index) {
            const std::string argument = argv[index];
            if (argument == "--capacity" && index + 1 < argc) {
                capacity = parse_number(argv[++index]);
            } else if (argument == "--line-size" && index + 1 < argc) {
                line_size = parse_number(argv[++index]);
            } else if (argument == "--write-policy" && index + 1 < argc) {
                policy_text = argv[++index];
            } else {
                throw std::invalid_argument("unknown or incomplete option: " + argument);
            }
        }

        DirectMappedCache cache(capacity, line_size, parse_policy(policy_text));
        run_trace(trace_path, cache);
        print_stats(cache.stats(), policy_text);
    } catch (const std::exception& error) {
        std::cerr << "error: " << error.what() << '\n';
        return 2;
    }

    return 0;
}
