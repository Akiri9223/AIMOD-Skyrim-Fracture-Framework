#pragma once

// 统一的预编译头：所有源文件都通过 CMake 的 PCH 引入。
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>
#include <REL/Relocation.h>

#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/msvc_sink.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace logger = SKSE::log;

// CommonLibSSE-NG 生成的插件声明文件用 "..."sv / "..."s，需要这两个命名空间。
using namespace std::literals;
using namespace std::string_literals;
