// Controlled benchmark: one fresh world, learning on or off, summarised in
// thirds so trends show (rising = emerging, flat or falling = accidental).
// usage: veldt_bench DAYS SEED on|off [shelter 1|0]
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "veldt/world.hpp"
using namespace veldt;
int main(int argc, char** argv) {
    const int days = std::atoi(argv[1]);
    Config c; c.seed = std::strtoull(argv[2], nullptr, 10);
    c.learning = std::string(argv[3]) == "on";
    if (argc > 4) c.shelter = std::atoi(argv[4]) != 0;
    World w(c);
    const int tpd = static_cast<int>(c.ticks_per_day());
    for (int d = 0; d < days; ++d) w.run_ticks(tpd);
    const auto& st = w.stats();
    const size_t n = st.size();
    std::printf("seed %s learning %s shelter %d | pop_end %zu births %llu reseeds %llu\n", argv[2], argv[3], c.shelter ? 1 : 0,
                w.creatures().size(), (unsigned long long)w.total_births(), (unsigned long long)w.total_reseeds());
    std::printf("  third   pop  cdays  cracked smashed knocked throws drops /100cd | cold_d thirst_d felt  shelter base ratio(coldsamples) | trees died sprout nutHard learned plast\n");
    for (int t = 0; t < 3; ++t) {
        const size_t a = n * t / 3, b = n * (t + 1) / 3;
        double pop = 0, cd = 0, nc = 0, ns = 0, fk = 0, th = 0, dr = 0, cold = 0, thirst = 0, felt = 0, sh = 0, base = 0, le = 0, pl = 0;
        int shn = 0;
        for (size_t i = a; i < b; ++i) {
            const auto& s = st[i];
            pop += s.population; nc += s.nuts_cracked; ns += s.nuts_smashed; fk += s.fruit_knocked; th += s.throws; dr += s.drops;
            cold += s.cold_deaths; thirst += s.thirst_deaths; felt += s.mean_felt_temp; le += s.mean_learned; pl += s.mean_plasticity;
            if (s.cold_creatures >= 3) { sh += s.shelter; base += s.shelter_baseline; ++shn; }
        }
        const double k = static_cast<double>(b - a);
        cd = pop / k * (days / 3.0);  // creature-days
        long died = 0, sp = 0; for (size_t i = a; i < b; ++i) { died += st[i].trees_died; sp += st[i].sprouted; }
        std::printf("  %d     %5.1f %6.0f  %6.0f %6.0f %6.0f %6.0f %6.0f %5.2f/%4.2f/%4.2f | %5.0f %6.0f %6.2f  %5.3f %5.3f %5.2f(%d) | %3d %4ld %4ld %5.2f %5.2f %5.2f\n",
                    t + 1, pop / k, cd, nc, ns, fk, th, dr, 100 * (nc + ns) / cd, 100 * fk / cd, 100 * dr / cd, cold, thirst, felt / k,
                    shn ? sh / shn : 0, shn ? base / shn : 0, shn && base > 0 ? sh / base : 0, shn, st[b - 1].trees, died, sp,
                    st[b - 1].mean_nut_hardness, le / k, pl / k);
    }
}
