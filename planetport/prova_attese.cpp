// Le attese brevi del kernel (engine/runtime/alarm.cpp): non devono tenere occupato un core, né finire in anticipo, e
// una sveglia deve interromperle. Con "vecchia" misura l'attesa di prima, una condition_variable.
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <thread>

#include "alarm.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif
using namespace std::chrono;

static double cpu_ms() {  // di questo thread
#ifdef _WIN32
    FILETIME a, b, k, u;
    GetThreadTimes(GetCurrentThread(), &a, &b, &k, &u);
    auto n = [](FILETIME f) { return ((uint64_t)f.dwHighDateTime << 32 | f.dwLowDateTime) / 1e4; };
    return n(k) + n(u);
#else
    timespec t;
    clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t);
    return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
#endif
}
static double ms(steady_clock::duration d) { return duration<double, std::milli>(d).count(); }

static int errori;
static void controlla(bool ok, const char *che) {
    printf("%s  %s\n", ok ? "ok " : "NO ", che);
    errori += !ok;
}

int main(int argc, char **argv) {
    const bool vecchia = argc > 1 && !strcmp(argv[1], "vecchia");
    Alarm a;
    std::mutex m;
    std::condition_variable cv;
    // come timeout_thread: aspetta scadenze a 0,1 ms l'una dall'altra, per due secondi
    const auto inizio = steady_clock::now();
    const double cpu0 = cpu_ms();
    double ritardo = 0, anticipo = 0;
    int scadenze = 0;
    while (steady_clock::now() - inizio < seconds(2)) {
        const auto t = steady_clock::now() + microseconds(100);
        for (auto ora = steady_clock::now(); ora < t; ora = steady_clock::now()) {
            const uint64_t ns = (uint64_t)duration_cast<nanoseconds>(t - ora).count();
            if (vecchia) {
                std::unique_lock<std::mutex> lk(m);
                cv.wait_for(lk, nanoseconds(ns));
            } else {
                a.wait(ns);
                anticipo = std::max(anticipo, ms(t - steady_clock::now()));
            }
        }
        ritardo += ms(steady_clock::now() - t);
        scadenze++;
    }
    const double uso = (cpu_ms() - cpu0) / ms(steady_clock::now() - inizio) * 100;
    printf("%d scadenze, ritardo medio %.3f ms, anticipo massimo %.3f ms, CPU %.0f%% di un core\n", scadenze,
           ritardo / scadenze, anticipo, uso);
    controlla(uso < 35, "le attese da 0,1 ms lasciano libero il processore");
    controlla(ritardo / scadenze < 1.5, "il ritardo medio resta sotto 1,5 ms");
    if (!vecchia) {
        auto t = steady_clock::now();
        std::thread s([&] {
            std::this_thread::sleep_for(milliseconds(50));
            a.ring();
        });
        a.wait(5000000000ull);
        const double d = ms(steady_clock::now() - t);
        s.join();
        controlla(d >= 45 && d < 2000, "una sveglia interrompe l'attesa");
        a.ring();
        t = steady_clock::now();
        a.wait(Alarm::kNever);
        controlla(ms(steady_clock::now() - t) < 1000, "una sveglia data prima dell'attesa non va persa");
        t = steady_clock::now();
        a.wait(20000000);
        controlla(ms(steady_clock::now() - t) >= 19, "la sveglia vale una volta sola");
    }
    return errori != 0;
}
