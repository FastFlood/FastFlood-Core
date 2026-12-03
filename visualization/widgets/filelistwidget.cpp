#include "filelistwidget.h"

#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include <nanogui/popup.h>
#include <nanogui/window.h>
#include <nanogui/label.h>
#include <nanogui/textbox.h>
#include <nanogui/button.h>
#include <nanogui/messagedialog.h> // Assumes MessageDialog is available
#include "../../util/platform/executablepath.h"

namespace nanogui {

FileListWidget::FileListWidget(Widget *parent, const std::string &rootFolder, int n_show)
    : ListWidget(parent, n_show),
      m_rootFolder(rootFolder),
      m_filter(""),
      m_showIcon(true),
      m_iconFontSizeRatio(1.0f)
{
    // Set header names and default column widths.
    setHeaderNames({ "Name", "Size", "Modified" });
    m_columnWidths = { 300, 100, 150 };

    // Default sort: by file name.
    setSortFunction([this](int a, int b) -> bool {
        if(a < 0 || b < 0 || a >= (int)m_files.size() || b >= (int)m_files.size())
            return false;
        return m_files[a].name < m_files[b].name;
    });

    // Initially update the file list.
    updateFileList();

    // Register a folder watch so that updates occur (e.g., roughly every second).
    m_watchID = RegisterFolderWatch(m_rootFolder, [this]() {
        this->updateFileList();
    });

    // Set the double-click callback to trigger the open action.
    setCallbackDoubleClicked([this](int index) {
        if(index >= 0 && index < (int)m_files.size()) {
            std::string fullPath = m_rootFolder;
            if (!fullPath.empty() && fullPath.back() != '/' && fullPath.back() != '\\')
                fullPath += "/";
            fullPath += m_files[index].name;
            if(m_callbackOpen)
            {
                m_callbackOpen(fullPath);
            }
        }
    });
}

FileListWidget::~FileListWidget() {
    if (m_watchID != 0)
        RemoveFolderWatch(m_watchID);
}

void FileListWidget::setRootFolder(std::string folder) {
    if (!std::filesystem::is_directory(folder))
        folder = GetHomeDirectory();
    m_rootFolder = folder;
    updateFileList();
    if (m_watchID != 0)
        RemoveFolderWatch(m_watchID);
    m_watchID = RegisterFolderWatch(m_rootFolder, [this]() { this->updateFileList(); });
}

void FileListWidget::setOpenCallback(const std::function<void(const std::string &filePath)> &callback) {
    m_callbackOpen = callback;
}

void FileListWidget::setRenameCallback(const std::function<void(const std::string &oldPath, const std::string &newPath)> &callback) {
    m_callbackRename = callback;
}

void FileListWidget::setFilter(const std::string &filter) {
    m_filter = filter;
    updateFileList();
}

void FileListWidget::setShowIcon(bool show) {
    m_showIcon = show;
    updateVisibleWidgets();
}

void FileListWidget::setIconFontSizeRatio(float ratio) {
    m_iconFontSizeRatio = ratio;
    updateVisibleWidgets();
}

void FileListWidget::AddExtensionIconMapping(std::vector<std::string> exts, int code) {
    for (const auto &ext : exts) {
        std::string lower = ext;
        std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
        m_extensionIconMapping[lower] = code;
    }
}

void FileListWidget::setExtensionIconMapping(const std::unordered_map<std::string, int>& mapping) {
    m_extensionIconMapping = mapping;
    updateVisibleWidgets();
}

void FileListWidget::updateFileList() {
    if (m_filter.empty()) {
        m_files = GetAllFilesInDir(m_rootFolder);
    } else {
        m_files = GetAllFilesInDirMatching(m_rootFolder, m_filter);
    }
    // Removed manual sorting so that ListWidget's sort function can work.
    // Update the base ListWidget data.
    m_simpleData.clear();
    for (const auto &f : m_files)
        m_simpleData.push_back(f.name);
    m_count = m_files.size();
    updateVisibleWidgets();
}

void FileListWidget::drawItem(NVGcontext *ctx, const Geometry &geom, const Vector2i &absContentPos,
                                int visualIndex, int dataIndex, int row, int yOffset) {
    if (dataIndex < 0 || dataIndex >= (int)m_files.size()) return;
    const FileInfo &file = m_files[dataIndex];

    // Compute the Y position of the row.
    int itemY = absContentPos.y() + row * itemHeight() - yOffset;
    bool selected = (std::find(m_selected.begin(), m_selected.end(), dataIndex) != m_selected.end());
    NVGcolor bgColor = selected ? nvgRGBA(0,120,215,255) :
                         ((visualIndex % 2) == 0 ? nvgRGBA(140,140,140,255) : nvgRGBA(160,160,160,255));

    // Draw row background.
    nvgBeginPath(ctx);
    nvgRect(ctx, absContentPos.x(), itemY, geom.contentSize.x(), itemHeight());
    nvgFillColor(ctx, bgColor);
    nvgFill(ctx);

    // Draw separator line.
    nvgBeginPath(ctx);
    nvgMoveTo(ctx, absContentPos.x(), itemY + itemHeight() - 0.5f);
    nvgLineTo(ctx, absContentPos.x() + geom.contentSize.x(), itemY + itemHeight() - 0.5f);
    nvgStrokeColor(ctx, nvgRGBA(180,180,180,255));
    nvgStroke(ctx);

    // Determine the offset for text (if an icon is drawn).
    int iconOffset = 0;
    if (m_showIcon) {
        int icon = ENTYPO_ICON_DOCUMENT; // Default file icon.
        size_t pos = file.name.find_last_of('.');
        if (pos != std::string::npos) {
            std::string ext = file.name.substr(pos);
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (m_extensionIconMapping.find(ext) != m_extensionIconMapping.end())
                icon = m_extensionIconMapping[ext];
        }
        nvgSave(ctx);
        nvgFontFace(ctx, "icons");
        float iconSize = 14.0f * m_iconFontSizeRatio;
        nvgFontSize(ctx, iconSize);
        nvgFillColor(ctx, nvgRGBA(255,255,255,255));
        auto icond = utf8(icon);
        nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        int iconX = absContentPos.x() + 5;
        nvgText(ctx, iconX, itemY + itemHeight()/2, icond.data(), nullptr);
        nvgRestore(ctx);
        iconOffset = static_cast<int>(iconSize + 10);
    }

    // Draw file information in three columns with clipping.
    nvgFontFace(ctx, "sans");
    nvgFontSize(ctx, 14.0f);
    nvgFillColor(ctx, nvgRGBA(255,255,255,255));

    int textPadding = 5;
    int x = absContentPos.x() + iconOffset;
    int maxx = x + this->mSize.x();

    int col1 = m_columnWidths.size() > 0 ? m_columnWidths[0] : 200;
    int col2 = m_columnWidths.size() > 1 ? m_columnWidths[1] : 100;
    int col3 = m_columnWidths.size() > 2 ? m_columnWidths[2] : 150;

    // Draw file name (left-aligned) in column 1.
    nvgSave(ctx);
    nvgScissor(ctx, x, std::max(absContentPos.y(),itemY), std::max(0,std::min(maxx-x,col1)), itemHeight());
    nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
    nvgText(ctx, x + textPadding, itemY + itemHeight()/2, file.name.c_str(), nullptr);
    nvgRestore(ctx);
    x += col1;

    // Draw file size (right-aligned) in column 2.
    nvgSave(ctx);
    nvgScissor(ctx, x, std::max(absContentPos.y(),itemY), std::max(0,std::min(maxx-x,col2)), itemHeight());
    nvgTextAlign(ctx, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
    nvgText(ctx, x + col2 - textPadding, itemY + itemHeight()/2, formatFileSize(file.size).c_str(), nullptr);
    nvgRestore(ctx);
    x += col2;

    // Draw last modified date (right-aligned) in column 3.
    nvgSave(ctx);
    nvgScissor(ctx, x, std::max(absContentPos.y(),itemY), std::max(0,std::min(maxx-x,col3)), itemHeight());
    nvgTextAlign(ctx, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
    nvgText(ctx, x + col3 - textPadding, itemY + itemHeight()/2, formatTime(file.lastModified).c_str(), nullptr);
    nvgRestore(ctx);
}

bool FileListWidget::mouseButtonEvent(const Vector2i &p, int button, bool down, int modifiers) {
    // On right-click, show our custom context menu.
    if (button == GLFW_MOUSE_BUTTON_RIGHT && down) {
        showContextMenu(p);
        return true;
    }
    return ListWidget::mouseButtonEvent(p, button, down, modifiers);
}

bool FileListWidget::keyboardEvent(int key, int scancode, int action, int modifiers) {
    // When the delete key is pressed, trigger remove action.
    if (action == GLFW_PRESS && key == GLFW_KEY_DELETE) {
        showRemoveConfirmation();
        return true;
    }
    return ListWidget::keyboardEvent(key, scancode, action, modifiers);
}

void FileListWidget::showContextMenu(const Vector2i &p) {
    screen()->openContextMenu({"Open","Rename","Remove"}, p, [&,this](std::string x) {
        if(x == "Open") {
            // Open the first selected file (if multiple selected, only the first is used).
            if (!m_selected.empty()) {
                int index = m_selected[0];
                if (index >= 0 && index < (int)m_files.size()) {
                    std::string fullPath = m_rootFolder;
                    if (!fullPath.empty() && fullPath.back() != '/' && fullPath.back() != '\\')
                        fullPath += "/";
                    fullPath += m_files[index].name;
                    if (m_callbackOpen)
                        m_callbackOpen(fullPath);
                }
            }
        } else if(x == "Rename") {
            if (m_selected.size() == 1) {
                showRenameDialog(m_selected[0]);
            }
        } else if(x == "Remove") {
            showRemoveConfirmation();
        }
    });
}

void FileListWidget::showRenameDialog(int dataIndex) {
    if (dataIndex < 0 || dataIndex >= (int)m_files.size()) return;
    std::string oldName = m_files[dataIndex].name;

    // Create a popup for renaming.
    Popup *popup = new Popup(screen(), window());
    popup->setLayout(new GroupLayout());
    new Label(popup, "New name:");
    TextBox *textBox = new TextBox(popup);
    textBox->setEditable(true);
    textBox->setValue(oldName);

    // Button container.
    Widget *buttonContainer = new Widget(popup);
    buttonContainer->setLayout(new BoxLayout(Orientation::Horizontal, Alignment::Middle, 0, 5));
    Button *btnOK = new Button(buttonContainer, "OK");
    Button *btnCancel = new Button(buttonContainer, "Cancel");

    btnOK->setCallback([this, popup, textBox, oldName, dataIndex]() {
        std::string newName = textBox->value();
        if (!newName.empty() && newName != oldName) {
            std::string oldPath = m_rootFolder;
            if (!oldPath.empty() && oldPath.back() != '/' && oldPath.back() != '\\')
                oldPath += "/";
            oldPath += oldName;
            std::string newPath = m_rootFolder;
            if (!newPath.empty() && newPath.back() != '/' && newPath.back() != '\\')
                newPath += "/";
            newPath += newName;
            // Attempt to rename the file.
            std::error_code ec;
            std::filesystem::rename(oldPath, newPath, ec);
            if (!ec) {
                if (m_callbackRename)
                    m_callbackRename(oldPath, newPath);
                updateFileList();
            } else {
                new MessageDialog(this, MessageDialog::Type::Warning, "Rename Failed", ec.message());
            }
        }
        popup->dispose();
    });
    btnCancel->setCallback([popup]() { popup->dispose(); });
    popup->requestFocus();
}

void FileListWidget::showRemoveConfirmation() {
    // Create a confirmation dialog.
    MessageDialog *dialog = new MessageDialog(this, MessageDialog::Type::Warning,
        "Confirm Removal", "Are you sure you want to remove the selected file(s)?");
    dialog->setCallback([this](int result) {
        // result==1 means OK.
        if (result == 1)
            doRemoveFiles();
    });
    dialog->requestFocus();
}

void FileListWidget::doRemoveFiles() {
    // Remove selected files.
    // To avoid index issues, sort the selected indices in descending order.
    std::vector<size_t> indices = m_selected;
    std::sort(indices.begin(), indices.end(), std::greater<int>());
    for (int index : indices) {
        if (index >= 0 && index < (int)m_files.size()) {
            std::string filePath = m_rootFolder;
            if (!filePath.empty() && filePath.back() != '/' && filePath.back() != '\\')
                filePath += "/";
            filePath += m_files[index].name;
            std::error_code ec;
            std::filesystem::remove(filePath, ec);
            // Optionally handle errors.
        }
    }
    updateFileList();
}

//-------------------------------------------------------------------------
// Helper functions for formatting file size and time.
//-------------------------------------------------------------------------
std::string FileListWidget::formatFileSize(uintmax_t size) {
    std::ostringstream oss;
    if (size < 1024)
        oss << size << " B";
    else if (size < 1024 * 1024)
        oss << std::fixed << std::setprecision(1) << (size / 1024.0) << " KB";
    else if (size < 1024 * 1024 * 1024)
        oss << std::fixed << std::setprecision(1) << (size / (1024.0 * 1024.0)) << " MB";
    else
        oss << std::fixed << std::setprecision(1) << (size / (1024.0 * 1024.0 * 1024.0)) << " GB";
    return oss.str();
}

std::string FileListWidget::formatTime(const std::chrono::system_clock::time_point &tp) {
    std::time_t t = std::chrono::system_clock::to_time_t(tp);
    char buffer[64];
    std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M", std::localtime(&t));
    return std::string(buffer);
}

std::string FileListWidget::formatTime(const std::filesystem::file_time_type &tp) {
    auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        tp - std::filesystem::file_time_type::clock::now() + std::chrono::system_clock::now());
    return formatTime(sctp);
}

} // namespace nanogui
#endif
