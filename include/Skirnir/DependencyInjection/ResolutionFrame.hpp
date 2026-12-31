#pragma once

#include <string_view>

#include "Skirnir/Export.hpp"

#include "Skirnir/Common/Namespace.hpp"

namespace SKIRNIR_NAMESPACE::detail
{
    struct ResolutionFrame;

    // Exported so that every module of a shared build sees the same per-thread
    // chain.
    SKR_API const ResolutionFrame*& InnermostResolutionFrame() noexcept;

    /**
     * @brief Marks a registration as under construction on this thread.
     *
     * The frames form a stack that follows every path a factory can take back
     * into the container, including vector, optional, keyed and custom-factory
     * resolution.
     */
    struct ResolutionFrame
    {
        ResolutionFrame(const void* definition, const void* cache,
                        std::string_view name) noexcept :
            definition(definition), cache(cache), name(name),
            outer(InnermostResolutionFrame())
        {
            InnermostResolutionFrame() = this;
        }

        ~ResolutionFrame() { InnermostResolutionFrame() = outer; }

        ResolutionFrame(const ResolutionFrame&)            = delete;
        ResolutionFrame& operator=(const ResolutionFrame&) = delete;

        static bool IsUnderConstruction(const void* definition,
                                        const void* cache) noexcept
        {
            for (auto frame = InnermostResolutionFrame(); frame;
                 frame      = frame->outer)
            {
                if (frame->definition == definition && frame->cache == cache)
                    return true;
            }
            return false;
        }

        const void*            definition;
        const void*            cache;
        std::string_view       name;
        const ResolutionFrame* outer;
    };
} // namespace SKIRNIR_NAMESPACE::detail
