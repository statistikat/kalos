#include <kalos/x11_filters.hpp>
#include <cstddef>
#include <iostream>

int main() {
    // BEGIN trend
    const kalos::MaskedSeries y{{0, 0, 0, 0, 8, 0, 0, 0, 0},
                                {0, 0, 0, 0, 0, 0, 0, 0, 0}};
    const auto t = kalos::x11_symmetric_filter(
        y, kalos::X11FilterKind::trend, 4, 0);
    for (std::size_t i = 0; i < t.values.size(); ++i) {
        if (i) std::cout << ' ';
        if (t.missing[i]) std::cout << "NA";
        else std::cout << t.values[i];
    }
    std::cout << '\n';
    // END trend

    // Averaging adjacent four-quarter means gives (1,2,2,2,1)/8.
    // The impulse has height eight, so the five outputs are integers.
    const kalos::MaskedSeries expected{{0, 0, 1, 2, 2, 2, 1, 0, 0},
                                       {1, 1, 0, 0, 0, 0, 0, 1, 1}};
    if (t.missing != expected.missing || t.values != expected.values) {
        std::cerr << "Unexpected quarterly trend or endpoint mask\n";
        return 1;
    }
}
