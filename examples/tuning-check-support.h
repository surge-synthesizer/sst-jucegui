/*
 * sst-jucegui - an open source library of juce widgets
 * built by Surge Synth Team.
 *
 * Copyright 2023-2026, various authors, as described in the GitHub
 * transaction log.
 *
 * sst-jucegui is released under the MIT license, as described
 * by "LICENSE.md" in this repository. This means you may use this
 * in commercial software if you are a JUCE Licensee. If you use JUCE
 * in the open source / GPL3 context, your combined work must be
 * released under GPL3.
 *
 * All source in sst-jucegui available at
 * https://github.com/surge-synthesizer/sst-jucegui
 */

#ifndef SST_JUCEGUI_EXAMPLES_TUNING_CHECK_SUPPORT_H
#define SST_JUCEGUI_EXAMPLES_TUNING_CHECK_SUPPORT_H

#include <iostream>

// assert() is stripped under NDEBUG, and CI builds one config as Release; fail loudly always
namespace tuning_check
{
inline int failureCount{0};

inline void check(bool condition, const char *message, const char *file, int line)
{
    if (condition)
        return;
    ++failureCount;
    std::cerr << "CHECK FAILED (" << file << ":" << line << "): " << message << std::endl;
}
} // namespace tuning_check

#define CHECK(condition, message) tuning_check::check((condition), (message), __FILE__, __LINE__)

#endif // SST_JUCEGUI_EXAMPLES_TUNING_CHECK_SUPPORT_H
