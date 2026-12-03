#ifndef FHFILEBROWSER_H
#define FHFILEBROWSER_H

#include "imgui.h"
#include "imgui_internal.h"
#include "../ui/fhui.h"
#include "../../util/platform/generalsettingsmanager.h"
#include <cfloat>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

class FHFileBrowser
{
public:
    enum class Mode
    {
        Browse = 0,
        OpenFile,
        OpenFolder,
        SaveFile
    };

    struct Entry
    {
        std::string name;
        std::string full_path;
        bool is_dir = false;
        uintmax_t size = 0;
    };

    Mode mode = Mode::Browse;
    std::string title = "Files";
    std::string current_dir;
    std::string selected_path;
    std::string working_dir_hint;
    std::vector<std::pair<std::string, std::string>> filters; // { ".tif;.tiff", "GeoTIFF" }
    int filter_index = 0;

    std::function<void(const std::string &)> on_confirm;
    std::function<void(const std::string &)> on_set_working_dir;
    std::function<void(const std::string &)> on_reveal;
    std::function<void(const std::string &)> on_inspect;      // the structure explorer of a data file (NetCDF, HDF5, ...)

    bool open_modal = false;

    // a file whose inside the structure explorer can show (data files of GDAL: rasters, multidimensional, vectors)
    static bool IsDataFile(const std::string & low)
    {
        static const char * ext[] = {".nc",".nc4",".cdf",".h5",".hdf",".hdf5",".he5",".he4",".grib",".grb",".grb2",".grib2",".zarr",".tif",".tiff",".vrt",".img",".jp2",".gpkg",".shp",".geojson",".json",".kml",".gml",".fgb",".asc",".map",".sdat"};
        for(const char * x : ext)
        {
            size_t n = std::strlen(x);
            if(low.size() >= n && low.compare(low.size() - n,n,x) == 0) return true;
        }
        return false;
    }

private:
    char m_PathBuf[1024] = {0};
    char m_SearchBuf[128] = {0};
    char m_SaveNameBuf[256] = {0};
    std::vector<Entry> m_Entries;
    bool m_Dirty = true;
    std::string m_Error;

    static std::string ToLower(std::string s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        return s;
    }

    static std::string NormalizeSlash(std::string p)
    {
        std::replace(p.begin(), p.end(), '\\', '/');
        return p;
    }

    static std::string FormatSize(uintmax_t sz)
    {
        if(sz < 1024) return std::to_string(sz) + " B";
        if(sz < 1024ULL * 1024ULL) return std::to_string(sz / 1024ULL) + " KB";
        if(sz < 1024ULL * 1024ULL * 1024ULL) return std::to_string(sz / (1024ULL * 1024ULL)) + " MB";
        char buf[32];
        snprintf(buf, sizeof(buf), "%.1f GB", (double)sz / (1024.0 * 1024.0 * 1024.0));
        return std::string(buf);
    }

    static std::string GetHomeDir()
    {
#ifdef _WIN32
        const char * up = std::getenv("USERPROFILE");
        if(up && *up) return NormalizeSlash(up);
        const char * hd = std::getenv("HOMEDRIVE");
        const char * hp = std::getenv("HOMEPATH");
        if(hd && hp) return NormalizeSlash(std::string(hd) + std::string(hp));
#else
        const char * h = std::getenv("HOME");
        if(h && *h) return std::string(h);
#endif
        return "";
    }

    bool MatchesFilter(const std::string & filename) const
    {
        std::string q = ToLower(m_SearchBuf);
        if(!q.empty() && ToLower(filename).find(q) == std::string::npos)
        {
            return false;
        }
        return MatchesType(filename);
    }

    // the chosen type of file (the extensions of the filter)
    bool MatchesType(const std::string & filename) const
    {
        if(filter_index < 0 || filter_index >= (int)filters.size())
        {
            return true;
        }
        const std::string & pat = filters[filter_index].first;
        if(pat.empty() || pat == "*" || pat == "*.*")
        {
            return true;
        }
        std::string low = ToLower(filename);
        size_t pos = 0;
        while(pos < pat.size())
        {
            size_t sep = pat.find(';', pos);
            std::string ext = ToLower(sep == std::string::npos ? pat.substr(pos) : pat.substr(pos, sep - pos));
            if(!ext.empty() && ext[0] != '.') ext = "." + ext;
            if(low.size() >= ext.size() && low.compare(low.size() - ext.size(), ext.size(), ext) == 0)
            {
                return true;
            }
            if(sep == std::string::npos) break;
            pos = sep + 1;
        }
        return false;
    }

    void Refresh()
    {
        m_Dirty = false;
        m_Entries.clear();
        m_Error.clear();
        std::error_code ec;
        if(current_dir.empty() || !std::filesystem::exists(current_dir, ec) || !std::filesystem::is_directory(current_dir, ec))
        {
            std::string h = GetHomeDir();
            if(!h.empty() && std::filesystem::exists(h, ec))
            {
                current_dir = h;
            }
            else
            {
                current_dir = NormalizeSlash(std::filesystem::current_path(ec).string());
            }
        }
        current_dir = NormalizeSlash(current_dir);
        snprintf(m_PathBuf, sizeof(m_PathBuf), "%s", current_dir.c_str());

        std::vector<Entry> dirs, files;
        for(const auto & de : std::filesystem::directory_iterator(current_dir, std::filesystem::directory_options::skip_permission_denied, ec))
        {
            Entry e;
            e.name = de.path().filename().string();
            if(e.name.empty() || e.name[0] == '.') continue;
            e.full_path = NormalizeSlash(de.path().string());
            std::error_code ec2;
            e.is_dir = de.is_directory(ec2);
            if(!e.is_dir)
            {
                e.size = de.file_size(ec2);
                dirs.size(); // no-op
                files.push_back(std::move(e));
            }
            else
            {
                dirs.push_back(std::move(e));
            }
        }
        if(ec)
        {
            m_Error = ec.message();
        }
        auto cmp = [](const Entry & a, const Entry & b) { return ToLower(a.name) < ToLower(b.name); };
        std::sort(dirs.begin(), dirs.end(), cmp);
        std::sort(files.begin(), files.end(), cmp);
        m_Entries.reserve(dirs.size() + files.size());
        m_Entries.insert(m_Entries.end(), dirs.begin(), dirs.end());
        m_Entries.insert(m_Entries.end(), files.begin(), files.end());
    }

public:
    void SetDirectory(const std::string & dir)
    {
        if(!dir.empty())
        {
            current_dir = NormalizeSlash(dir);
            m_Dirty = true;
        }
    }

    void MarkDirty() { m_Dirty = true; }

    void OpenPicker(Mode m,
                    const std::string & dlg_title,
                    const std::string & initial_dir,
                    const std::string & initial_filename = "",
                    const std::vector<std::pair<std::string, std::string>> & ext_filters = {})
    {
        mode = m;
        title = dlg_title;
        if(!initial_dir.empty())
        {
            std::error_code ec;
            if(std::filesystem::is_directory(initial_dir, ec))
                current_dir = NormalizeSlash(initial_dir);
            else if(std::filesystem::is_directory(std::filesystem::path(initial_dir).parent_path(), ec))
                current_dir = NormalizeSlash(std::filesystem::path(initial_dir).parent_path().string());
        }
        snprintf(m_SaveNameBuf, sizeof(m_SaveNameBuf), "%s", initial_filename.c_str());
        filters = ext_filters;
        filter_index = 0;
        selected_path.clear();
        m_SearchBuf[0] = 0;
        m_Dirty = true;
        open_modal = true;
    }

    // --- recent folders and files: kept in the settings ("a|b|c", the most recent first) ---------------------------
    static std::vector<std::string> RecentList(const char * key)
    {
        std::vector<std::string> v;
        std::string all = GeneralSettingsManager::getInstance().getSetting<std::string>(key, "");
        size_t pos = 0;
        while(pos <= all.size())
        {
            size_t sep = all.find('|', pos);
            std::string t = all.substr(pos, sep == std::string::npos ? std::string::npos : sep - pos);
            if(!t.empty()) v.push_back(t);
            if(sep == std::string::npos) break;
            pos = sep + 1;
        }
        return v;
    }
    static void RememberRecent(const char * key, const std::string & path, size_t max)
    {
        std::vector<std::string> v = RecentList(key);
        v.erase(std::remove(v.begin(), v.end(), path), v.end());
        v.insert(v.begin(), path);
        if(v.size() > max) v.resize(max);
        std::string all;
        for(const std::string & t : v) all += (all.empty() ? "" : "|") + t;
        GeneralSettingsManager::getInstance().setSetting<std::string>(key, all);
    }
    // a file or folder that was chosen: in the recent files and folders
    static void Remember(const std::string & path)
    {
        if(path.empty()) return;
        std::error_code ec;
        std::filesystem::path p(path);
        if(std::filesystem::is_directory(p, ec))
        {
            RememberRecent("RecentFolders", NormalizeSlash(path), 10);
            return;
        }
        RememberRecent("RecentFiles", NormalizeSlash(path), 12);
        if(p.has_parent_path()) RememberRecent("RecentFolders", NormalizeSlash(p.parent_path().string()), 10);
    }

    bool cancelled = false;                 // the Cancel button was pressed (DrawInline with a cancel button)

private:
    // the places of quick access: the working folder, home, desktop, documents, downloads, the drives
    std::vector<std::pair<std::string, std::string>> Places() const
    {
        std::vector<std::pair<std::string, std::string>> v;
        std::error_code ec;
        if(!working_dir_hint.empty()) v.push_back({ICON_LC_TERMINAL " Working folder", working_dir_hint});
        std::string home = GetHomeDir();
        if(!home.empty())
        {
            v.push_back({ICON_LC_HOME " Home", home});
            for(const char * sub : {"Desktop", "Documents", "Downloads"})
            {
                std::string d = home + "/" + sub;
                if(std::filesystem::is_directory(d, ec))
                {
                    const char * icon = std::strcmp(sub, "Desktop") == 0 ? ICON_LC_MONITOR : (std::strcmp(sub, "Downloads") == 0 ? ICON_LC_DOWNLOAD : ICON_LC_FILE_TEXT);
                    v.push_back({std::string(icon) + " " + sub, d});
                }
            }
        }
#ifdef _WIN32
        DWORD drives = GetLogicalDrives();
        for(int d = 0; d < 26; d++)
        {
            if(drives & (1u << d))
            {
                std::string root = std::string(1, (char)('A' + d)) + ":/";
                v.push_back({std::string(ICON_LC_HARD_DRIVE " ") + (char)('A' + d) + ":", root});
            }
        }
#else
        v.push_back({ICON_LC_HARD_DRIVE " /", "/"});
#endif
        return v;
    }

    // text cut to a width with "..." at the end
    static std::string Ellipsize(const std::string & t, float w)
    {
        if(ImGui::CalcTextSize(t.c_str()).x <= w) return t;
        std::string r = t;
        while(!r.empty() && ImGui::CalcTextSize((r + "...").c_str()).x > w)
        {
            r.pop_back();
            while(!r.empty() && ((unsigned char)(r.back()) & 0xC0) == 0x80) r.pop_back();
            if(!r.empty() && ((unsigned char)(r.back()) & 0x80)) r.pop_back();
        }
        return r + "...";
    }
    // the last part of a path (a folder name), or the path for a root
    static std::string Leaf(const std::string & path)
    {
        std::string p = path;
        while(p.size() > 1 && p.back() == '/') p.pop_back();
        size_t k = p.find_last_of('/');
        return (k == std::string::npos || k + 1 >= p.size()) ? p : p.substr(k + 1);
    }

    // the side bar: places, recent folders and recent files; sets confirm_path for a recent file to open
    void DrawSidebar(std::string & confirm_path)
    {
        const FHUI::Palette & c = FHUI::Colors();
        float s = FHUI::Scale();
        float w = ImGui::GetContentRegionAvail().x;
        auto header = [&](const char * t)
        {
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
            ImGui::TextUnformatted(t);
            ImGui::PopStyleColor();
        };
        header("Places");
        int id = 0;
        for(const auto & pl : Places())
        {
            ImGui::PushID(id++);
            bool here = NormalizeSlash(pl.second) == current_dir;
            if(ImGui::Selectable(Ellipsize(pl.first, w - 8.0f * s).c_str(), here)) SetDirectory(pl.second);
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", pl.second.c_str());
            ImGui::PopID();
        }
        std::error_code ec;
        std::vector<std::string> folders = RecentList("RecentFolders");
        if(!folders.empty())
        {
            header(ICON_LC_HISTORY " Recent folders");
            for(const std::string & f : folders)
            {
                if(!std::filesystem::is_directory(f, ec)) continue;
                ImGui::PushID(id++);
                std::string label = std::string(ICON_LC_FOLDER " ") + Leaf(f);
                if(ImGui::Selectable(Ellipsize(label, w - 8.0f * s).c_str(), NormalizeSlash(f) == current_dir)) SetDirectory(f);
                if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", f.c_str());
                ImGui::PopID();
            }
        }
        if(mode != Mode::OpenFolder)
        {
            std::vector<std::string> files = RecentList("RecentFiles");
            bool any = false;
            for(const std::string & f : files)
            {
                if(!std::filesystem::is_regular_file(f, ec) || !MatchesType(Leaf(f))) continue;
                if(!any) { header(ICON_LC_HISTORY " Recent files"); any = true; }
                ImGui::PushID(id++);
                std::string label = std::string(ICON_LC_FILE " ") + Leaf(f);
                if(ImGui::Selectable(Ellipsize(label, w - 8.0f * s).c_str(), selected_path == f, ImGuiSelectableFlags_AllowDoubleClick))
                {
                    std::filesystem::path p(f);
                    SetDirectory(p.parent_path().string());
                    selected_path = NormalizeSlash(f);
                    if(mode == Mode::SaveFile) snprintf(m_SaveNameBuf, sizeof(m_SaveNameBuf), "%s", Leaf(f).c_str());
                    if(ImGui::IsMouseDoubleClicked(0) && mode != Mode::SaveFile) confirm_path = selected_path;
                }
                if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", f.c_str());
                ImGui::PopID();
            }
        }
    }

    // the places and recent folders as small buttons that wrap (narrow panels)
    void DrawPlaceChips()
    {
        float s = FHUI::Scale();
        float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
        bool first = true;
        auto chip = [&](const std::string & label, const std::string & tip) -> bool
        {
            float w = ImGui::CalcTextSize(label.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f;
            if(!first)
            {
                ImGui::SameLine(0, 4.0f * s);
                if(ImGui::GetCursorScreenPos().x + w > right) ImGui::NewLine();
            }
            first = false;
            bool r = ImGui::SmallButton(label.c_str());
            if(!tip.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", tip.c_str());
            return r;
        };
        int id = 0;
        for(const auto & pl : Places())
        {
            ImGui::PushID(id++);
            //(short labels on the chips: the icon and the name, the drives as C:)
            if(chip(pl.first, pl.second)) SetDirectory(pl.second);
            ImGui::PopID();
        }
        std::vector<std::string> folders = RecentList("RecentFolders");
        if(!folders.empty())
        {
            ImGui::PushID("recent");
            if(chip(ICON_LC_HISTORY " Recent", "Recent folders and files")) ImGui::OpenPopup("##fbrecent");
            if(ImGui::BeginPopup("##fbrecent"))
            {
                std::error_code ec;
                ImGui::TextDisabled("Recent folders");
                for(const std::string & f : folders)
                {
                    if(!std::filesystem::is_directory(f, ec)) continue;
                    if(ImGui::MenuItem((std::string(ICON_LC_FOLDER " ") + f).c_str())) SetDirectory(f);
                }
                std::vector<std::string> files = RecentList("RecentFiles");
                if(!files.empty() && mode != Mode::OpenFolder)
                {
                    ImGui::Separator();
                    ImGui::TextDisabled("Recent files");
                    for(const std::string & f : files)
                    {
                        if(!std::filesystem::is_regular_file(f, ec)) continue;
                        if(ImGui::MenuItem((std::string(ICON_LC_FILE " ") + f).c_str()))
                        {
                            SetDirectory(std::filesystem::path(f).parent_path().string());
                            selected_path = NormalizeSlash(f);
                            if(mode == Mode::SaveFile) snprintf(m_SaveNameBuf, sizeof(m_SaveNameBuf), "%s", Leaf(f).c_str());
                        }
                    }
                }
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
    }

public:
    // Draws the browser body inside the current ImGui window/child (height 0: all the room that is left).
    // Returns true if user confirmed a selection (path stored in selected_path). with_cancel: a Cancel button in the
    // footer (sets cancelled).
    bool DrawInline(float height = 0.0f, bool with_cancel = false)
    {
        if(m_Dirty) Refresh();
        const FHUI::Palette & c = FHUI::Colors();
        float s = FHUI::Scale();
        bool confirmed = false;
        cancelled = false;
        std::string confirm_path;

        float total_h = height > 0.0f ? height : ImGui::GetContentRegionAvail().y;
        bool sidebar = ImGui::GetContentRegionAvail().x >= 560.0f * s;
        if(sidebar)
        {
            ImGui::BeginChild("##fbside", ImVec2(180.0f * s, total_h), ImGuiChildFlags_None);
            DrawSidebar(confirm_path);
            ImGui::EndChild();
            ImGui::SameLine(0, 10.0f * s);
        }
        else
        {
            float y0 = ImGui::GetCursorPosY();
            DrawPlaceChips();
            total_h -= ImGui::GetCursorPosY() - y0;
        }
        ImGui::BeginGroup();
        float y_top = ImGui::GetCursorPosY();

        // Navigation bar: Up, Refresh, Explorer, Path input
        float bs = ImGui::GetFrameHeight();
        if(FHUI::IconButton(ICON_LC_ARROW_UP, "Parent folder", false, bs))
        {
            std::filesystem::path p(current_dir);
            if(p.has_parent_path() && p.parent_path() != p)
            {
                SetDirectory(p.parent_path().string());
            }
        }
        ImGui::SameLine(0, 4.0f * s);
        if(FHUI::IconButton(ICON_LC_REFRESH_CW, "Refresh", false, bs))
        {
            m_Dirty = true;
        }
        if(on_reveal)
        {
            ImGui::SameLine(0, 4.0f * s);
            if(FHUI::IconButton(ICON_LC_FOLDER_OPEN, "Open folder in Explorer", false, bs)) on_reveal(current_dir);
        }
        ImGui::SameLine(0, 6.0f * s);
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
        if(ImGui::InputText("##fbpath", m_PathBuf, sizeof(m_PathBuf), ImGuiInputTextFlags_EnterReturnsTrue))
        {
            std::error_code ec;
            if(std::filesystem::is_directory(m_PathBuf, ec))
            {
                SetDirectory(m_PathBuf);
            }
            else if(mode != Mode::OpenFolder && std::filesystem::is_regular_file(m_PathBuf, ec))
            {
                //(a typed path of a file: its folder, the file chosen)
                SetDirectory(std::filesystem::path(m_PathBuf).parent_path().string());
                selected_path = NormalizeSlash(m_PathBuf);
                if(mode == Mode::SaveFile) snprintf(m_SaveNameBuf, sizeof(m_SaveNameBuf), "%s", Leaf(selected_path).c_str());
            }
        }
        if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) ImGui::SetTooltip("Type a folder (or a file) and press Enter");

        // Filter row
        float filter_w = filters.empty() ? ImGui::GetContentRegionAvail().x : ImGui::GetContentRegionAvail().x * 0.58f;
        ImGui::SetNextItemWidth(filter_w);
        ImGui::InputTextWithHint("##fbsearch", ICON_LC_SEARCH "  Filter files...", m_SearchBuf, sizeof(m_SearchBuf));
        if(!filters.empty())
        {
            ImGui::SameLine(0, 6.0f * s);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x);
            const char * preview = (filter_index >= 0 && filter_index < (int)filters.size()) ? filters[filter_index].second.c_str() : "All";
            if(ImGui::BeginCombo("##fbext", preview))
            {
                for(int i = 0; i < (int)filters.size(); i++)
                {
                    bool sel = (i == filter_index);
                    if(ImGui::Selectable(filters[i].second.c_str(), sel))
                    {
                        filter_index = i;
                    }
                }
                ImGui::EndCombo();
            }
        }

        if(!m_Error.empty())
        {
            ImGui::TextColored(c.error, "%s", m_Error.c_str());
        }

        // the footer below the list: one row (a name and Save in save mode, the buttons otherwise)
        bool has_footer = mode != Mode::Browse || on_set_working_dir || with_cancel;
        float row = ImGui::GetFrameHeightWithSpacing();
        float footer_h = has_footer ? row + 8.0f * s + (mode == Mode::SaveFile ? ImGui::GetTextLineHeightWithSpacing() : 0.0f) : 0.0f;
        float used = ImGui::GetCursorPosY() - y_top;
        float list_h = std::max(80.0f * s, total_h - used - footer_h - 4.0f * s);

        ImGui::BeginChild("##fblist", ImVec2(-1.0f, list_h), ImGuiChildFlags_Borders);
        float size_w = 64.0f * s;
        int shown = 0;
        for(size_t i = 0; i < m_Entries.size(); i++)
        {
            const Entry & e = m_Entries[i];
            if(!e.is_dir)
            {
                if(mode == Mode::OpenFolder) continue;
                if(!MatchesFilter(e.name)) continue;
            }
            else
            {
                std::string q = ToLower(m_SearchBuf);
                if(!q.empty() && ToLower(e.name).find(q) == std::string::npos) continue;
            }
            shown++;

            const char * icon = e.is_dir ? ICON_LC_FOLDER : ICON_LC_FILE;
            std::string low = ToLower(e.name);
            if(!e.is_dir)
            {
                if(low.size() >= 3 && low.compare(low.size() - 3, 3, ".as") == 0) icon = ICON_LC_FILE_CODE;
                else if(low.find(".tif") != std::string::npos || low.find(".gpkg") != std::string::npos || low.find(".shp") != std::string::npos || low.find(".geojson") != std::string::npos || low.find(".pmtiles") != std::string::npos)
                    icon = ICON_LC_LAYERS;
            }

            bool sel = (selected_path == e.full_path);
            ImGui::PushID((int)i);
            //(the name cut to the room left of the size, the whole name on hover)
            float row_w = ImGui::GetContentRegionAvail().x;
            float name_w = e.is_dir ? row_w : std::max(40.0f * s, row_w - size_w - 8.0f * s);
            std::string label = std::string(icon) + "  " + Ellipsize(e.name, name_w - ImGui::CalcTextSize(icon).x - 12.0f * s);
            float row_x = ImGui::GetCursorPosX();
            bool row_clicked = ImGui::Selectable(label.c_str(), sel, ImGuiSelectableFlags_AllowDoubleClick, ImVec2(row_w, 0));
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal) && ImGui::CalcTextSize(e.name.c_str()).x > name_w - 30.0f * s) ImGui::SetTooltip("%s", e.name.c_str());
            //(the menu of the row: a right click on the name)
            if(ImGui::IsItemHovered() && ImGui::IsMouseReleased(ImGuiMouseButton_Right))
            {
                ImGui::OpenPopup("##fbctx");
            }
            if(row_clicked)
            {
                selected_path = e.full_path;
                if(!e.is_dir && mode == Mode::SaveFile)
                {
                    snprintf(m_SaveNameBuf, sizeof(m_SaveNameBuf), "%s", e.name.c_str());
                }
                if(ImGui::IsMouseDoubleClicked(0))
                {
                    if(e.is_dir)
                    {
                        SetDirectory(e.full_path);
                    }
                    else if(mode != Mode::OpenFolder)
                    {
                        confirm_path = e.full_path;
                    }
                }
            }
            if(!e.is_dir)
            {
                std::string sz = FormatSize(e.size);
                ImGui::SameLine(row_x + row_w - ImGui::CalcTextSize(sz.c_str()).x - 6.0f * s);
                ImGui::TextDisabled("%s", sz.c_str());
            }
            if(ImGui::BeginPopup("##fbctx"))
            {
                if(e.is_dir)
                {
                    if(ImGui::MenuItem(ICON_LC_FOLDER_OPEN " Open folder")) SetDirectory(e.full_path);
                    if(on_set_working_dir && ImGui::MenuItem(ICON_LC_TERMINAL " Set as script working dir"))
                        on_set_working_dir(e.full_path);
                    //(a Zarr store is a folder)
                    if(on_inspect && IsDataFile(low) && ImGui::MenuItem(ICON_LC_LIST_TREE " Explore the structure..."))
                        on_inspect(e.full_path);
                }
                else
                {
                    if(ImGui::MenuItem(ICON_LC_PLAY " Open / Load"))
                    {
                        selected_path = e.full_path;
                        confirm_path = e.full_path;
                    }
                    if(on_inspect && IsDataFile(low) && ImGui::MenuItem(ICON_LC_LIST_TREE " Explore the structure..."))
                    {
                        on_inspect(e.full_path);
                    }
                }
                if(on_reveal && ImGui::MenuItem(ICON_LC_EXTERNAL_LINK " Show in Explorer"))
                    on_reveal(e.full_path);
                ImGui::EndPopup();
            }
            ImGui::PopID();
        }
        if(shown == 0)
        {
            ImGui::Spacing();
            ImGui::TextDisabled(m_SearchBuf[0] != 0 ? "  Nothing matches the filter" : "  This folder is empty");
        }
        ImGui::EndChild();

        // Footer
        float bw = 100.0f * s;
        float cancel_w = with_cancel ? 90.0f * s + 6.0f * s : 0.0f;
        auto cancel_button = [&]()
        {
            if(!with_cancel) return;
            ImGui::SameLine(0, 6.0f * s);
            if(FHUI::SecondaryButton("Cancel", ImVec2(90.0f * s, 0)) || (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::IsKeyPressed(ImGuiKey_Escape)))
            {
                cancelled = true;
            }
        };
        if(mode == Mode::SaveFile)
        {
            //(the file that will be written, and whether it replaces one)
            std::string target;
            if(m_SaveNameBuf[0] != 0)
            {
                std::filesystem::path np(m_SaveNameBuf);
                target = np.is_absolute() ? NormalizeSlash(m_SaveNameBuf) : current_dir + (current_dir.back() == '/' ? "" : "/") + std::string(m_SaveNameBuf);
                //(no extension typed: the one of the chosen type)
                if(!std::filesystem::path(target).has_extension() && filter_index >= 0 && filter_index < (int)filters.size())
                {
                    std::string ext = filters[filter_index].first;
                    size_t sc = ext.find(';');
                    if(sc != std::string::npos) ext = ext.substr(0, sc);
                    if(!ext.empty() && ext != "*" && ext != "*.*") target += (ext[0] == '.' ? "" : ".") + ext;
                }
            }
            std::error_code ec;
            bool exists = !target.empty() && std::filesystem::exists(target, ec);
            ImGui::PushStyleColor(ImGuiCol_Text, exists ? c.warning : c.text_secondary);
            ImGui::TextUnformatted(target.empty() ? "Type a name, or click a file to replace it" : (std::string(exists ? ICON_LC_TRIANGLE_ALERT " Replaces " : "Saves as ") + target).c_str());
            ImGui::PopStyleColor();
            ImGui::SetNextItemWidth(std::max(80.0f * s, ImGui::GetContentRegionAvail().x - bw - cancel_w - 6.0f * s));
            bool enter = ImGui::InputTextWithHint("##fbsavename", "File name...", m_SaveNameBuf, sizeof(m_SaveNameBuf), ImGuiInputTextFlags_EnterReturnsTrue);
            ImGui::SameLine(0, 6.0f * s);
            ImGui::BeginDisabled(target.empty());
            if((FHUI::PrimaryButton(ICON_LC_SAVE " Save", ImVec2(bw, 0)) || enter) && !target.empty())
            {
                confirm_path = target;
            }
            ImGui::EndDisabled();
            cancel_button();
        }
        else if(mode == Mode::OpenFolder)
        {
            std::error_code ec;
            std::string chosen = (!selected_path.empty() && std::filesystem::is_directory(selected_path, ec)) ? selected_path : current_dir;
            ImGui::Dummy(ImVec2(std::max(0.0f, ImGui::GetContentRegionAvail().x - 160.0f * s - cancel_w), 1.0f));
            ImGui::SameLine(0, 0);
            if(FHUI::PrimaryButton(ICON_LC_CHECK " Use this folder", ImVec2(160.0f * s, 0)))
            {
                confirm_path = chosen;
            }
            if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayShort)) ImGui::SetTooltip("%s", chosen.c_str());
            cancel_button();
        }
        else if(mode == Mode::OpenFile)
        {
            std::error_code ec;
            bool can_open = !selected_path.empty() && !std::filesystem::is_directory(selected_path, ec);
            ImGui::PushStyleColor(ImGuiCol_Text, c.text_secondary);
            float tw = std::max(40.0f * s, ImGui::GetContentRegionAvail().x - bw - cancel_w - 12.0f * s);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(Ellipsize(can_open ? selected_path : std::string("Choose a file"), tw).c_str());
            ImGui::PopStyleColor();
            ImGui::SameLine(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - bw - cancel_w));
            ImGui::BeginDisabled(!can_open);
            if(FHUI::PrimaryButton(ICON_LC_CHECK " Open", ImVec2(bw, 0)) || (can_open && ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && !ImGui::IsAnyItemActive() && ImGui::IsKeyPressed(ImGuiKey_Enter)))
            {
                confirm_path = selected_path;
            }
            ImGui::EndDisabled();
            cancel_button();
        }
        else // Browse
        {
            if(on_set_working_dir && FHUI::SecondaryButton(ICON_LC_TERMINAL " Set folder as script working dir", ImVec2(-1.0f, 0)))
            {
                on_set_working_dir(current_dir);
            }
            cancel_button();
        }
        ImGui::EndGroup();

        if(!confirm_path.empty())
        {
            selected_path = confirm_path;
            confirmed = true;
            Remember(confirm_path);
            if(on_confirm) on_confirm(confirm_path);
        }
        return confirmed;
    }

    // Draws as a modal popup when open_modal is true. Returns true if confirmed.
    bool DrawModal()
    {
        if(open_modal)
        {
            ImGui::OpenPopup(title.c_str());
            open_modal = false;
        }
        bool confirmed = false;
        float s = FHUI::Scale();
        ImGui::SetNextWindowSize(ImVec2(820.0f * s, 540.0f * s), ImGuiCond_Appearing);
        ImGui::SetNextWindowSizeConstraints(ImVec2(420.0f * s, 320.0f * s), ImVec2(FLT_MAX, FLT_MAX));
        FHUI::CenterNextWindow();
        if(ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        {
            if(DrawInline(0.0f, true))
            {
                confirmed = true;
                ImGui::CloseCurrentPopup();
            }
            else if(cancelled)
            {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        return confirmed;
    }
};

#endif
