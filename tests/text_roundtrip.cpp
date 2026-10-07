// Every parameter's display text must read back to a value that displays the same text (hosts and
// clap-validator round-trip it), across the whole range.
#include <cmath>
#include <cstdio>

#include "params.hpp"

int main() {
    int bad = 0;
    for (auto& d : wt::paramDefs()) {
        for (int i = 0; i <= 1000; ++i) {
            double v = d.min + (d.max - d.min) * i / 1000.0;
            if (d.kind != wt::Kind::Float) v = std::round(v);
            std::string text = wt::valueText(d, v);
            double back;
            if (!wt::textToValue(d, text, back)) {
                if (bad++ < 10) std::printf("%s: '%s' doesn't parse\n", d.key, text.c_str());
                continue;
            }
            std::string again = wt::valueText(d, back);
            if (again != text && bad++ < 10) std::printf("%s: '%s' reads back as '%s'\n", d.key, text.c_str(), again.c_str());
        }
    }
    std::printf("%d inconsistencies across %zu parameters\n", bad, wt::paramCount());
    return bad ? 1 : 0;
}
