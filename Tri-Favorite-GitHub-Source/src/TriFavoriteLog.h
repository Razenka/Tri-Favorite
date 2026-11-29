#pragma once

#include <SKSE/SKSE.h>

#include <utility>
#include <string>
#include <string_view>
#include <sstream>
#include <iomanip>
#include <cstdint>

namespace TriFavorite::Log
{
    // Tri-Favorite uses the existing SKSE logger so all plugin diagnostics
    // are written into the standard SKSE log instead of a separate file.

    template <class T>
    inline std::string ToString(T&& value)
    {
        std::ostringstream stream;
        stream << std::forward<T>(value);
        return stream.str();
    }

    template <class T>
    inline std::string ToHex(T value)
    {
        std::ostringstream stream;
        stream << "0x" << std::uppercase << std::hex << std::setw(8)
              << std::setfill('0') << static_cast<std::uint64_t>(value);
        return stream.str();
    }

    inline void AppendFormat(std::string& output, std::string_view format)
    {
        output.append(format);
    }

    template <class T, class... Args>
    inline void AppendFormat(std::string& output, std::string_view format, T&& value, Args&&... args)
    {
        const auto placeholder = format.find("{}");
        if (placeholder == std::string_view::npos) {
            output.append(format);
            output.append(" ");
            output.append(ToString(std::forward<T>(value)));
            if constexpr (sizeof...(args) > 0) {
                (output.append(" ").append(ToString(std::forward<Args>(args))), ...);
            }
            return;
        }

        output.append(format.substr(0, placeholder));
        output.append(ToString(std::forward<T>(value)));
        AppendFormat(output, format.substr(placeholder + 2), std::forward<Args>(args)...);
    }

    template <class... Args>
    inline std::string MakeMessage(std::string_view format, Args&&... args)
    {
        std::string result;
        result.reserve(format.size() + sizeof...(Args) * 16);
        AppendFormat(result, format, std::forward<Args>(args)...);
        return result;
    }

    template <class... Args>
    inline void info(std::string_view format, Args&&... args)
    {
        SKSE::log::info("[Tri-Favorite] {}", MakeMessage(format, std::forward<Args>(args)...));
    }

    template <class... Args>
    inline void warn(std::string_view format, Args&&... args)
    {
        SKSE::log::warn("[Tri-Favorite] {}", MakeMessage(format, std::forward<Args>(args)...));
    }

    template <class... Args>
    inline void error(std::string_view format, Args&&... args)
    {
        SKSE::log::error("[Tri-Favorite] {}", MakeMessage(format, std::forward<Args>(args)...));
    }

    template <class... Args>
    inline void debug(std::string_view format, Args&&... args)
    {
        SKSE::log::debug("[Tri-Favorite] {}", MakeMessage(format, std::forward<Args>(args)...));
    }
}
