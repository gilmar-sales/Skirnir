#include "Skirnir/DependencyInjection/ResolutionFrame.hpp"

namespace SKIRNIR_NAMESPACE::detail
{
    const ResolutionFrame*& InnermostResolutionFrame() noexcept
    {
        thread_local const ResolutionFrame* innermost = nullptr;
        return innermost;
    }
} // namespace SKIRNIR_NAMESPACE::detail
