#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <locale>
#include <map>
#include <sstream>
#include <string>

using I = std::int64_t;
using Text = std::string;
static bool number(const Text& s, I& out) {
    auto result = std::from_chars(s.data(), s.data() + s.size(), out);
    return result.ec == std::errc{} && result.ptr == s.data() + s.size() && out >= 0;
}
static bool decimal(const Text& s) {
    if (s.empty() || s.find_first_of(" \v\f\r\n") != Text::npos) return false;
    std::istringstream in(s);
    in.imbue(std::locale::classic());
    double val{};
    return (in >> val) && in.eof() && std::isfinite(val);
}
static bool channel_name(const Text& s) {
    return !s.empty() && s.size() <= 64 &&
           s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") == Text::npos;
}
struct Stats {
    I last{}, min{}, max{};
    std::uint64_t readings{}, intervals{}, gaps{}, early{}, sequence_errors{};
    long double total{};
};
struct Audit {
    std::map<Text, Stats> channels;
    std::uint64_t malformed{}, findings{};
};
static bool audit(const char* filename, const char* label, I expected, I tolerance, Audit& result) {
    std::ifstream in(filename);
    if (!in) {
        std::cerr << "error: cannot open " << filename << '\n';
        return false;
    }
    Text line;
    std::size_t lineno{};
    while (std::getline(in, line)) {
        ++lineno;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() == '#') continue;
        const auto a = line.find('\t');
        const auto b = a == Text::npos ? Text::npos : line.find('\t', a + 1);
        I at{};
        Text name;
        if (b != Text::npos) name = line.substr(a + 1, b - a - 1);
        const auto issue = [&](const char* kind) {
            std::cout << label << " line=" << lineno << " issue=" << kind;
            ++result.findings;
        };
        if (b == Text::npos || !number(line.substr(0, a), at) ||
            !channel_name(name) || !decimal(line.substr(b + 1))) {
            issue("malformed");
            std::cout << '\n';
            ++result.malformed;
            continue;
        }
        auto& s = result.channels[name];
        if (s.readings != 0) {
            if (at <= s.last) {
                ++s.sequence_errors;
                issue(at == s.last ? "duplicate-time" : "out-of-order");
                std::cout << " channel=" << name << " time_ms=" << at << " last_ms=" << s.last << '\n';
                continue;
            }
            const I delta = at - s.last;
            if (delta > expected && delta - expected > tolerance) {
                ++s.gaps;
                issue("gap");
                std::cout << " channel=" << name << " elapsed_ms=" << delta << '\n';
            } else if (delta < expected && expected - delta > tolerance) {
                ++s.early;
                issue("early");
                std::cout << " channel=" << name << " elapsed_ms=" << delta << '\n';
            }
            s.min = s.intervals ? std::min(s.min, delta) : delta;
            s.max = std::max(s.max, delta);
            s.total += delta;
            ++s.intervals;
        }
        s.last = at;
        ++s.readings;
    }
    if (in.bad() || !in.eof()) {
        std::cerr << "error: failed while reading " << filename << '\n';
        return false;
    }
    if (result.channels.empty()) {
        std::cerr << "error: no usable readings in " << filename << '\n';
        return false;
    }
    std::cout << label << " malformed=" << result.malformed << '\n';
    for (const auto& [name, s] : result.channels) {
        std::cout << label << " channel=" << name << " accepted=" << s.readings
                  << " intervals=" << s.intervals << " gaps=" << s.gaps << " early=" << s.early
                  << " sequence_errors=" << s.sequence_errors;
        if (s.intervals) {
            std::cout << " min_ms=" << s.min << " mean_ms=" << s.total / s.intervals << " max_ms=" << s.max;
        } else {
            std::cout << " min_ms=n/a mean_ms=n/a max_ms=n/a";
        }
        std::cout << '\n';
    }
    return true;
}

int main(int argc, char** argv) {
    std::cout << std::fixed << std::setprecision(2);
    I expected{}, tolerance{};
    if ((argc != 4 && argc != 5) || !number(argc > 1 ? argv[1] : "", expected) || expected == 0
        || !number(argc > 2 ? argv[2] : "", tolerance) || tolerance >= expected) {
        std::cerr << "usage: serial-capture-inspector PERIOD_MS TOLERANCE_MS CAPTURE.tsv [BASELINE.tsv]\n";
        return 2;
    }
    Audit capture, baseline;
    if (!audit(argv[3], "capture", expected, tolerance, capture)) return 2;
    if (argc == 5) {
        if (!audit(argv[4], "baseline", expected, tolerance, baseline)) return 2;
        std::map<Text, bool> all;
        for (const auto& kv : capture.channels) all[kv.first] = true;
        for (const auto& kv : baseline.channels) all[kv.first] = true;
        for (const auto& kv : all) {
            const auto& name = kv.first;
            const auto c = capture.channels.find(name);
            const auto b = baseline.channels.find(name);
            std::cout << "compare channel=" << name;
            if (c == capture.channels.end() || b == baseline.channels.end()) {
                std::cout << " status=" << (c == capture.channels.end() ? "missing-capture" : "missing-baseline");
                ++capture.findings;
            } else if (!c->second.intervals || !b->second.intervals) {
                std::cout << " status=insufficient-intervals";
                ++capture.findings;
            } else {
                const auto& cs = c->second;
                const auto& bs = b->second;
                std::cout << " mean_delta_ms=" << cs.total / cs.intervals - bs.total / bs.intervals
                          << " capture_gaps=" << cs.gaps << " baseline_gaps=" << bs.gaps;
            }
            std::cout << '\n';
        }
    }
    return capture.findings || baseline.findings ? 1 : 0;
}
