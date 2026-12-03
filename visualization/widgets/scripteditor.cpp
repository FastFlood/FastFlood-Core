#include "scripteditor.h"

namespace nanogui
{


ScriptEditorWidget::ScriptEditorWidget(Widget *parent)
    : Widget(parent),
      m_showLog(false),
      m_lastActiveTab(-1)
{
    setLayout(nullptr);
    m_ScriptManager = std::make_unique<ScriptManager>();

    m_FileCompleter = std::shared_ptr<FileSystemAutocompleter>(new FileSystemAutocompleter());
    // ----- Create the toolbar -----
    m_toolbar = new Widget(this);
    m_toolbar->setLayout(new BoxLayout(Orientation::Horizontal, Alignment::Maximum, 0, 0));

    using Button = nanogui::Button;

    Button *btnNew = new Button(m_toolbar, "\uf067"); // fa-plus
    btnNew->setIcon(ENTYPO_ICON_NOTIFICATION);
    btnNew->setTooltip("New Script");
    btnNew->setCallback([this]() { newScript(); });

    Button *btnLoad = new Button(m_toolbar, "\uf115"); // fa-folder-open
    btnLoad->setIcon(ENTYPO_ICON_FOLDER);
    btnLoad->setTooltip("Load Script");
    btnLoad->setCallback([this]() { loadScript(); });

    Button *btnSave = new Button(m_toolbar, "\uf0c7"); // fa-save
    btnSave->setIcon(ENTYPO_ICON_SAVE);
    btnSave->setTooltip("Save Script");
    btnSave->setCallback([this]() { saveScript(); });

    Button *btnSaveAs = new Button(m_toolbar, "\uf044"); // fa-pencil-square-o
    btnSaveAs->setIcon(ENTYPO_ICON_SAVE);
    btnSaveAs->setTooltip("Save Script As");
    btnSaveAs->setCallback([this]() { saveScriptAs(); });

    Button *btnStyleAll = new Button(m_toolbar, "\uf0d0"); // fa-magic
    btnStyleAll->setIcon(ENTYPO_ICON_CODE);
    btnStyleAll->setTooltip("Style All");
    btnStyleAll->setCallback([this]() { styleAll(); });

    Button *btnIndent = new Button(m_toolbar, "\uf03c"); // fa-indent
    btnIndent->setIcon(ENTYPO_ICON_ALIGN_RIGHT);
    btnIndent->setTooltip("Indent");
    btnIndent->setCallback([this]() { indent(); });

    Button *btnUnindent = new Button(m_toolbar, "\uf03b"); // fa-outdent
    btnUnindent->setIcon(ENTYPO_ICON_ALIGN_LEFT);
    btnUnindent->setTooltip("Unindent");
    btnUnindent->setCallback([this]() { unindent(); });

    Button *btnSearchReplace = new Button(m_toolbar, "\uf002"); // fa-search
    btnSearchReplace->setIcon(ENTYPO_ICON_MAGNIFYING_GLASS);
    btnSearchReplace->setTooltip("Search and Replace");
    btnSearchReplace->setCallback([this]() { searchReplace(); });

    Button *btnDocumentation = new Button(m_toolbar, "\uf02d"); // fa-book
    btnDocumentation->setIcon(ENTYPO_ICON_DOCUMENTS);
    btnDocumentation->setTooltip("Documentation");
    btnDocumentation->setCallback([this]() { showDocumentation(); });

    Button *btnRun = new Button(m_toolbar, "\uf04b"); // fa-play
    btnRun->setIcon(ENTYPO_ICON_CONTROLLER_PLAY);
    btnRun->setTooltip("Run Script");
    btnRun->setCallback([this]() { runScript(); });

    Button *btnPause = new Button(m_toolbar, "\uf04c"); // fa-pause
    btnPause->setIcon(ENTYPO_ICON_CONTROLLER_PAUS);
    btnPause->setTooltip("Pause Script");
    btnPause->setCallback([this]() { pauseScript(); });

    Button *btnStop = new Button(m_toolbar, "\uf04d"); // fa-stop
    btnStop->setIcon(ENTYPO_ICON_CONTROLLER_STOP);
    btnStop->setTooltip("Stop Script");
    btnStop->setCallback([this]() { stopScript(); });

    Button *btnDebug = new Button(m_toolbar, "\uf188"); // fa-bug
    btnDebug->setIcon(ENTYPO_ICON_BUG);
    btnDebug->setTooltip("Debug Script");
    btnDebug->setCallback([this]() { debugScript(); });

    // ----- New: Toggle Global Log Button -----
    Button *btnToggleLog = new Button(m_toolbar, "Log");
    btnToggleLog->setTooltip("Toggle Log Output");
    btnToggleLog->setCallback([this]() {
        m_showLog = !m_showLog;
        // When showing the log, update its contents from the current tab.
        if (m_showLog) {
            int idx = currentTabIndex();
            if (idx >= 0 && idx < (int)m_tabs.size())
                m_globalLog->set_value(m_tabs[idx].logText);
            m_globalLog->setVisible(true);
        } else {
            m_globalLog->setVisible(false);
        }
        refreshLayout();
    });

    // ----- Create the tab widget -----
    m_tabWidget = new ClosableTabWidget(this);
    m_tabWidget->setCloseable(true);
    m_tabWidget->setLayout(new GroupLayout());
    m_tabWidget->setCallbackClose([this](int index) { closeTab(index); });
    m_tabWidget->SetTabButtonContextMenu({"Save","Save As","Close","Close all but this","Close All"},[&](std::string option, size_t index)
    {
        if(option == "Close all but this")
        {
            closeAllButTab(index);
        }else if(option == "Close")
        {
            closeTab(index);
        }else if(option == "Close All")
        {
            closeAll(index);
        }else if(option == "Save")
        {
            saveScript(index);
        }else if(option == "Save As")
        {
            saveScriptAs(index);
        }
    });



    // ----- Create the global log widget (initially hidden) -----
    m_globalLog = new MultiLineTextBox(this, "");
    m_globalLog->setEditable(false);
    m_globalLog->setShowLineNumbers(false);
    m_globalLog->setVisible(false);
    SetWorkingDir(GeneralSettingsManager::getInstance().getSetting<std::string>("WorkingDirectory",""));

    // Load previously–opened scripts (if any).
    std::vector<std::string> openScripts =
        GeneralSettingsManager::getInstance().getSetting("OpenScripts", std::vector<std::string>{});
    if (!openScripts.empty()) {
        for (const auto &filepath : openScripts) {
            if (DoesFileExist(filepath)) {
                std::string content = ReadFileToString(filepath);
                std::string title = std::filesystem::path(filepath).filename().string();
                addTab(title, content, filepath);
            }
        }
    } else {
        // No previous files: open a default empty tab.
        addTab("Untitled", "");
    }

    //check for parsing to do every 5 seconds
    m_CheckParseTask =  std::shared_ptr<PeriodicTask>(new PeriodicTask([this]()
    {
        //check the que that we have of changed files
        std::vector<std::shared_ptr<AngelScript::Parser>> parserstostart;
        {
            std::lock_guard<std::mutex> lock(m_ParseQueLock);

            for(size_t i = 0; i < m_Parsers.size(); i++)
            {
                std::shared_ptr<AngelScript::Parser> sp = m_Parsers[i].lock();
                if(sp)
                {
                    if(!sp->IsStarted())
                    {
                        parserstostart.push_back(sp);
                    }
                }
            }
        }

        for(size_t i = 0; i < parserstostart.size(); i++)
        {
            parserstostart[i]->SetStarted();
            parserstostart[i]->Parse();
            parserstostart[i]->SetDone();

            for(size_t j = 0; j < m_tabs.size(); j++)
            {
                if(m_tabs[j].m_parser == parserstostart[i])
                {
                    if(m_tabs[j].autocompleter)
                    {
                        m_tabs[j].autocompleter->ClearAll();
                        m_tabs[j].autocompleter->AddSuggestions(m_ScriptManager->GetAllDefinitions());
                        m_tabs[j].autocompleter->AddSuggestions(parserstostart[i]->GetAllDefinitions());

                    }
                }
            }

        }

        //do this again untill the owning class object is destroyed
        return true;
    }, std::chrono::milliseconds(5000)));

}


// Layout: toolbar at top, then tab widget, then (if visible) global log at bottom.
void ScriptEditorWidget::performLayout(NVGcontext *ctx){
    Vector2i sz = size();
    m_toolbar->setPosition(Vector2i(0, 0));
    m_toolbar->setSize(Vector2i(sz.x(), ((float)(fontSize())/8.0) * 9.5)); // fixed toolbar height
    m_toolbar->performLayout(ctx);

    int toolbarHeight = m_toolbar->height();
    int logHeight = m_showLog ? 200 : 0;  // fixed height for global log when visible
    // Position the tab widget between the toolbar and the log.
    m_tabWidget->setPosition(Vector2i(0, toolbarHeight));
    m_tabWidget->setSize(Vector2i(sz.x(), sz.y() - toolbarHeight - logHeight));
    m_tabWidget->performLayout(ctx);

    // Position the global log at the bottom.
    if (m_showLog) {
        m_globalLog->setPosition(Vector2i(0, sz.y() - logHeight));
        m_globalLog->setSize(Vector2i(sz.x(), logHeight));
        m_globalLog->performLayout(ctx);
    }

    // If the active tab has changed, update the global log text.
    int cur = currentTabIndex();
    for(size_t i = 0;i < m_tabs.size(); i++)
    {
        m_tabs[i].editor->setSize(m_tabWidget->size()-Vector2i(15,m_toolbar->size().y()+15));
    }

    if (cur != m_lastActiveTab) {
        if (cur >= 0 && cur < (int)m_tabs.size()) {
            m_globalLog->set_value(m_tabs[cur].logText);
        }
        m_lastActiveTab = cur;
    }
}

}
