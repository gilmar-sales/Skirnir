#pragma once

#include <cctype>
#include <string>
#include <string_view>

#include "Skirnir/Common/Namespace.hpp"

namespace SKIRNIR_NAMESPACE
{
    /**
     * @brief Naming policy for JSON property names, mirroring
     *        System.Text.Json.JsonNamingPolicy.
     */
    enum class JsonNamingPolicy
    {
        None,
        CamelCase,
        SnakeCaseLower,
        KebabCaseLower,
    };

    inline std::string ApplyNamingPolicy(JsonNamingPolicy policy,
                                         std::string_view name)
    {
        if (policy == JsonNamingPolicy::None || name.empty())
            return std::string(name);

        if (policy == JsonNamingPolicy::CamelCase)
        {
            std::string out(name);
            out[0] = static_cast<char>(
                std::tolower(static_cast<unsigned char>(out[0])));
            return out;
        }

        // snake_case / kebab-case: insert separator before each upper-case
        // letter (except the first) and lowercase everything.
        const char sep = (policy == JsonNamingPolicy::KebabCaseLower) ? '-'
                                                                      : '_';
        std::string out;
        out.reserve(name.size() + 4);
        for (size_t i = 0; i < name.size(); ++i)
        {
            const unsigned char c = static_cast<unsigned char>(name[i]);
            if (std::isupper(c) != 0)
            {
                if (i != 0)
                    out.push_back(sep);
                out.push_back(static_cast<char>(std::tolower(c)));
            }
            else
            {
                out.push_back(name[i]);
            }
        }
        return out;
    }

    inline bool JsonKeyEquals(std::string_view stored,
                              std::string_view requested,
                              bool caseInsensitive)
    {
        if (!caseInsensitive)
            return stored == requested;
        if (stored.size() != requested.size())
            return false;
        for (size_t i = 0; i < stored.size(); ++i)
        {
            if (std::tolower(static_cast<unsigned char>(stored[i])) !=
                std::tolower(static_cast<unsigned char>(requested[i])))
                return false;
        }
        return true;
    }
} // namespace SKIRNIR_NAMESPACE
