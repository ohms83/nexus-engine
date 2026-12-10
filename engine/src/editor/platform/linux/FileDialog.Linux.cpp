#ifdef NXS_PLATFORM_LINUX

#include "nexus/editor/FileDialog.h"
#include "nexus/debug/LogDispatcher.h"

#include <filesystem>

USING_NAMESPACE_NXS;

namespace nxs
{
    namespace FileDialog
    {
        std::string ShowFileDialog(const FileDialogContext& context)
        {
            LOG_WARNING(LogFileDialog, "ShowFileDialog is not yet implemented for Linux. Returning empty path.");
            return std::string();
        }
    }
}

#endif // NXS_PLATFORM_LINUX