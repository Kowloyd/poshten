// POSHTEN — Physical Modeling Piano by fiftyONE3
// PlatformStats.h : CPU vrijeme threada i zauzeće RAM-a (Linux, macOS, Windows) — samo za testove i mjerenja.
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <psapi.h>
 #pragma comment (lib, "psapi.lib")
#elif defined (__APPLE__)
 #include <ctime>
 #include <mach/mach.h>
#else
 #include <ctime>
 #include <fstream>
 #include <string>
#endif

namespace poshten::platform
{
// CPU vrijeme ovog threada u sekundama (ne računa vrijeme dok OS daje jezgro drugom procesu)
inline double threadCpuSeconds()
{
#if defined (_WIN32)
    FILETIME c, e, k, u;
    if (! GetThreadTimes (GetCurrentThread(), &c, &e, &k, &u)) return 0.0;
    auto toSec = [] (const FILETIME& f) { return (double) (((unsigned long long) f.dwHighDateTime << 32) | f.dwLowDateTime) * 1e-7; };
    return toSec (k) + toSec (u);
#else
    timespec ts {};
    clock_gettime (CLOCK_THREAD_CPUTIME_ID, &ts);
    return (double) ts.tv_sec + 1e-9 * (double) ts.tv_nsec;
#endif
}

// rezolucija threadCpuSeconds(): Windows broji CPU vrijeme threada u otkucajima tajmera (~15.6 ms)
inline double threadCpuResolutionSeconds()
{
#if defined (_WIN32)
    return 0.015625;
#else
    return 1.0e-6;
#endif
}

// trenutno zauzeće RAM-a procesa (resident set) u KB
inline long residentKb()
{
#if defined (_WIN32)
    PROCESS_MEMORY_COUNTERS pmc {};
    if (GetProcessMemoryInfo (GetCurrentProcess(), &pmc, sizeof (pmc))) return (long) (pmc.WorkingSetSize / 1024);
    return 0;
#elif defined (__APPLE__)
    mach_task_basic_info info {};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info (mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t) &info, &count) == KERN_SUCCESS) return (long) (info.resident_size / 1024);
    return 0;
#else
    std::ifstream f ("/proc/self/status");
    std::string line;
    while (std::getline (f, line)) if (line.rfind ("VmRSS:", 0) == 0) return std::atol (line.c_str() + 6);
    return 0;
#endif
}

// promjenljiva okruženja bez MSVC upozorenja o getenv
inline const char* env (const char* name)
{
#if defined (_MSC_VER)
    static thread_local char buf[256];
    size_t len = 0;
    if (getenv_s (&len, buf, sizeof (buf), name) != 0 || len == 0) return nullptr;
    return buf;
#else
    return std::getenv (name);
#endif
}
} // namespace poshten::platform
