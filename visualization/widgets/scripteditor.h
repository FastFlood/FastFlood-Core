#pragma once

#include "../external/nanogui/nanogui.h"
#include <sstream>
#include <vector>
#include <string>
#include <filesystem>
#include <fstream>
#include <sstream>
#include "../../scripting/scriptmanager.h"
#include "multilinetextbox.h"   // Your existing multi–line text box class
#include "../../util/platform/generalsettingsmanager.h"
#include "../../util/platform/filedialog.h"
#include "../../io/ffio.h"
#include "splitterlayout.h"
#include "../common/threading/periodictask.h"
#include <mutex>
#include "syntaxhighlighter.h"
#include "../scripting/scriptpreprocessor.h"

namespace nanogui {



class ClosableTabWidget : public TabWidget {
public:
    /// Callback invoked with the index of the tab when its close icon is clicked.
    std::function<void(int)> closeCallback;
    /// Callback invoked when “Close all but this” is chosen from the context menu.
    std::function<void(int)> closeOthersCallback;

    ClosableTabWidget(Widget *parent)
        : TabWidget(parent) {


        // Locate the internal TabHeader.
        for (Widget *child : children()) {
            if (TabHeader *th = dynamic_cast<TabHeader*>(child)) {
                m_header = th;
                break;
            }
        }
    }

    // Intercept mouse events and check for clicks on the close icon
    // using each tab’s actual width.
    virtual bool mouseButtonEvent(const Vector2i &p, int button, bool down, int modifiers) override {

        return TabWidget::mouseButtonEvent(p, button, down, modifiers);
    }

    // Draw the TabWidget normally, then overlay a close icon for each tab
    // using the computed width of each tab.
    virtual void draw(NVGcontext *ctx) override {
        // Draw the normal TabWidget (including the TabHeader).
        TabWidget::draw(ctx);
    }

private:
    TabHeader *m_header = nullptr;
};


// -----------------------------------------------------------------------------
// The main ScriptEditorWidget.
// This widget creates a toolbar at the top, a ClosableTabWidget for editing scripts,
// and a single global log at the bottom. Each tab stores its script text and its own
// log text (in a std::string). When a tab is selected the global log is updated.
// -----------------------------------------------------------------------------
class ScriptEditorWidget : public Widget {

private:

    struct ScriptTab {
        std::string       title;
        std::string       filePath;  // Empty means unsaved.
        bool              changed;
        std::string       status;    // e.g., " (running)" or " (paused)"
        MultiLineTextBox *editor;
        std::string       logText;   // The saved log text for this tab.
        int               uid                       = 0;
        std::shared_ptr<AngelScript::Parser> m_parser;
        std::vector<std::shared_ptr<AngelScript::Parser>> m_parsers  ={};
        std::shared_ptr<AutocompleterI> autocompleter;
    };

    std::shared_ptr<FileSystemAutocompleter> m_FileCompleter;
    std::mutex m_ParseQueLock;
    std::vector<std::weak_ptr<AngelScript::Parser>> m_Parsers; //filename and parser results

    std::shared_ptr<PeriodicTask> m_CheckParseTask;
    std::unique_ptr<ScriptManager> m_ScriptManager;
    int uid_count = 0;


    std::mutex m_WDLock;
    std::string m_CurrentWorkingDir;

public:
    ScriptEditorWidget(Widget *parent);

    // Layout: toolbar at top, then tab widget, then (if visible) global log at bottom.
    virtual void performLayout(NVGcontext *ctx) override;

    inline void SetWorkingDir(std::string s)
    {
        std::lock_guard<std::mutex> l(m_WDLock);
        m_CurrentWorkingDir = s;
        m_FileCompleter->SetFolder(s);
    }
    inline std::string GetWorkingDir()
    {
        std::lock_guard<std::mutex> l(m_WDLock);
        return m_CurrentWorkingDir;
    }

    // ----- Toolbar button functions -----
    void newScript() {
        addTab("Untitled", "");
    }

    void SaveScriptToFile(std::string path, std::string text)
    {
        try {
            SaveFileToDisk(path, text);
        } catch (const std::exception& e) {
            FF::cout << "Error writing file " << e.what() << '\n';
            MessageDialog *m = new MessageDialog(screen(),MessageDialog::Type::Warning,"Error saving file","error while saving file to "+path+" , " + e.what());
        }
    }

    void OpenFile(std::string path)
    {
        std::string filepath = path;
        if (DoesFileExist(filepath)) {
            std::string content = ReadFileToString(filepath);
            std::string title = std::filesystem::path(filepath).filename().string();
            addTab(title, content, filepath);
        }
    }

    void loadScript() {
        auto files = openFileDialog({ {".script", "Script Files"},{".json", "JSON Files"},{".h", "C++ Files"},{".txt", "Text Files"}, {".cpp", "C++ Files"} });
        if (!files.empty()) {
            std::string filepath = files[0];
            if (DoesFileExist(filepath)) {
                std::string content = ReadFileToString(filepath);
                std::string title = std::filesystem::path(filepath).filename().string();
                addTab(title, content, filepath);
            }
        }
    }
    void saveScript(size_t idx) {
        if (idx < 0)
            return;
        ScriptTab &tab = m_tabs[idx];
        if (tab.filePath.empty()) {
            saveScriptAs();
        } else {
            SaveScriptToFile( tab.filePath,tab.editor->value());

            tab.changed = false;
            updateTabTitle(idx);
            updateOpenScriptsSetting();
        }
    }
    void saveScript() {
        int idx = currentTabIndex();
        saveScript(idx);
        updateOpenScriptsSetting();
    }
    void saveScriptAs(size_t idx) {

        if (idx < 0)
            return;
        ScriptTab &tab = m_tabs[idx];

        std::vector<std::string> paths = openFileDialog({ {".script", "Script Files"},{".json", "JSON Files"},{".h", "C++ Files"},{".txt", "Text Files"}, {".cpp", "C++ Files"} },true,false);

        if(paths.size() == 0)
        {
            return;
        }
        SaveScriptToFile(paths[0],tab.editor->value());

        tab.title = PathUtils::GetFileName(paths[0]);
        if(tab.title.size() == 0)
        {
            tab.title = "Untitled";
            nanogui::MessageDialog * dlg = new nanogui::MessageDialog(screen(),nanogui::MessageDialog::Type::Warning,"Error saving file","An error occured witht the file path, please save again to ensure the data is stored.","Ok");


        }
        tab.filePath = paths[0];
        tab.changed = false;
        updateTabTitle(idx);
        updateOpenScriptsSetting();

    }

    void saveScriptAs() {
        int idx = currentTabIndex();
        if (idx < 0)
            return;
        saveScriptAs(idx);
        updateOpenScriptsSetting();
    }

    void styleAll() {

        int idx = currentTabIndex();
        if (idx < 0)
            return;
        ScriptTab &tab = m_tabs[idx];
        std::string script_b = BeautifyScript(tab.editor->value());

        tab.editor->set_value(script_b);
    }

    void indent() {
        MultiLineTextBox *editor = currentEditor();
        if (!editor)
            return;
        editor->IndentSelection();
        markTabChanged(currentTabIndex(), true);
    }

    void unindent() {
        MultiLineTextBox *editor = currentEditor();
        if (!editor)
            return;
        editor->UnIndentSelection();
        markTabChanged(currentTabIndex(), true);
    }

    void searchReplace() {

        int idx = currentTabIndex();
        if (idx < 0)
            return;
        ScriptTab &tab = m_tabs[idx];

        tab.editor->OpenSearchAndReplace();
    }

    void showDocumentation() {



    }
    void logToTab(ScriptTab &t, std::string message)
    {
        int idx = currentTabIndex();
        if (idx < 0)
            return;
        if(m_tabs[idx].uid == t.uid)
        {
            this->m_globalLog->AddLine(message);
        }
        t.logText += "\n" + message;
    }

    void runScript() {
        int idx = currentTabIndex();
        if (idx < 0)
            return;

        ScriptTab &t =m_tabs[idx];
        t.status = " (running)";
        updateTabTitle(idx);
        std::string script_org = m_tabs[idx].editor->value();

        std::string script = PreProcessScript(script_org);

        std::cout << "script: "<< std::endl;
        std::cout << script << std::endl;
        std::shared_ptr<Script> s = m_ScriptManager->LoadAndCompileFromString(script,GetWorkingDir(),false,true,GetWorkingDir(),"script",[this,&t](const asSMessageInfo * msg)
        {
            std::string type = "error";
            if( msg->type == asMSGTYPE_WARNING )
            {
                type = "warning";
            }
            else if( msg->type == asMSGTYPE_INFORMATION )
            {
                type = "info";
            }
            logToTab(t,type + " in section " + std::string(msg->section));
            logToTab(t,"( line: " + to_string<int>(msg->row) + ", col: " +  to_string<int>(msg->col) + ") : " + std::string(msg->message));
            ;


        });


        s->SetCallBackPrint([this,&t](std::string s)
        {
            logToTab(t,s);
        });

        s->SetCallBackDone([this,&t](bool finish)
        {
            if(finish)
            {
                logToTab(t,"done");
            }else
            {
                logToTab(t,"aborted");
            }
        });

        s->SetCallBackLine([&t](asIScriptContext * ctx)
        {




        });

        //s->SetCallBackCompilerError(
        s->SetCallBackException([this,&t](asIScriptContext * ctx)
        {
            logToTab(t,"uncought exception thrown during script");
        });

        m_ScriptManager->RunScript(s,false);

    }

    void pauseScript() {
        int idx = currentTabIndex();
        if (idx < 0)
            return;
        m_tabs[idx].status = " (paused)";
        updateTabTitle(idx);



    }

    void stopScript() {
        int idx = currentTabIndex();
        if (idx < 0)
            return;
        m_tabs[idx].status = "";
        updateTabTitle(idx);



    }

    void debugScript() {



    }

    // Intercept Ctrl+S.
    virtual bool keyboardEvent(int key, int scancode, int action, int modifiers) override {
        if ((action == GLFW_PRESS || action == GLFW_REPEAT) &&
            (modifiers & GLFW_MOD_CONTROL) && key == GLFW_KEY_S) {
            saveScript();
            return true;
        }
        return Widget::keyboardEvent(key, scancode, action, modifiers);
    }

    // ----- Tab Management -----
    void addTab(const std::string &title, const std::string &content, const std::string &filePath = "") {
        // Create a new tab container with a BoxLayout so the editor fills it.
        Widget *tabContainer = m_tabWidget->createTab(title);
        tabContainer->setLayout(new BoxLayout(Orientation::Vertical, Alignment::Fill, 0, 0));

        // Create the script editor.
        MultiLineTextBox *editor = new MultiLineTextBox(tabContainer, "");
        editor->SetParserActive(true);
        std::shared_ptr<SyntaxHighlighter> sh =std::shared_ptr<SyntaxHighlighter>(dynamic_cast<SyntaxHighlighter*>(new ASSyntaxHighligher()));
        editor->setSyntaxHighlighter(sh);
        std::shared_ptr<TextToolTipperI> tt =std::shared_ptr<TextToolTipperI>(dynamic_cast<TextToolTipperI*>(new TextToolTipperI()));
        editor->setToolTipper(tt);

        editor->set_value(content);
        // Store extra data about the tab.
        ScriptTab tab;
        tab.uid = uid_count;
        tab.title    = title;
        tab.filePath = filePath;
        tab.changed  = false;
        tab.status   = "";
        tab.editor   = editor;
        tab.logText  = "";  // Initially empty log.
        tab.autocompleter = std::shared_ptr<AutocompleterI>(new AutocompleterI());
        m_tabs.push_back(tab);

        tab.autocompleter->addSupplementSuggester(m_FileCompleter);
        editor->setAutoCompleter(tab.autocompleter);

        int uidh = tab.uid;
        editor->setCallback([this,editor, uidh](){

            std::cout << "script editor content changed " << std::endl;
            ScriptTab *tab = nullptr;
            bool found = false;
            for(size_t i = 0; i < m_tabs.size(); i++)
            {
                if(m_tabs[i].uid == uidh)
                {
                    tab = &(m_tabs[i]);
                    found = true;
                    break;
                }
            }
            if(!found)
            {

                std::cout << "Tab not found: " << uidh <<  std::endl;
                return;

            }

            std::cout << "Update tab title" << std::endl;
            tab->changed = true;
            updateTabTitle(m_tabs.size() - 1);

            //is there not one processing already?
            bool do_parse = false;
            if(tab->m_parser)
            {
                if(!tab->m_parser->IsStarted() || tab->m_parser->IsDone())
                {
                    do_parse=true;
                }
            }else
            {
                do_parse = true;
            }
            if(do_parse)
            {
                    std::lock_guard<std::mutex> lock(m_ParseQueLock);

                    int idx = currentTabIndex();
                    markTabChanged(idx, true);

                    std::shared_ptr<AngelScript::Parser> p = std::shared_ptr<AngelScript::Parser>(new AngelScript::Parser(editor->GetText(),tab->uid,tab->filePath));
                    m_Parsers.push_back(p);
                    tab->m_parser = p;

                    //check all of them to potentiall remove un-needed parsers, and update highlighter rules according to found definitions

            }
        });

        uid_count ++;

        updateTabTitle(m_tabs.size() - 1);
        updateOpenScriptsSetting();
        refreshLayout();
    }

    void verifyCloseDueToChanges(int index, std::function<void(int)> do_next_func =nullptr)
    {
        m_tabWidget->setActiveTab(index);
        nanogui::MessageDialog * dlg = new nanogui::MessageDialog(screen(),nanogui::MessageDialog::Type::Warning,"Save changes","Closing this file will discard changes, are you sure?","Close and discard","Cancel",true);
        dlg->setOnTop();
        dlg->setCallback([&, index,do_next_func](int x)
        {
            if(do_next_func)
            {
                do_next_func(x);
            }
        });


    }

    void closeTab(int index, std::function<void(void)> do_next_func =nullptr, bool force = false) {
        if (index < 0 || index >= (int)m_tabs.size())
            return;

        //check if there are unsaved edits
        if(m_tabs[index].changed && !force)
        {
            verifyCloseDueToChanges(index,[&, index,do_next_func](int x)
            {
                if(x == 1)
                {
                    return;
                }
                if(m_tabs.size() == 1)
                {
                    addTab("untitled","","");
                }
                m_tabWidget->removeTab(index);
                //already done by removeTab
                //delete m_tabs[index].editor;
                m_tabs.erase(m_tabs.begin() + index);


                updateOpenScriptsSetting();
                refreshLayout();

                if(do_next_func)
                {
                    do_next_func();
                }
            });

        }else
        {

            if(m_tabs.size() == 1)
            {
                addTab("untitled","","");
            }
            m_tabWidget->removeTab(index);
            //already done by removeTab
            //delete m_tabs[index].editor;
            m_tabs.erase(m_tabs.begin() + index);


            updateOpenScriptsSetting();
            refreshLayout();
            if(do_next_func)
            {
                do_next_func();
            }
        }


    }
    void closeAll(int index) {
        for (int i = (int)m_tabs.size() - 1; i >= 0; i--) {
                closeTab(i);
        }
    }
    void closeAllButTab(int index) {
        for (int i = (int)m_tabs.size() - 1; i >= 0; i--) {
            if (i != index)
                closeTab(i);
        }
    }

    int currentTabIndex() const {
        return m_tabWidget->activeTab();
    }

    MultiLineTextBox* currentEditor() {
        int idx = currentTabIndex();
        if (idx < 0 || idx >= (int)m_tabs.size())
            return nullptr;
        return m_tabs[idx].editor;
    }

    void markTabChanged(int index, bool changed) {
        if (index < 0 || index >= (int)m_tabs.size())
            return;
        m_tabs[index].changed = changed;
        updateTabTitle(index);
        refreshLayout();
    }

    // Update the tab title (appending status and asterisk if modified).
    void updateTabTitle(int index) {
        if (index < 0 || index >= (int)m_tabs.size())
            return;
        std::string newTitle = m_tabs[index].title;
        if (!m_tabs[index].status.empty())
            newTitle += m_tabs[index].status;
        if (m_tabs[index].changed)
            newTitle += "*";
        // If your TabWidget supports label updates, do so here.
        m_tabWidget->AlterTabLabel(index, newTitle);
    }

    // Update the “OpenScripts” setting.
    void updateOpenScriptsSetting() {
        std::vector<std::string> openScripts;
        for (const auto &tab : m_tabs) {
            if (!tab.filePath.empty())
                openScripts.push_back(tab.filePath);
        }
        GeneralSettingsManager::getInstance().setSetting("OpenScripts", openScripts);
    }

    // Refresh the layout.
    void refreshLayout() {
        if (parent())
            parent()->performLayout(screen()->nvgContext());
    }

private:
    std::vector<ScriptTab> m_tabs;
    Widget                *m_toolbar;
    ClosableTabWidget     *m_tabWidget;
    MultiLineTextBox      *m_globalLog;  // The single global log widget.
    bool                   m_showLog;
    int                    m_lastActiveTab;
};

} // namespace nanogui
