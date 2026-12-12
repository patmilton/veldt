#include "test.hpp"

int main(int argc, char** argv) {
    const std::string filter = argc > 1 ? argv[1] : "";
    int run = 0;
    for (const auto& t : vt::registry()) {
        if (!filter.empty() && std::string(t.name).find(filter) == std::string::npos) continue;
        const int before = vt::failures();
        t.fn();
        ++run;
        std::cout << (vt::failures() == before ? "ok   " : "FAIL ") << t.name << "\n";
    }
    std::cout << run << " tests, " << vt::failures() << " failed checks\n";
    return vt::failures() == 0 ? 0 : 1;
}
