#ifndef WORKBENCH_H
#define WORKBENCH_H

/*
 * Workbench panels of the FastHazard window
 *
 *  - Toolbox: every tool (algorithms, script functions, hazard models, simulations), searchable, by category
 *  - Data: the data catalog (maps, vectors, tables, results), searchable, show on the map, save in any GDAL format,
 *    rename, remove, projects
 *  - Runs: the tools that run in the background, with progress, log and cancel
 *  - Simulation: interactive simulations (play, pause, step, speed) with the live maps on the map
 *  - Tool forms: the input form of any tool, generated from its parameters
 *  - Start window: the main tasks for a new user
 *
 * The panels only know the registries (ToolRegistry, DataCatalog, SimulationType) and a few functions of the main
 * window (WorkbenchHost), so new tools and data types appear in them without changes here.
 */

#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include <string>
#include <vector>
#include <memory>
#include <functional>
#include <map>
#include <set>
#include <sstream>
#include <filesystem>
#include <chrono>
#include "nanogui/widget.h"
#include "nanogui/window.h"
#include "nanogui/screen.h"
#include "nanogui/label.h"
#include "nanogui/button.h"
#include "nanogui/textbox.h"
#include "nanogui/checkbox.h"
#include "nanogui/combobox.h"
#include "nanogui/vscrollpanel.h"
#include "nanogui/progressbar.h"
#include "nanogui/slider.h"
#include "nanogui/layout.h"
#include "nanogui/entypo.h"
#include "nanogui/tabwidget.h"
#include "../../common/registry/toolregistry.h"
#include "../../common/registry/datacatalog.h"
#include "../../io/datasetio.h"
#include "../../model/simulation.h"
#include "../../geospatial/shape/boundingbox.h"
#include "../../util/platform/filedialog.h"

// functions of the main window used by the panels
struct WorkbenchHost
{
    std::function<void(std::shared_ptr<DataItem>)> show_on_map;      // add a dataset as a layer
    std::function<bool(BoundingBox &)> view_region;                  // current map view in longitude/latitude
    std::function<void()> request_layout;                            // layout of the window after widgets changed
    std::function<float()> ui_scale;
    std::function<void(GeoMapf *, const std::string &, bool)> show_live_map;   // (map, name, new layer) live simulation map
    std::function<void()> remove_live_map;
    std::function<void(const std::string &)> open_in_editor;         // open a text in the script editor
};

namespace nanogui
{

// --- helpers ------------------------------------------------------------------------------------------------------------

inline void WBClearChildren(Widget * w)
{
    while(w->childCount() > 0)
    {
        w->removeChild(w->childCount() - 1);
    }
}

inline std::string WBFormat(double v, int prec = 3)
{
    std::ostringstream o;
    o.precision(prec);
    o << v;
    return o.str();
}

inline std::string WBRegionText(const BoundingBox & b)
{
    std::ostringstream o;
    o.precision(8);
    o << b.GetMinX() << " " << b.GetMinY() << " " << b.GetMaxX() << " " << b.GetMaxY();
    return o.str();
}

inline bool WBRegionFromText(const std::string & text, BoundingBox & b)
{
    std::string t = text;
    for(char & c : t)
    {
        if(c == ',' || c == ';')
        {
            c = ' ';
        }
    }
    std::istringstream is(t);
    double w,s,e,n;
    if(!(is >> w >> s >> e >> n))
    {
        return false;
    }
    b = BoundingBox(std::min(w,e),std::max(w,e),std::min(s,n),std::max(s,n));
    return true;
}

inline int WBKindIcon(DataKind k)
{
    switch(k)
    {
        case DataKind::Raster: return ENTYPO_ICON_GRID;
        case DataKind::Vector: return ENTYPO_ICON_MAP;
        case DataKind::Table: return ENTYPO_ICON_LIST;
        case DataKind::Text: return ENTYPO_ICON_TEXT_DOCUMENT;
        case DataKind::State: return ENTYPO_ICON_CYCLE;
        default: return ENTYPO_ICON_DOCUMENT;
    }
}

// vertical stack: the children get their preferred height, one child (the stretch child) gets the height that is left
class WBStack : public Widget
{
    Widget * m_Stretch = nullptr;
    int m_Margin = 2;
    int m_Spacing = 3;

public:
    WBStack(Widget * parent) : Widget(parent) {}

    void SetStretch(Widget * w) { m_Stretch = w; }

    Vector2i preferredSize(NVGcontext *) const override
    {
        Vector2i s = size();
        if(fixedWidth() > 0) s.x() = fixedWidth();
        if(fixedHeight() > 0) s.y() = fixedHeight();
        return Vector2i(std::max(s.x(),50),std::max(s.y(),50));
    }

    void performLayout(NVGcontext * ctx) override
    {
        if(fixedWidth() > 0 || fixedHeight() > 0)
        {
            setSize(Vector2i(fixedWidth() > 0? fixedWidth() : width(),fixedHeight() > 0? fixedHeight() : height()));
        }
        int w = width() - 2 * m_Margin;
        int used = m_Margin;
        int n_vis = 0;
        for(Widget * c : children())
        {
            if(!c->visible() || c == m_Stretch)
            {
                continue;
            }
            Vector2i ps = c->preferredSize(ctx);
            int h = c->fixedHeight() > 0? c->fixedHeight() : ps.y();
            c->setSize(Vector2i(w,h));
            used += h + m_Spacing;
            n_vis++;
        }
        int stretch_h = std::max(20,height() - used - m_Margin);
        int y = m_Margin;
        for(Widget * c : children())
        {
            if(!c->visible())
            {
                continue;
            }
            c->setPosition(Vector2i(m_Margin,y));
            if(c == m_Stretch)
            {
                c->setSize(Vector2i(w,stretch_h));
            }
            c->performLayout(ctx);
            y += c->height() + m_Spacing;
        }
    }
};

// a row of widgets: a label of fixed width and the rest
inline Widget * WBRow(Widget * parent, int spacing = 4)
{
    Widget * row = new Widget(parent);
    row->setLayout(new BoxLayout(Orientation::Horizontal,Alignment::Middle,0,spacing));
    return row;
}

inline Button * WBIconButton(Widget * parent, int icon, const std::string & tooltip, const std::function<void()> & cb, const std::string & caption = "")
{
    Button * b = new Button(parent,caption,icon);
    b->setTooltip(tooltip);
    b->setCallback(cb);
    return b;
}

// --- tool form ----------------------------------------------------------------------------------------------------------

/*
 * Input form of a tool, generated from its parameters. The parameters are grouped (collapsible groups), advanced
 * parameters are hidden until asked for, and a filter finds parameters in tools with many options.
 */
class ToolFormWindow : public Window
{
    struct Field
    {
        const ToolParam * param = nullptr;
        Widget * row = nullptr;
        std::string group;
        std::function<bool(std::string &)> get;        // text value, false when empty
        std::function<void(const std::string &)> set;
    };

    ToolInfo m_Tool;
    WorkbenchHost * m_Host = nullptr;
    std::vector<Field> m_Fields;
    std::map<std::string,Widget *> m_Groups;
    std::map<std::string,bool> m_GroupOpen;
    VScrollPanel * m_Scroll = nullptr;
    Widget * m_Content = nullptr;
    TextBox * m_Filter = nullptr;
    CheckBox * m_Advanced = nullptr;
    Label * m_Message = nullptr;
    std::function<void(std::shared_ptr<ToolContext>)> m_OnRun;
    int m_LabelWidth = 150;
    int m_EditWidth = 220;
    float m_Scale = 1.0f;
    bool m_KeepOpen = false;

    int S(int v) const { return (int)(v * m_Scale); }

    void UpdateVisibility()
    {
        std::string f = m_Filter != nullptr? m_Filter->value() : std::string();
        std::transform(f.begin(),f.end(),f.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
        bool adv = m_Advanced != nullptr && m_Advanced->checked();
        std::map<std::string,int> visible_in_group;
        for(Field & fl : m_Fields)
        {
            std::string hay = fl.param->name + " " + fl.param->Label() + " " + fl.param->description;
            std::transform(hay.begin(),hay.end(),hay.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
            bool match = f.empty() || hay.find(f) != std::string::npos;
            bool open = !f.empty() || m_GroupOpen[fl.group];
            bool vis = match && open && (adv || !fl.param->advanced || !f.empty());
            fl.row->setVisible(vis);
            if(match && (adv || !fl.param->advanced || !f.empty()))
            {
                visible_in_group[fl.group]++;
            }
        }
        for(auto & g : m_Groups)
        {
            g.second->setVisible(visible_in_group[g.first] > 0);
        }
        Relayout();
    }

    void Relayout()
    {
        if(screen() != nullptr && screen()->nvgContext() != nullptr)
        {
            m_Content->performLayout(screen()->nvgContext());
            m_Scroll->performLayout(screen()->nvgContext());
        }
    }

    void AddField(const ToolParam & p)
    {
        Field fl;
        fl.param = &p;
        fl.group = p.group.empty()? std::string("Parameters") : p.group;

        if(m_Groups.find(fl.group) == m_Groups.end())
        {
            Button * gb = new Button(m_Content,fl.group,ENTYPO_ICON_CHEVRON_DOWN);
            gb->setIconPosition(Button::IconPosition::Left);
            std::string gname = fl.group;
            //groups with many parameters (all options of a model) start closed, except the automatic setup
            int count = 0;
            for(const ToolParam & q : m_Tool.params)
            {
                if((q.group.empty()? std::string("Parameters") : q.group) == gname)
                {
                    count++;
                }
            }
            m_GroupOpen[gname] = count <= 12 || gname == "Automatic setup";
            gb->setIcon(m_GroupOpen[gname]? ENTYPO_ICON_CHEVRON_DOWN : ENTYPO_ICON_CHEVRON_RIGHT);
            gb->setCallback([this, gb, gname]()
            {
                m_GroupOpen[gname] = !m_GroupOpen[gname];
                gb->setIcon(m_GroupOpen[gname]? ENTYPO_ICON_CHEVRON_DOWN : ENTYPO_ICON_CHEVRON_RIGHT);
                UpdateVisibility();
            });
            m_Groups[gname] = gb;
        }

        Widget * row = WBRow(m_Content);
        fl.row = row;
        Label * l = new Label(row,p.Label() + (p.optional? "" : " *") + (p.unit.empty()? "" : " [" + p.unit + "]"));
        l->setFixedWidth(S(m_LabelWidth));
        l->setTooltip(p.description);

        int ew = S(m_EditWidth);
        int bw = S(28);

        auto text_editor = [&](int width) -> TextBox *
        {
            TextBox * tb = new TextBox(row,p.default_value);
            tb->setEditable(true);
            tb->setAlignment(TextBox::Alignment::Left);
            tb->setFixedWidth(width);
            tb->setTooltip(p.description);
            tb->setPlaceholder(p.optional? "(not set)" : "");
            return tb;
        };

        switch(p.type)
        {
            case ParamType::Bool:
            {
                CheckBox * cb = new CheckBox(row,"");
                cb->setChecked(p.default_value == "true" || p.default_value == "1");
                cb->setTooltip(p.description);
                fl.get = [cb](std::string & v){ v = cb->checked()? "true" : "false"; return true; };
                fl.set = [cb](const std::string & v){ cb->setChecked(v == "true" || v == "1"); };
                break;
            }
            case ParamType::Choice:
            {
                std::vector<std::string> items = p.choices;
                if(p.optional)
                {
                    items.insert(items.begin(),"");
                }
                ComboBox * cb = new ComboBox(row,items);
                cb->setFixedWidth(ew);
                cb->setTooltip(p.description);
                for(size_t i = 0; i < items.size(); i++)
                {
                    if(items[i] == p.default_value)
                    {
                        cb->setSelectedIndex((int)i);
                    }
                }
                fl.get = [cb, items](std::string & v)
                {
                    int i = cb->selectedIndex();
                    if(i < 0 || i >= (int)items.size() || items[i].empty())
                    {
                        return false;
                    }
                    v = items[i];
                    return true;
                };
                fl.set = [cb, items](const std::string & v)
                {
                    for(size_t i = 0; i < items.size(); i++)
                    {
                        if(items[i] == v)
                        {
                            cb->setSelectedIndex((int)i);
                        }
                    }
                };
                break;
            }
            case ParamType::Data:
            {
                std::vector<std::string> names;
                if(p.optional)
                {
                    names.push_back("");
                }
                const DataTypeInfo * dti = DataTypeRegistry::Get().FindByName(p.data_type);
                for(const auto & it : GetDataCatalog().Items())
                {
                    if(p.data_type.empty() || it->TypeName() == p.data_type || (dti != nullptr && it->Type() == dti->type))
                    {
                        names.push_back(it->Name());
                    }
                }
                if(names.empty())
                {
                    names.push_back("");
                }
                auto items = std::make_shared<std::vector<std::string>>(names);
                ComboBox * cb = new ComboBox(row,names);
                cb->setFixedWidth(ew - bw - 4);
                cb->setTooltip(p.description + (p.data_type.empty()? "" : " (" + p.data_type + ")"));
                if(!p.optional && names.size() > 0)
                {
                    cb->setSelectedIndex(0);
                }
                std::string ptype = p.data_type;
                WBIconButton(row,ENTYPO_ICON_FOLDER,"Load a file as data",[cb, items, ptype]()
                {
                    std::vector<std::string> files = openFileDialog({{"tif","GeoTIFF"},{"gpkg","GeoPackage"},{"shp","Shapefile"},{"geojson","GeoJSON"},{"csv","Table"},{"*","All files"}},false,false);
                    if(files.empty())
                    {
                        return;
                    }
                    std::shared_ptr<DataItem> item = GetDataCatalog().Load(files[0]);
                    if(!item)
                    {
                        return;
                    }
                    items->push_back(item->Name());
                    cb->setItems(*items);
                    cb->setSelectedIndex((int)items->size() - 1);
                })->setFixedWidth(bw);
                fl.get = [cb, items](std::string & v)
                {
                    int i = cb->selectedIndex();
                    if(i < 0 || i >= (int)items->size() || (*items)[i].empty())
                    {
                        return false;
                    }
                    v = (*items)[i];
                    return true;
                };
                fl.set = [cb, items](const std::string & v)
                {
                    for(size_t i = 0; i < items->size(); i++)
                    {
                        if((*items)[i] == v)
                        {
                            cb->setSelectedIndex((int)i);
                        }
                    }
                };
                break;
            }
            case ParamType::Region:
            {
                TextBox * tb = text_editor(ew - bw - 4);
                tb->setPlaceholder("west south east north");
                WorkbenchHost * host = m_Host;
                auto from_view = [tb, host]()
                {
                    BoundingBox b;
                    if(host != nullptr && host->view_region && host->view_region(b))
                    {
                        tb->setValue(WBRegionText(b));
                    }
                };
                WBIconButton(row,ENTYPO_ICON_MAP,"Take the area of the current map view",from_view)->setFixedWidth(bw);
                if(p.default_value.empty())
                {
                    from_view();
                }
                fl.get = [tb](std::string & v){ v = tb->value(); return !v.empty(); };
                fl.set = [tb](const std::string & v){ tb->setValue(v); };
                break;
            }
            case ParamType::File:
            case ParamType::SaveFile:
            case ParamType::Folder:
            {
                TextBox * tb = text_editor(ew - bw - 4);
                ParamType t = p.type;
                std::string filter = p.file_filter;
                WBIconButton(row,ENTYPO_ICON_FOLDER,t == ParamType::Folder? "Choose a folder" : "Choose a file",[tb, t, filter]()
                {
                    std::vector<std::string> res;
                    if(t == ParamType::Folder)
                    {
                        res = openFolderDialog(false,false);
                    }else
                    {
                        std::vector<std::pair<std::string,std::string>> types;
                        std::string f = filter;
                        size_t pos = 0;
                        while(!f.empty() && pos <= f.size())
                        {
                            size_t e = f.find(';',pos);
                            std::string ext = f.substr(pos,e == std::string::npos? std::string::npos : e - pos);
                            if(!ext.empty())
                            {
                                types.push_back({ext,ext + " file"});
                            }
                            if(e == std::string::npos)
                            {
                                break;
                            }
                            pos = e + 1;
                        }
                        types.push_back({"*","All files"});
                        res = openFileDialog(types,t == ParamType::SaveFile,false);
                    }
                    if(!res.empty())
                    {
                        tb->setValue(res[0]);
                    }
                })->setFixedWidth(bw);
                fl.get = [tb](std::string & v){ v = tb->value(); return !v.empty(); };
                fl.set = [tb](const std::string & v){ tb->setValue(v); };
                break;
            }
            default:
            {
                TextBox * tb = text_editor(ew);
                if(p.type == ParamType::Number || p.type == ParamType::Integer)
                {
                    tb->setAlignment(TextBox::Alignment::Right);
                }
                fl.get = [tb](std::string & v){ v = tb->value(); return !v.empty(); };
                fl.set = [tb](const std::string & v){ tb->setValue(v); };
                break;
            }
        }
        m_Fields.push_back(fl);
    }

    bool Collect(ToolArgs & args, std::string & err)
    {
        for(Field & fl : m_Fields)
        {
            std::string v;
            if(!fl.get(v))
            {
                continue;
            }
            if(fl.param->type == ParamType::Region)
            {
                BoundingBox b;
                if(!WBRegionFromText(v,b))
                {
                    err = fl.param->Label() + ": four numbers (west south east north)";
                    return false;
                }
                args.Set(fl.param->name,b);
            }else
            {
                args.Set(fl.param->name,v);
            }
        }
        err = m_Tool.Validate(args);
        return err.empty();
    }

public:

    ToolFormWindow(Widget * parent, const ToolInfo & tool, WorkbenchHost * host, std::function<void(std::shared_ptr<ToolContext>)> on_run, const std::string & run_caption = "Run")
        : Window(parent,tool.name), m_Tool(tool), m_Host(host), m_OnRun(on_run)
    {
        m_Scale = (host != nullptr && host->ui_scale)? std::max(0.5f,host->ui_scale()) : 1.0f;
        int width = S(m_LabelWidth + m_EditWidth + 40);
        setFixedWidth(width);
        setLayout(new BoxLayout(Orientation::Vertical,Alignment::Fill,S(8),S(5)));

        Label * cat = new Label(this,m_Tool.category + "  (" + m_Tool.origin + ")","sans");
        cat->setColor(Color(170,190,220,255));
        if(!m_Tool.description.empty())
        {
            Label * d = new Label(this,m_Tool.description);
            d->setFixedWidth(width - S(20));
        }

        bool many = m_Tool.params.size() > 12;
        bool has_adv = false;
        for(const ToolParam & p : m_Tool.params)
        {
            has_adv = has_adv || p.advanced;
        }
        if(many || has_adv)
        {
            Widget * top = WBRow(this);
            if(many)
            {
                m_Filter = new TextBox(top,"");
                m_Filter->setEditable(true);
                m_Filter->setPlaceholder("find a parameter");
                m_Filter->setAlignment(TextBox::Alignment::Left);
                m_Filter->setFixedWidth(S(200));
                m_Filter->setCallback([this](const std::string &){ UpdateVisibility(); return true; });
            }
            if(has_adv)
            {
                m_Advanced = new CheckBox(top,"advanced",[this](bool){ UpdateVisibility(); });
            }
        }

        m_Scroll = new VScrollPanel(this);
        m_Content = new Widget(m_Scroll);
        m_Content->setLayout(new BoxLayout(Orientation::Vertical,Alignment::Fill,0,S(3)));
        for(const ToolParam & p : m_Tool.params)
        {
            AddField(p);
        }
        if(m_Tool.params.empty())
        {
            new Label(m_Content,"This tool has no parameters.");
        }

        m_Message = new Label(this,"");
        m_Message->setColor(Color(255,160,120,255));
        m_Message->setFixedWidth(width - S(20));

        Widget * buttons = new Widget(this);
        buttons->setLayout(new BoxLayout(Orientation::Horizontal,Alignment::Middle,0,S(6)));
        Button * run = new Button(buttons,run_caption,ENTYPO_ICON_CONTROLLER_PLAY);
        run->setBackgroundColor(Color(40,110,190,255));
        run->setCallback([this]()
        {
            auto ctx = std::make_shared<ToolContext>();
            std::string err;
            if(!Collect(ctx->args,err))
            {
                m_Message->setCaption(err);
                Relayout();
                return;
            }
            if(m_OnRun)
            {
                m_OnRun(ctx);
            }
            if(!m_KeepOpen)
            {
                dispose();
            }else
            {
                m_Message->setCaption("Started");
            }
        });
        CheckBox * keep = new CheckBox(buttons,"keep open",[this](bool v){ m_KeepOpen = v; });
        keep->setTooltip("Keep the form open to run the tool again with other values");
        Button * close = new Button(buttons,"Close",ENTYPO_ICON_CROSS);
        close->setCallback([this](){ dispose(); });

        //height: the parameters up to 60% of the screen
        int max_h = S(420);
        if(parent != nullptr && parent->screen() != nullptr)
        {
            max_h = std::max(S(200),(int)(parent->screen()->height() * 0.6));
        }
        int rows = 0;
        for(const ToolParam & p : m_Tool.params)
        {
            if(!p.advanced)
            {
                rows++;
            }
        }
        int content_h = std::max(S(40),(int)((rows + (int)m_Groups.size()) * S(26)));
        m_Scroll->setFixedHeight(std::min(max_h,content_h));
        m_Scroll->setFixedWidth(width - S(16));

        UpdateVisibility();
        if(screen() != nullptr && screen()->nvgContext() != nullptr)
        {
            performLayout(screen()->nvgContext());
        }
        center();
        requestFocus();
    }

    // set a value in the form (for example an area or a dataset)
    void SetValue(const std::string & name, const std::string & value)
    {
        for(Field & fl : m_Fields)
        {
            if(fl.param->name == name)
            {
                fl.set(value);
            }
        }
    }
};

// opens the form of a tool, running it in the background with ToolRunManager when started
inline ToolFormWindow * OpenToolForm(Screen * screen, const std::string & tool_id, WorkbenchHost * host, std::function<void(std::shared_ptr<ToolRun>)> started = nullptr)
{
    const ToolInfo * info = GetToolRegistry().Find(tool_id);
    if(info == nullptr || screen == nullptr)
    {
        return nullptr;
    }
    std::string id = tool_id;
    return new ToolFormWindow(screen,*info,host,[id, started](std::shared_ptr<ToolContext> ctx)
    {
        std::shared_ptr<ToolRun> run = GetToolRunManager().Start(id,ctx);
        if(started)
        {
            started(run);
        }
    });
}

// a window with a text (information about data, a log)
inline Window * WBTextWindow(Screen * screen, const std::string & title, const std::string & text, float scale)
{
    Window * w = new Window(screen,title);
    w->setLayout(new BoxLayout(Orientation::Vertical,Alignment::Fill,(int)(8*scale),(int)(5*scale)));
    VScrollPanel * sp = new VScrollPanel(w);
    Widget * c = new Widget(sp);
    c->setLayout(new BoxLayout(Orientation::Vertical,Alignment::Fill,0,0));
    std::istringstream is(text);
    std::string line;
    int n = 0;
    while(std::getline(is,line) && n < 2000)
    {
        Label * l = new Label(c,line.empty()? std::string(" ") : line);
        l->setFixedWidth((int)(460*scale));
        n++;
    }
    sp->setFixedHeight((int)(std::min(n * 18 + 10,420) * scale));
    sp->setFixedWidth((int)(480*scale));
    Button * b = new Button(w,"Close",ENTYPO_ICON_CROSS);
    b->setCallback([w](){ w->dispose(); });
    if(screen->nvgContext() != nullptr)
    {
        w->performLayout(screen->nvgContext());
    }
    w->center();
    w->requestFocus();
    return w;
}

// a small window asking for a text
inline Window * WBAskText(Screen * screen, const std::string & title, const std::string & label, const std::string & value, std::function<void(const std::string &)> done, float scale)
{
    Window * w = new Window(screen,title);
    w->setModal(true);
    w->setLayout(new BoxLayout(Orientation::Vertical,Alignment::Fill,(int)(10*scale),(int)(6*scale)));
    new Label(w,label);
    TextBox * tb = new TextBox(w,value);
    tb->setEditable(true);
    tb->setAlignment(TextBox::Alignment::Left);
    tb->setFixedWidth((int)(300*scale));
    Widget * row = WBRow(w);
    Button * ok = new Button(row,"OK",ENTYPO_ICON_CHECK);
    ok->setCallback([w, tb, done](){ std::string v = tb->value(); w->dispose(); if(done) done(v); });
    Button * cancel = new Button(row,"Cancel",ENTYPO_ICON_CROSS);
    cancel->setCallback([w](){ w->dispose(); });
    if(screen->nvgContext() != nullptr)
    {
        w->performLayout(screen->nvgContext());
    }
    w->center();
    w->requestFocus();
    return w;
}

// --- toolbox ------------------------------------------------------------------------------------------------------------

class ToolboxPanel : public WBStack
{
    WorkbenchHost * m_Host = nullptr;
    TextBox * m_Search = nullptr;
    VScrollPanel * m_Scroll = nullptr;
    Widget * m_List = nullptr;
    Label * m_Count = nullptr;
    std::set<std::string> m_Open;
    size_t m_Version = (size_t)-1;
    bool m_Rebuild = true;
    std::string m_LastQuery;
    std::function<void(std::shared_ptr<ToolRun>)> m_Started;

public:
    ToolboxPanel(Widget * parent, WorkbenchHost * host, std::function<void(std::shared_ptr<ToolRun>)> started) : WBStack(parent), m_Host(host), m_Started(started)
    {
        Widget * top = WBRow(this);
        Label * icon = new Label(top,utf8(ENTYPO_ICON_MAGNIFYING_GLASS).data(),"icons");
        icon->setColor(Color(170,170,170,255));
        m_Search = new TextBox(top,"");
        m_Search->setEditable(true);
        m_Search->setAlignment(TextBox::Alignment::Left);
        m_Search->setPlaceholder("search tools (e.g. flood, slope, wind)");
        m_Search->setFixedWidth(220);
        m_Search->setCallback([this](const std::string &){ m_Rebuild = true; return true; });
        m_Count = new Label(this,"");
        m_Count->setColor(Color(160,160,160,255));
        m_Scroll = new VScrollPanel(this);
        m_List = new Widget(m_Scroll);
        m_List->setLayout(new BoxLayout(Orientation::Vertical,Alignment::Fill,0,1));
        SetStretch(m_Scroll);
        m_Open.insert("AutoHazard");
    }

    void SetSearchWidth(int w)
    {
        m_Search->setFixedWidth(std::max(60,w));
    }

    void Rebuild()
    {
        std::string q = m_Search->value();
        std::vector<const ToolInfo *> tools = q.empty()? GetToolRegistry().All() : GetToolRegistry().Search(q);
        std::sort(tools.begin(),tools.end(),[](const ToolInfo * a, const ToolInfo * b)
        {
            if(a->category != b->category)
            {
                return a->category < b->category;
            }
            return a->name < b->name;
        });
        WBClearChildren(m_List);
        m_Count->setCaption(std::to_string(tools.size()) + (q.empty()? " tools" : " tools found"));

        //tree of categories: the first level is a header that opens or closes, deeper levels are shown in the name
        std::string cur_top;
        bool open = false;
        for(const ToolInfo * t : tools)
        {
            std::string cat = t->category.empty()? std::string("Other") : t->category;
            std::string top = cat.substr(0,cat.find('/'));
            std::string sub = cat.find('/') != std::string::npos? cat.substr(cat.find('/') + 1) : std::string();
            if(top != cur_top)
            {
                cur_top = top;
                open = !q.empty() || m_Open.count(top) > 0;
                Button * h = new Button(m_List,top,open? ENTYPO_ICON_CHEVRON_DOWN : ENTYPO_ICON_CHEVRON_RIGHT);
                h->setIconPosition(Button::IconPosition::Left);
                h->setBackgroundColor(Color(60,70,90,255));
                std::string tp = top;
                h->setCallback([this, tp]()
                {
                    if(m_Open.count(tp) > 0)
                    {
                        m_Open.erase(tp);
                    }else
                    {
                        m_Open.insert(tp);
                    }
                    m_Rebuild = true;   //rebuilt in Update, not inside the callback of a button that is removed
                });
            }
            if(!open)
            {
                continue;
            }
            Button * b = new Button(m_List,(sub.empty()? "" : sub + ": ") + t->name,0);
            b->setTooltip(t->description + (t->origin.empty()? "" : "\n[" + t->origin + "]"));
            std::string id = t->id;
            b->setCallback([this, id]()
            {
                OpenToolForm(screen(),id,m_Host,m_Started);
            });
        }
        if(tools.empty())
        {
            new Label(m_List,"No tool found");
        }
        if(screen() != nullptr && screen()->nvgContext() != nullptr)
        {
            performLayout(screen()->nvgContext());
        }
    }

    void Update()
    {
        size_t v = GetToolRegistry().Version();
        if(v != m_Version || m_Rebuild)
        {
            m_Version = v;
            m_Rebuild = false;
            Rebuild();
        }
    }
};

// --- data catalog -------------------------------------------------------------------------------------------------------

class DataPanel : public WBStack
{
    WorkbenchHost * m_Host = nullptr;
    TextBox * m_Search = nullptr;
    VScrollPanel * m_Scroll = nullptr;
    Widget * m_List = nullptr;
    Label * m_Selected = nullptr;
    std::string m_SelectedName;
    size_t m_Version = (size_t)-1;
    bool m_Rebuild = true;
    std::set<std::string> m_Closed;
    std::string m_ProjectPath;

    float Scale() const { return (m_Host != nullptr && m_Host->ui_scale)? m_Host->ui_scale() : 1.0f; }

    std::shared_ptr<DataItem> Selected() const
    {
        return GetDataCatalog().Find(m_SelectedName);
    }

    void SaveAs()
    {
        std::shared_ptr<DataItem> item = Selected();
        if(!item)
        {
            return;
        }
        std::vector<DataFormat> formats = GetDataCatalog().Formats(item->Name());
        std::vector<std::pair<std::string,std::string>> types;
        for(const DataFormat & f : formats)
        {
            if(f.can_write && !f.extension.empty())
            {
                types.push_back({f.extension,f.name});
            }
        }
        if(types.empty())
        {
            types.push_back({"*","All files"});
        }
        std::vector<std::string> res = openFileDialog(types,true,false);
        if(res.empty())
        {
            return;
        }
        bool ok = GetDataCatalog().Save(item->Name(),res[0]);
        if(screen() != nullptr)
        {
            WBTextWindow(screen(),ok? "Saved" : "Not saved",ok? ("Saved " + item->Name() + " to " + res[0]) : ("Could not save " + item->Name() + " to " + res[0] + "\nCheck the extension (the format follows from it)."),Scale());
        }
    }

public:
    DataPanel(Widget * parent, WorkbenchHost * host) : WBStack(parent), m_Host(host)
    {
        Widget * bar = WBRow(this,2);
        WBIconButton(bar,ENTYPO_ICON_FOLDER,"Load files (rasters, vectors, tables, texts)",[this]()
        {
            std::vector<std::string> files = openFileDialog({{"tif","GeoTIFF"},{"gpkg","GeoPackage"},{"shp","Shapefile"},{"geojson","GeoJSON"},{"csv","Table"},{"txt","Text"},{"*","All files"}},false,true);
            for(const std::string & f : files)
            {
                std::shared_ptr<DataItem> item = GetDataCatalog().Load(f);
                if(item)
                {
                    m_SelectedName = item->Name();
                }
            }
        });
        WBIconButton(bar,ENTYPO_ICON_SAVE,"Save the project (all data and where it comes from)",[this]()
        {
            std::vector<std::string> res = openFileDialog({{"fhproj","FastHazard project"}},true,false);
            if(res.empty())
            {
                return;
            }
            std::string path = res[0];
            if(std::filesystem::path(path).extension().empty())
            {
                path += ".fhproj";
            }
            std::string err;
            bool ok = SaveProject(path,&err);
            m_ProjectPath = path;
            if(!ok && screen() != nullptr)
            {
                WBTextWindow(screen(),"Project not saved",err,Scale());
            }
        });
        WBIconButton(bar,ENTYPO_ICON_DOWNLOAD,"Open a project",[this]()
        {
            std::vector<std::string> res = openFileDialog({{"fhproj","FastHazard project"},{"json","Project (json)"}},false,false);
            if(res.empty())
            {
                return;
            }
            std::string err;
            if(!LoadProject(res[0],&err) && screen() != nullptr)
            {
                WBTextWindow(screen(),"Project not opened",err,Scale());
            }
        });
        new Label(bar,"  ");
        m_Search = new TextBox(bar,"");
        m_Search->setEditable(true);
        m_Search->setAlignment(TextBox::Alignment::Left);
        m_Search->setPlaceholder("search data");
        m_Search->setFixedWidth(140);
        m_Search->setCallback([this](const std::string &){ m_Rebuild = true; return true; });

        m_Scroll = new VScrollPanel(this);
        m_List = new Widget(m_Scroll);
        m_List->setLayout(new BoxLayout(Orientation::Vertical,Alignment::Fill,0,1));
        SetStretch(m_Scroll);

        m_Selected = new Label(this,"Nothing selected");
        m_Selected->setColor(Color(170,190,220,255));
        Widget * act = WBRow(this,2);
        WBIconButton(act,ENTYPO_ICON_MAP,"Show on the map",[this]()
        {
            std::shared_ptr<DataItem> item = Selected();
            if(item && m_Host != nullptr && m_Host->show_on_map)
            {
                m_Host->show_on_map(item);
            }
        });
        WBIconButton(act,ENTYPO_ICON_INFO,"Information and statistics",[this]()
        {
            std::shared_ptr<DataItem> item = Selected();
            if(!item || screen() == nullptr)
            {
                return;
            }
            std::string text = "Name: " + item->Name() + "\nType: " + item->TypeName() + " (" + DataKindName(item->Kind()) + ")\nCategory: " + item->Category();
            if(!item->Description().empty()) text += "\nDescription: " + item->Description();
            if(!item->Source().empty()) text += "\nSource: " + item->Source();
            for(const auto & m : item->Meta())
            {
                text += "\n" + m.first + ": " + m.second;
            }
            text += "\n\n" + GetDataCatalog().Describe(item);
            if(TextData * td = item->As<TextData>())
            {
                text += "\n\n" + td->text.substr(0,20000);
            }
            WBTextWindow(screen(),item->Name(),text,Scale());
        });
        WBIconButton(act,ENTYPO_ICON_EXPORT,"Save as (GeoTIFF, COG, GeoPackage, NetCDF, ... any GDAL format by extension)",[this](){ SaveAs(); });
        WBIconButton(act,ENTYPO_ICON_PENCIL,"Rename",[this]()
        {
            std::shared_ptr<DataItem> item = Selected();
            if(!item || screen() == nullptr)
            {
                return;
            }
            std::string old = item->Name();
            WBAskText(screen(),"Rename","New name for " + old,old,[this, old](const std::string & n)
            {
                if(!n.empty() && GetDataCatalog().Rename(old,n))
                {
                    m_SelectedName = n;
                }
            },Scale());
        });
        WBIconButton(act,ENTYPO_ICON_FOLDER,"Move to a category",[this]()
        {
            std::shared_ptr<DataItem> item = Selected();
            if(!item || screen() == nullptr)
            {
                return;
            }
            WBAskText(screen(),"Category","Category of " + item->Name() + " (levels separated by /)",item->Category(),[item](const std::string & c)
            {
                GetDataCatalog().Update(item,[c](DataItem & d){ d.SetCategory(c); });
            },Scale());
        });
        WBIconButton(act,ENTYPO_ICON_TRASH,"Remove from the catalog",[this]()
        {
            if(!m_SelectedName.empty())
            {
                GetDataCatalog().Remove(m_SelectedName);
                m_SelectedName.clear();
            }
        });
    }

    void SetSearchWidth(int w)
    {
        m_Search->setFixedWidth(std::max(60,w));
    }

    void Rebuild()
    {
        std::string q = m_Search->value();
        std::vector<std::shared_ptr<DataItem>> items = q.empty()? GetDataCatalog().Items() : GetDataCatalog().Search(q);
        std::stable_sort(items.begin(),items.end(),[](const std::shared_ptr<DataItem> & a, const std::shared_ptr<DataItem> & b)
        {
            return a->Category() < b->Category();
        });
        WBClearChildren(m_List);
        std::string cur;
        bool first = true;
        bool open = true;
        for(const auto & it : items)
        {
            std::string cat = it->Category().empty()? std::string("Other") : it->Category();
            if(first || cat != cur)
            {
                first = false;
                cur = cat;
                open = !q.empty() || m_Closed.count(cat) == 0;
                Button * h = new Button(m_List,cat,open? ENTYPO_ICON_CHEVRON_DOWN : ENTYPO_ICON_CHEVRON_RIGHT);
                h->setIconPosition(Button::IconPosition::Left);
                h->setBackgroundColor(Color(60,70,90,255));
                h->setCallback([this, cat]()
                {
                    if(m_Closed.count(cat) > 0)
                    {
                        m_Closed.erase(cat);
                    }else
                    {
                        m_Closed.insert(cat);
                    }
                    m_Rebuild = true;
                });
            }
            if(!open)
            {
                continue;
            }
            Button * b = new Button(m_List,it->Name() + (it->IsModified()? " *" : ""),WBKindIcon(it->Kind()));
            b->setIconPosition(Button::IconPosition::Left);
            b->setFlags(Button::ToggleButton);
            b->setPushed(it->Name() == m_SelectedName);
            b->setTooltip(it->TypeName() + (it->Description().empty()? "" : ": " + it->Description()) + (it->Source().empty()? "" : "\n" + it->Source()));
            std::string name = it->Name();
            b->setChangeCallback([this, name](bool)
            {
                m_SelectedName = name;
                m_Rebuild = true;
            });
        }
        if(items.empty())
        {
            new Label(m_List,q.empty()? "No data yet: load files, drop them on the window, or run a tool" : "Nothing found");
        }
        std::shared_ptr<DataItem> sel = Selected();
        m_Selected->setCaption(sel? (sel->Name() + "  (" + sel->TypeName() + ")") : std::string("Nothing selected"));
        if(screen() != nullptr && screen()->nvgContext() != nullptr)
        {
            performLayout(screen()->nvgContext());
        }
    }

    void Update()
    {
        size_t v = GetDataCatalog().Version();
        if(v != m_Version || m_Rebuild)
        {
            m_Version = v;
            m_Rebuild = false;
            Rebuild();
        }
    }
};

// --- runs ---------------------------------------------------------------------------------------------------------------

class RunsPanel : public WBStack
{
    WorkbenchHost * m_Host = nullptr;
    VScrollPanel * m_RunScroll = nullptr;
    Widget * m_RunList = nullptr;
    VScrollPanel * m_LogScroll = nullptr;
    Widget * m_Log = nullptr;
    Label * m_LogTitle = nullptr;
    size_t m_SelectedRun = 0;
    size_t m_LogShown = 0;
    std::string m_StateKey;
    std::vector<std::pair<std::shared_ptr<ToolRun>,ProgressBar *>> m_Bars;
    std::vector<std::pair<std::shared_ptr<ToolRun>,Label *>> m_Labels;

    float Scale() const { return (m_Host != nullptr && m_Host->ui_scale)? m_Host->ui_scale() : 1.0f; }

public:
    RunsPanel(Widget * parent, WorkbenchHost * host) : WBStack(parent), m_Host(host)
    {
        Widget * bar = WBRow(this,2);
        WBIconButton(bar,ENTYPO_ICON_TRASH,"Clear the finished runs",[this](){ GetToolRunManager().ClearFinished(); m_SelectedRun = 0; },"clear finished");
        WBIconButton(bar,ENTYPO_ICON_CONTROLLER_STOP,"Cancel all runs",[](){ GetToolRunManager().CancelAll(); },"cancel all");
        m_RunScroll = new VScrollPanel(this);
        m_RunScroll->setFixedHeight(160);
        m_RunList = new Widget(m_RunScroll);
        m_RunList->setLayout(new BoxLayout(Orientation::Vertical,Alignment::Fill,0,2));
        m_LogTitle = new Label(this,"Log");
        m_LogTitle->setColor(Color(170,190,220,255));
        m_LogScroll = new VScrollPanel(this);
        m_Log = new Widget(m_LogScroll);
        m_Log->setLayout(new BoxLayout(Orientation::Vertical,Alignment::Fill,0,0));
        SetStretch(m_LogScroll);
    }

    void Select(size_t id)
    {
        m_SelectedRun = id;
        m_LogShown = 0;
        m_StateKey.clear();
        WBClearChildren(m_Log);
    }

    void Update()
    {
        std::vector<std::shared_ptr<ToolRun>> runs = GetToolRunManager().Runs();
        if(m_SelectedRun == 0 && !runs.empty())
        {
            Select(runs.back()->id);
        }

        //rebuild the list when runs are added, removed or change state, otherwise only update the bars
        std::string key;
        for(const auto & r : runs)
        {
            key += std::to_string(r->id) + ":" + std::to_string((int)r->State()) + (r->id == m_SelectedRun? "*" : "") + ";";
        }
        bool changed = false;
        if(key != m_StateKey)
        {
            m_StateKey = key;
            changed = true;
            WBClearChildren(m_RunList);
            m_Bars.clear();
            m_Labels.clear();
            for(auto it = runs.rbegin(); it != runs.rend(); ++it)
            {
                std::shared_ptr<ToolRun> r = *it;
                Widget * row = WBRow(m_RunList,3);
                ToolRunState st = r->State();
                int icon = st == ToolRunState::Running? ENTYPO_ICON_CYCLE : (st == ToolRunState::Done? ENTYPO_ICON_CHECK : ENTYPO_ICON_CROSS);
                Button * b = new Button(row,r->tool_name,icon);
                b->setIconPosition(Button::IconPosition::Left);
                b->setFlags(Button::ToggleButton);
                b->setPushed(r->id == m_SelectedRun);
                b->setFixedWidth(170);
                size_t id = r->id;
                b->setChangeCallback([this, id](bool){ Select(id); });
                if(st == ToolRunState::Running)
                {
                    ProgressBar * pb = new ProgressBar(row);
                    pb->setFixedWidth(60);
                    pb->setValue((float)(r->ctx->progress.load()));
                    m_Bars.push_back({r,pb});
                    WBIconButton(row,ENTYPO_ICON_CONTROLLER_STOP,"Cancel",[id](){ GetToolRunManager().Cancel(id); });
                }
                Label * l = new Label(row,"");
                m_Labels.push_back({r,l});
            }
            if(runs.empty())
            {
                new Label(m_RunList,"No runs yet, start a tool from the toolbox");
            }
        }
        for(auto & b : m_Bars)
        {
            b.second->setValue((float)(b.first->ctx->progress.load()));
        }
        for(auto & l : m_Labels)
        {
            ToolRunState st = l.first->State();
            std::string s = WBFormat(l.first->Elapsed(),3) + " s";
            if(st == ToolRunState::Failed)
            {
                s += " " + l.first->ctx->error;
            }else if(st == ToolRunState::Running)
            {
                s += " " + l.first->ctx->Status();
            }
            l.second->setCaption(s);
        }

        //new lines of the log of the selected run
        std::shared_ptr<ToolRun> sel;
        for(const auto & r : runs)
        {
            if(r->id == m_SelectedRun)
            {
                sel = r;
            }
        }
        if(sel)
        {
            m_LogTitle->setCaption("Log: " + sel->tool_name + " (" + std::string(sel->State() == ToolRunState::Running? "running" : sel->State() == ToolRunState::Done? "done" : sel->State() == ToolRunState::Cancelled? "cancelled" : "failed") + ")");
            std::vector<std::string> lines = sel->ctx->LogLines(m_LogShown);
            if(!lines.empty())
            {
                changed = true;
                m_LogShown += lines.size();
                for(const std::string & line : lines)
                {
                    new Label(m_Log,line.empty()? std::string(" ") : line);
                }
                //keep the log short in the widget
                while(m_Log->childCount() > 400)
                {
                    m_Log->removeChild(0);
                }
                if(sel->State() != ToolRunState::Running && !sel->ctx->error.empty())
                {
                    Label * e = new Label(m_Log,"Error: " + sel->ctx->error);
                    e->setColor(Color(255,140,120,255));
                }
                m_LogScroll->setScroll(1.0f);
            }
        }
        if(changed && screen() != nullptr && screen()->nvgContext() != nullptr)
        {
            performLayout(screen()->nvgContext());
        }
    }
};

// --- simulation ---------------------------------------------------------------------------------------------------------

class SimulationPanel : public WBStack
{
    WorkbenchHost * m_Host = nullptr;
    std::unique_ptr<SimulationRunner> m_Runner;
    ComboBox * m_Type = nullptr;
    std::vector<std::string> m_TypeIds;
    Button * m_Play = nullptr;
    Label * m_State = nullptr;
    ProgressBar * m_Progress = nullptr;
    ComboBox * m_Show = nullptr;
    std::vector<std::string> m_ShowNames;
    int m_ShowIndex = 0;
    int m_ShownIndex = -1;
    Widget * m_Stats = nullptr;
    VScrollPanel * m_LogScroll = nullptr;
    Widget * m_Log = nullptr;
    size_t m_LogShown = 0;
    size_t m_SnapVersion = 0;
    size_t m_TypesVersion = (size_t)-1;
    std::shared_ptr<ToolContext> m_Ctx;
    bool m_NewLayer = true;
    double m_LastStats = 0.0;

    float Scale() const { return (m_Host != nullptr && m_Host->ui_scale)? m_Host->ui_scale() : 1.0f; }

    void RefreshTypes()
    {
        m_TypeIds.clear();
        std::vector<std::string> names;
        for(const SimulationType & t : GetSimulationTypes())
        {
            m_TypeIds.push_back(t.tool.id);
            names.push_back(t.tool.name);
        }
        if(names.empty())
        {
            names.push_back("(no simulations)");
        }
        m_Type->setItems(names);
        m_Type->setSelectedIndex(0);
    }

    void SetUp()
    {
        int i = m_Type->selectedIndex();
        if(i < 0 || i >= (int)m_TypeIds.size() || screen() == nullptr)
        {
            return;
        }
        const SimulationType * type = FindSimulationType(m_TypeIds[i]);
        if(type == nullptr)
        {
            return;
        }
        std::string id = type->tool.id;
        new ToolFormWindow(screen(),type->tool,m_Host,[this, id](std::shared_ptr<ToolContext> ctx)
        {
            Start(id,ctx);
        },"Start");
    }

public:
    SimulationPanel(Widget * parent, WorkbenchHost * host) : WBStack(parent), m_Host(host)
    {
        m_Runner.reset(new SimulationRunner());

        Widget * r1 = WBRow(this,3);
        m_Type = new ComboBox(r1,{"(no simulations)"});
        m_Type->setFixedWidth(200);
        WBIconButton(r1,ENTYPO_ICON_TOOLS,"Set up and start a new simulation",[this](){ SetUp(); },"set up");

        Widget * r2 = WBRow(this,3);
        m_Play = WBIconButton(r2,ENTYPO_ICON_CONTROLLER_PLAY,"Play / pause",[this]()
        {
            if(m_Runner->GetState() == SimulationRunner::State::Running)
            {
                m_Runner->Pause();
            }else
            {
                m_Runner->Play();
            }
        });
        WBIconButton(r2,ENTYPO_ICON_CONTROLLER_NEXT,"One step (when paused)",[this](){ m_Runner->StepOnce(); });
        WBIconButton(r2,ENTYPO_ICON_CONTROLLER_STOP,"Stop, the results so far are added as data",[this](){ m_Runner->Stop(); });
        new Label(r2," speed");
        Slider * sl = new Slider(r2);
        sl->setFixedWidth(90);
        sl->setValue(1.0f);
        sl->setTooltip("Slow down the simulation to follow it (right: as fast as possible)");
        sl->setCallback([this](float v)
        {
            //right is full speed, left waits up to 2 seconds after each step
            m_Runner->SetDelay(v >= 0.99f? 0.0 : (1.0 - v) * 2.0);
        });

        m_State = new Label(this,"No simulation");
        m_State->setColor(Color(170,190,220,255));
        m_Progress = new ProgressBar(this);

        Widget * r3 = WBRow(this,3);
        new Label(r3,"Show");
        m_Show = new ComboBox(r3,{"Water height"});
        m_Show->setFixedWidth(170);
        m_Show->setCallback([this](int i){ m_ShowIndex = i; m_NewLayer = true; m_SnapVersion = 0; });
        WBIconButton(r3,ENTYPO_ICON_CROSS,"Remove the live layer from the map",[this]()
        {
            if(m_Host != nullptr && m_Host->remove_live_map)
            {
                m_Host->remove_live_map();
            }
            m_NewLayer = true;
            m_ShownIndex = -1;
        });

        m_Stats = new Widget(this);
        m_Stats->setLayout(new BoxLayout(Orientation::Vertical,Alignment::Fill,0,1));

        m_LogScroll = new VScrollPanel(this);
        m_Log = new Widget(m_LogScroll);
        m_Log->setLayout(new BoxLayout(Orientation::Vertical,Alignment::Fill,0,0));
        SetStretch(m_LogScroll);
    }

    ~SimulationPanel()
    {
        if(m_Runner)
        {
            m_Runner->Stop();
        }
    }

    bool Start(const std::string & type_id, std::shared_ptr<ToolContext> ctx)
    {
        if(m_Host != nullptr && m_Host->remove_live_map)
        {
            m_Host->remove_live_map();
        }
        m_Runner.reset(new SimulationRunner());
        m_Ctx = ctx;
        m_LogShown = 0;
        m_SnapVersion = 0;
        m_NewLayer = true;
        m_ShownIndex = -1;
        WBClearChildren(m_Log);
        bool ok = m_Runner->Start(type_id,ctx,true);
        if(!ok && screen() != nullptr)
        {
            WBTextWindow(screen(),"Simulation not started",ctx->error,Scale());
        }
        return ok;
    }

    SimulationRunner & Runner() { return *m_Runner; }

    void Update()
    {
        if(GetToolRegistry().Version() != m_TypesVersion)
        {
            m_TypesVersion = GetToolRegistry().Version();
            RefreshTypes();
        }

        SimulationRunner::State st = m_Runner->GetState();
        m_Play->setIcon(st == SimulationRunner::State::Running? ENTYPO_ICON_CONTROLLER_PAUS : ENTYPO_ICON_CONTROLLER_PLAY);
        bool layout = false;

        if(m_Ctx)
        {
            std::string s = std::string(SimulationStateName(st)) + ", " + std::to_string(m_Runner->Steps()) + " steps, " + WBFormat(m_Runner->StepSeconds(),2) + " s per step";
            if(st == SimulationRunner::State::Failed)
            {
                s = "Failed: " + m_Ctx->error;
            }
            m_State->setCaption(s);
            m_Progress->setValue((float)(m_Ctx->progress.load()));

            std::vector<std::string> lines = m_Ctx->LogLines(m_LogShown);
            if(!lines.empty())
            {
                m_LogShown += lines.size();
                for(const std::string & l : lines)
                {
                    new Label(m_Log,l);
                }
                while(m_Log->childCount() > 200)
                {
                    m_Log->removeChild(0);
                }
                layout = true;
            }
        }

        size_t v = m_Runner->SnapshotVersion();
        if(v != m_SnapVersion && v > 0)
        {
            m_SnapVersion = v;
            SimulationSnapshot snap = m_Runner->Snapshot();
            if(snap.names != m_ShowNames)
            {
                m_ShowNames = snap.names;
                m_Show->setItems(m_ShowNames.empty()? std::vector<std::string>{"(none)"} : m_ShowNames);
                m_ShowIndex = std::min(m_ShowIndex,std::max(0,(int)m_ShowNames.size() - 1));
                m_Show->setSelectedIndex(m_ShowIndex);
            }
            if(m_ShowIndex >= 0 && m_ShowIndex < (int)snap.maps.size() && m_Host != nullptr && m_Host->show_live_map)
            {
                bool is_new = m_NewLayer || m_ShownIndex != m_ShowIndex;
                m_Host->show_live_map(snap.maps[m_ShowIndex].get(),"Live: " + snap.names[m_ShowIndex] + (snap.units[m_ShowIndex].empty()? "" : " (" + snap.units[m_ShowIndex] + ")"),is_new);
                m_NewLayer = false;
                m_ShownIndex = m_ShowIndex;
            }

            WBClearChildren(m_Stats);
            for(const auto & kv : snap.stats)
            {
                Widget * row = WBRow(m_Stats,4);
                Label * k = new Label(row,kv.first);
                k->setFixedWidth(140);
                k->setColor(Color(160,160,160,255));
                new Label(row,kv.second);
            }
            layout = true;
        }
        if(layout && screen() != nullptr && screen()->nvgContext() != nullptr)
        {
            performLayout(screen()->nvgContext());
            m_LogScroll->setScroll(1.0f);
        }
    }
};

// --- start window -------------------------------------------------------------------------------------------------------

class StartWindow : public Window
{
public:
    StartWindow(Screen * screen, WorkbenchHost * host, std::function<void(const std::string &)> action, float scale) : Window(screen,"Welcome to FastHazard")
    {
        auto S = [scale](int v){ return (int)(v*scale); };
        setLayout(new BoxLayout(Orientation::Vertical,Alignment::Fill,S(14),S(8)));
        Label * t = new Label(this,"Natural hazard modelling on the map","sans-bold");
        t->setFontSize(S(18));
        Label * d = new Label(this,"Navigate the map to your area of interest, then choose what to do. Everything can also be done with the scripting console and the toolbox.");
        d->setFixedWidth(S(380));

        struct Entry { int icon; std::string caption; std::string tip; std::string action; };
        std::vector<Entry> entries = {
            {ENTYPO_ICON_FLASH,"Automatic hazard for the map view","Downloads all inputs and runs a hazard model (flood, landslide, wind, heat, ...) for the area you see","autohazard"},
            {ENTYPO_ICON_WATER,"Dynamic flood simulation","Watch the water flow over the terrain, step by step","simulation"},
            {ENTYPO_ICON_FOLDER,"Open data","Rasters, vectors and tables in any format GDAL reads","open"},
            {ENTYPO_ICON_TOOLS,"Toolbox","All tools, models and script functions by category","toolbox"},
            {ENTYPO_ICON_CODE,"Script","Write and run scripts with all tools","script"},
            {ENTYPO_ICON_DOWNLOAD,"Open project","Continue with a saved project","project"}
        };
        for(const Entry & e : entries)
        {
            Button * b = new Button(this,e.caption,e.icon);
            b->setIconPosition(Button::IconPosition::Left);
            b->setTooltip(e.tip);
            b->setFixedHeight(S(30));
            std::string a = e.action;
            b->setCallback([this, action, a]()
            {
                dispose();
                if(action)
                {
                    action(a);
                }
            });
        }
        Button * close = new Button(this,"Close",ENTYPO_ICON_CROSS);
        close->setCallback([this](){ dispose(); });
        if(screen->nvgContext() != nullptr)
        {
            performLayout(screen->nvgContext());
        }
        center();
    }
};

// choose one of the automatic hazard tools, then open its form with the current map view as the area
class AutoHazardChooser : public Window
{
public:
    AutoHazardChooser(Screen * screen, WorkbenchHost * host, std::function<void(std::shared_ptr<ToolRun>)> started, float scale) : Window(screen,"Automatic hazard")
    {
        auto S = [scale](int v){ return (int)(v*scale); };
        setLayout(new BoxLayout(Orientation::Vertical,Alignment::Fill,S(12),S(6)));
        Label * d = new Label(this,"All inputs are downloaded and prepared for the area of the map view. Choose the hazard:");
        d->setFixedWidth(S(320));
        std::vector<const ToolInfo *> tools;
        for(const ToolInfo * t : GetToolRegistry().All())
        {
            if(t->category == "AutoHazard")
            {
                tools.push_back(t);
            }
        }
        std::sort(tools.begin(),tools.end(),[](const ToolInfo * a, const ToolInfo * b){ return a->name < b->name; });
        Widget * grid = new Widget(this);
        grid->setLayout(new GridLayout(Orientation::Horizontal,2,Alignment::Fill,0,S(4)));
        for(const ToolInfo * t : tools)
        {
            std::string name = t->name;
            size_t c = name.find(": ");
            Button * b = new Button(grid,c != std::string::npos? name.substr(c + 2) : name);
            b->setTooltip(t->description);
            b->setFixedWidth(S(150));
            std::string id = t->id;
            b->setCallback([this, screen, id, host, started]()
            {
                dispose();
                OpenToolForm(screen,id,host,started);
            });
        }
        if(tools.empty())
        {
            new Label(this,"No hazard models found.");
        }
        Button * close = new Button(this,"Cancel",ENTYPO_ICON_CROSS);
        close->setCallback([this](){ dispose(); });
        if(screen->nvgContext() != nullptr)
        {
            performLayout(screen->nvgContext());
        }
        center();
        requestFocus();
    }
};

// --- the workbench: all panels in tabs --------------------------------------------------------------------------------

class Workbench
{
public:
    WorkbenchHost host;
    ToolboxPanel * toolbox = nullptr;
    DataPanel * data = nullptr;
    RunsPanel * runs = nullptr;
    SimulationPanel * simulation = nullptr;
    TabWidget * tabs = nullptr;
    int tab_toolbox = -1;
    int tab_data = -1;
    int tab_runs = -1;
    int tab_simulation = -1;
    std::chrono::steady_clock::time_point last_update = std::chrono::steady_clock::now();

    // adds the panels as tabs of a tab widget
    void Create(TabWidget * tw)
    {
        tabs = tw;
        auto started = [this](std::shared_ptr<ToolRun> run)
        {
            if(runs != nullptr && run)
            {
                runs->Select(run->id);
            }
        };
        Widget * t1 = tw->createTab("Toolbox");
        tab_toolbox = tw->tabCount() - 1;
        toolbox = new ToolboxPanel(t1,&host,started);
        Widget * t2 = tw->createTab("Data");
        tab_data = tw->tabCount() - 1;
        data = new DataPanel(t2,&host);
        Widget * t3 = tw->createTab("Runs");
        tab_runs = tw->tabCount() - 1;
        runs = new RunsPanel(t3,&host);
        Widget * t4 = tw->createTab("Simulation");
        tab_simulation = tw->tabCount() - 1;
        simulation = new SimulationPanel(t4,&host);
    }

    // size of the panels (the tab widget does not lay out its pages)
    void SetPanelSize(const Vector2i & s)
    {
        for(WBStack * p : std::vector<WBStack *>{toolbox,data,runs,simulation})
        {
            if(p != nullptr)
            {
                p->setPosition(Vector2i(0,0));
                p->setFixedSize(s);
                p->setSize(s);
                if(p->screen() != nullptr && p->screen()->nvgContext() != nullptr)
                {
                    p->performLayout(p->screen()->nvgContext());
                }
            }
        }
        if(toolbox != nullptr)
        {
            toolbox->SetSearchWidth(s.x() - 40);
        }
        if(data != nullptr)
        {
            data->SetSearchWidth(s.x() - 130);
        }
    }

    void ShowTab(int i)
    {
        if(tabs != nullptr && i >= 0 && i < tabs->tabCount())
        {
            tabs->setActiveTab(i);
        }
    }

    // called every frame, updates the panels a few times per second
    void Update()
    {
        auto now = std::chrono::steady_clock::now();
        if(std::chrono::duration<double>(now - last_update).count() < 0.2)
        {
            return;
        }
        last_update = now;
        if(toolbox != nullptr) toolbox->Update();
        if(data != nullptr) data->Update();
        if(runs != nullptr) runs->Update();
        if(simulation != nullptr) simulation->Update();
    }

    void StartRun(std::shared_ptr<ToolRun> run)
    {
        if(runs != nullptr && run)
        {
            runs->Select(run->id);
            ShowTab(tab_runs);
        }
    }
};

} // namespace nanogui

#endif // FF_HAS_VISUAL
#endif // WORKBENCH_H
