// Precompiled header for the engine library in Editor builds with clang/GCC (engine/CMakeLists.txt, MEALKIT_ENGINE_PCH).
// Standard headers only: they are parsed again for every engine file otherwise, and they never change. Engine headers stay out
// (an edit to one would rebuild the whole engine). Release, Headless and CI builds compile without it, so a missing include still fails there.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>
