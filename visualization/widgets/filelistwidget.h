#ifndef FILELISTWIDGET_H
#define FILELISTWIDGET_H

#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include <nanogui/nanogui.h>
#include <nanogui/entypo.h>            // For ENTYPO_ICON_DOCUMENT, etc.
#include "../../util/platform/fileutils.h" // Must provide GetAllFilesInDir(...) and GetAllFilesInDirMatching(...)
#include <vector>
#include <string>
#include <functional>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <ctime>
#include "listwidget.h"
#include <iomanip>
#include <unordered_map>
#include <cctype>
#include <filesystem>

namespace nanogui {

/**
 * @brief A ListWidget subclass that displays files from a specified folder.
 *
 * This widget shows three columns (Name, Size, Modified) for each regular file
 * found in the given root folder. It supports sorting by file name, auto–updates
 * when the folder’s contents change, filtering via a wildcard string, and a
 * context menu with options for Open, Rename, and Remove.
 */
class FileListWidget : public ListWidget {
public:
    /**
     * @brief Constructs a FileListWidget.
     *
     * @param parent The parent widget.
     * @param rootFolder The folder whose files will be shown.
     * @param n_show Number of items to show.
     */
    FileListWidget(Widget *parent, const std::string &rootFolder, int n_show = 10);
    ~FileListWidget();

    /// Set the root folder to be displayed.
    void setRootFolder(std::string folder);

    // NEW: Set the callback invoked when a file is to be opened (e.g. on double-click).
    void setOpenCallback(const std::function<void(const std::string &filePath)> &callback);

    // NEW: Set the callback invoked when a file is renamed.
    void setRenameCallback(const std::function<void(const std::string &oldPath, const std::string &newPath)> &callback);

    /// Set a filter string (wildcard pattern) to restrict the displayed files.
    void setFilter(const std::string &filter);

    /// Set whether to show an icon before each file (default is true).
    void setShowIcon(bool show);

    /// Set the icon font size ratio (default 1.0 means the local font size is used).
    void setIconFontSizeRatio(float ratio);

    /**
     * @brief Set extension–to–icon mapping.
     *
     * The mapping should be provided as an unordered_map where the key is a file
     * extension (for example, ".cpp" or ".txt" in lowercase) and the value is an icon
     * number (e.g. ENTYPO_ICON_CODE or any other icon macro).
     */
    void AddExtensionIconMapping(std::vector<std::string> exts, int code);
    void setExtensionIconMapping(const std::unordered_map<std::string, int>& mapping);

    /// Update the file list (scan the folder, apply filter, sort, and refresh the display).
    void updateFileList();

    //------------------------------------------------------------------------
    // Overridden drawing function to show three columns and an optional icon.
    //------------------------------------------------------------------------
    void drawItem(NVGcontext *ctx, const Geometry &geom, const Vector2i &absContentPos,
                            int visualIndex, int dataIndex, int row, int yOffset) override;

    //------------------------------------------------------------------------
    // Overridden mouse button handler for context menu and double–click open.
    //------------------------------------------------------------------------
    bool mouseButtonEvent(const Vector2i &p, int button, bool down, int modifiers) override;

    // NEW: Overridden keyboard event to handle the delete key (for remove action).
    bool keyboardEvent(int key, int scancode, int action, int modifiers) override;

protected:
    // NEW: Helper functions for context menu actions.
    void showContextMenu(const Vector2i &p);
    void showRenameDialog(int dataIndex);
    void showRemoveConfirmation();
    void doRemoveFiles();

    // Helper functions for formatting.
    static std::string formatFileSize(uintmax_t size);
    static std::string formatTime(const std::chrono::system_clock::time_point &tp);
    static std::string formatTime(const std::filesystem::file_time_type &tp);

protected:
    std::string m_rootFolder;             ///< The folder whose files are shown.
    std::vector<FileInfo> m_files;          ///< The current file list.
    FileWatchID m_watchID = 0;              ///< ID returned by RegisterFolderWatch().

    // Additional members for filtering and icons:
    std::string m_filter;                   ///< Wildcard filter string.
    bool m_showIcon;                        ///< Whether to draw an icon before each file.
    float m_iconFontSizeRatio;              ///< Icon font size ratio.
    std::unordered_map<std::string, int> m_extensionIconMapping; ///< Mapping: extension -> icon code.

    // NEW: Callbacks for open and rename.
    std::function<void(const std::string &filePath)> m_callbackOpen;
    std::function<void(const std::string &oldPath, const std::string &newPath)> m_callbackRename;
};

} // namespace nanogui

#endif
#endif // FILELISTWIDGET_H
