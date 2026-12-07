/**********************************************************************
*  JsonMenuWidget.hpp                                                *
*  ------------------------------------------------------------------*
*  Lightweight NanoGUI editor for Serializable objects               *
*                                                                     *
*     •  Scrollable, draggable, resizable window                     *
*     •  Imports / exports full JSON                                 *
*     •  Mutex‑safe, change‑callback hook                            *
*     •  Supported field types                                       *
*          bool                         → CheckBox                   *
*          int / float / double         → Numeric TextBox            *
*          string                       → TextBox                    *
*          path                         → TextBox + file‑dialog      *
*          Interval                     → 2× TextBox (Min/Max)       *
*          vector<double> / vector<string> → ListWidget editor       *
*          object / unknown             → Recursively expanded       *
*********************************************************************/

#ifndef JSON_MENU_WIDGET_HPP
#define JSON_MENU_WIDGET_HPP

#include <nanogui/nanogui.h>
#include "../../util/serialization.h"
#include "listwidget.h"          // your scrollable list widget
#include "nanogui/messagedialog.h"
#include "gradienteditor.h"
#include "../../util/textnumber.h"
/* Small helpers --------------------------------------------------- */
static std::string indent(int d) { return std::string(d * 12, ' '); }

struct ScopedLock {
    std::mutex* m;
    ScopedLock(std::mutex* p) : m(p) { if (m) m->lock(); }
    ~ScopedLock()                     { if (m) m->unlock(); }
};

/* Build a JSON patch object from a “path” vector plus newValue. */
inline nlohmann::json makePatch(const std::vector<std::string>& path,
                                const nlohmann::json& newVal)
{
    nlohmann::json j, *cur = &j;
    for (size_t i = 0; i < path.size(); ++i)
        cur = &((*cur)[path[i]]);
    *cur = newVal;
    return j;
}

/*==================================================================*/
/*           JsonMenuWidget                                         */
/*==================================================================*/
class JsonMenuWidget : public nanogui::Window {
public:
    using ChangedCB = std::function<void(std::string)>;

    /* Quick modal helper */
    static JsonMenuWidget* popup(nanogui::Screen* scr, SerializableBase* o,
                                 std::mutex* mtx = nullptr,
                                 bool takeOwnership = false,
                                 ChangedCB cb = [](std::string){})
    { return new JsonMenuWidget(scr, o, mtx, takeOwnership, std::move(cb), true); }

    /* Constructor */
    inline JsonMenuWidget(nanogui::Screen* scr, SerializableBase* o,
                   std::mutex* mtx = nullptr, bool own = false,
                   ChangedCB cb = {}, bool modal = false)
      : nanogui::Window(scr, "JSON Inspector")
      , m_obj(o), m_mutex(mtx), m_own(own), m_changed(std::move(cb))
    {
        /* Window cosmetics */
        setLayout(new nanogui::BoxLayout(nanogui::Orientation::Vertical));
        //setResizable(true);
        if (modal)
        {
            setModal(true);
        }
        setCloseAble(true);
        setResizeAble(true);
        setCallbackClose([this]()
        {


        });

        /* Scrollable body -------------------------------------- */
        m_scroll = new nanogui::VScrollPanel(this);
        m_scroll->setFixedHeight(300);
        m_body = new nanogui::Widget(m_scroll);
        m_body->setLayout(new nanogui::GroupLayout(2, 4, 2, 2));

        /* Build all field widgets */
        buildFields({}, o->GetTemplate(), o->GetJson(), /*depth*/0);

        /* Import / Export buttons */
        addImportExportButtons();

        SetCallbackUserResize([this](const nanogui::Vector2i &size)
        {
            m_scroll->setFixedSize(this->GetSizeForMainWidget() - nanogui::Vector2i(0,mRow->size().y()));

        });

        /* Clamp inside screen & layout */
        clampInside(); scr->performLayout();
    }

    virtual ~JsonMenuWidget() override;

private:
/*----------------------------------------------------------------------*/
    struct Field {                 // Keeps a pair of lambdas per widget
        std::function<void()> pull;  // object ➜ GUI
        std::function<void()> push;  // GUI    ➜ object
    };
    std::vector<Field>   m_fields;

    Ref<nanogui::Widget> mRow;
    Ref<nanogui::VScrollPanel> m_scroll;
    SerializableBase*        m_obj;
    std::mutex*          m_mutex;
    bool                 m_own;
    ChangedCB            m_changed;
    Ref<nanogui::Widget>     m_body;

/* =========================  helpers  ================================ */
    inline void emitChange(std::string name) { if (m_changed) m_changed(name); }

    /* Clamp window into visible screen area */
    inline void clampInside() {
        Eigen::Vector2i p = position(), s = size(), ss = screen()->size();
        p.x() = std::clamp(p.x(), 0, ss.x() - s.x());
        p.y() = std::clamp(p.y(), 0, ss.y() - s.y());
        setPosition(p);
    }

    /* Full rebuild (called after JSON import) */
    inline void rebuildBody() {
        while (!m_body->children().empty())
            m_body->removeChild(m_body->children().back());
        m_fields.clear();
        buildFields({}, m_obj->GetTemplate(), m_obj->GetJson(), 0);
        screen()->performLayout();
        clampInside();
    }

/* ===================  recursive builder ============================ */
    /**
     *  @param path  JSON path of keys leading to the current object
     *  @param tmpl  Template JSON describing the current object
     *  @param cur   Current value JSON
     *  @param depth Indentation depth (0 = root)
     */
    void buildFields(std::vector<std::string> path,
                     const nlohmann::json& tmpl,
                     const nlohmann::json& cur,
                     int depth)
    {
        for (auto& [key, meta] : tmpl.items()) {
            auto  subPath  = path;
            subPath.push_back(key);
            try
            {

                const std::string type = meta["type"];
                const nlohmann::json& val = cur.value(key, meta["default"]);

                /* ---------- Explicit object: recurse ---------------- */
                if (type == "object") {
                    m_body->add<nanogui::Label>(indent(depth) + key, "sans-bold");
                    buildFields(subPath, meta, val, depth + 1);
                    continue;
                }

                /* ---------- All other types handled in a single ladder */
                addLeaf(subPath, key, type, meta, val, depth);
            }catch(...)
            {
                std::cout << "error in constructing fields for json editor widget" << key << " : " <<  meta<<std::endl;
            }
        }
    }

/* ===================  leaf widget creator ========================== */
    void addLeaf(const std::vector<std::string>& path,
                 const std::string& key,
                 const std::string& type,
                 const nlohmann::json& meta,
                 const nlohmann::json& val,
                 int depth)
    {
        /* Helper: read / write JSON via the path */
        auto getJson = [this, &path] {
            nlohmann::json j = m_obj->GetJson();
            for (auto& k : path) j = j[k];
            return j;
        };
        auto setJson = [this, &path](const nlohmann::json& v) {
            ScopedLock L(m_mutex);
            m_obj->SetFromJson(makePatch(path, v));
            emitChange("var");
        };

        /* -------- bool -------- */
        if (type == "bool") {
            auto* cb = m_body->add<nanogui::CheckBox>(indent(depth) + key);
            cb->setChecked(val.get<bool>());
            m_fields.push_back({[=]{ cb->setChecked(getJson()); },
                                [=]{ setJson(cb->checked()); }});
            cb->setCallback([=, this](bool){ m_fields.back().push(); });
        }
        /* -------- numeric (int, float, double) -------- */
        else if (type == "int" || type == "float" || type == "double") {
            m_body->add<nanogui::Label>(indent(depth) + key, "sans")->setFixedWidth(110);
            auto* tb = m_body->add<nanogui::TextBox>();
            tb->setFixedWidth(80); tb->setEditable(true); tb->setValue(val.dump());
            m_fields.push_back({[=]{ tb->setValue(getJson().dump()); },
                                [=]{ double v = 0.0; if(TryParseNumber(tb->value(),v)) setJson(v); }});
            tb->setCallback([=, this](auto&){ m_fields.back().push(); return true; });
        }
        /* -------- string -------- */
        else if (type == "string") {
            m_body->add<nanogui::Label>(indent(depth) + key, "sans")->setFixedWidth(110);
            auto* tb = m_body->add<nanogui::TextBox>();
            tb->setFixedWidth(150); tb->setEditable(true); tb->setValue(val.get<std::string>());
            m_fields.push_back({[=]{ tb->setValue(getJson()); },
                                [=]{ setJson(tb->value()); }});
            tb->setCallback([=, this](auto&){ m_fields.back().push(); return true; });
        }
        /* -------- path (file) -------- */
        else if (type == "path") {
            m_body->add<nanogui::Label>(indent(depth) + key, "sans")->setFixedWidth(110);
            auto* row = m_body->add<nanogui::Widget>();
            row->setLayout(new nanogui::BoxLayout(nanogui::Orientation::Horizontal));
            auto* tb  = row->add<nanogui::TextBox>(); tb->setFixedWidth(200);
            tb->setEditable(true); tb->setValue(val.get<std::string>());
            auto* btn = row->add<nanogui::Button>("…"); btn->setFixedWidth(22);

            std::vector<std::pair<std::string,std::string>> flt;
            if (meta.contains("type_file_extension"))
                for (auto& e : meta["type_file_extension"])
                    flt.emplace_back(e.get<std::string>(), e.get<std::string>());

            auto commit=[=](const std::string& p){ setJson(p);};
            btn->setCallback([=]{ std::string f = nanogui::file_dialog(flt,false);
                                   if (!f.empty()) { tb->setValue(f); commit(f); }});
            tb->setCallback([=](auto& s){ commit(s); return true; });
            m_fields.push_back({[=]{ tb->setValue(getJson()); },
                                [=]{ commit(tb->value()); }});
        }
        /* -------- Interval -------- */
        else if (type == "Interval") {
            m_body->add<nanogui::Label>(indent(depth) + key, "sans-bold");
            auto* row=m_body->add<nanogui::Widget>();
            row->setLayout(new nanogui::BoxLayout(nanogui::Orientation::Horizontal));
            auto* lo=row->add<nanogui::TextBox>(), *hi=row->add<nanogui::TextBox>();
            lo->setFixedWidth(60); hi->setFixedWidth(60);
            lo->setEditable(true); hi->setEditable(true);
            lo->setValue(val["Min"].dump()); hi->setValue(val["Max"].dump());
            auto commit=[=]{
                double a = 0.0, b = 0.0;
                if(TryParseNumber(lo->value(),a) && TryParseNumber(hi->value(),b)) setJson({{"Min",a},{"Max",b}});
            };
            lo->setCallback([&](auto&){commit();return true;});
            hi->setCallback([&](auto&){commit();return true;});
            m_fields.push_back({[=]{ auto j=getJson();
                                      lo->setValue(j["Min"].dump());
                                      hi->setValue(j["Max"].dump()); }, commit});
        }
        /* -------- vector<double|string> -------- */
        else if (type == "vector<double>" || type == "vector<float>" || type == "vector<string>") {
            bool numeric = (type == "vector<double>" || type == "vector<float>");
            m_body->add<nanogui::Label>(indent(depth) + key, "sans-bold");
            std::vector<std::string> items;

            for (auto& x : val){
                items.push_back(x.dump());
            }
            auto* lst = new nanogui::ListWidget(m_body, items);
            lst->setSize({260, 120});
            lst->setCallbackSingleClicked([=, this](int idx){
                nanogui::SimpleInputDialog* dlg=new nanogui::SimpleInputDialog(screen(),"Edit item", items[idx],
                                                         [&](int ok,const std::string& txt){
                    if(!ok) return;
                    try{
                        nlohmann::json arr=getJson();
                        if(numeric)
                        {
                            arr[idx]= nlohmann::json(std::stod(txt));
                        }else
                        {
                            arr[idx]= txt;
                        }
                        setJson(arr);
                        //rebuildBody();
                    }catch(...){}
                });
            });
            m_fields.push_back({[](){},[](){}});
        }else if(type == "ColorGradient")
        {
            ColorGradient grad;
            grad.SetFromJson(val);
            m_body->add<nanogui::Label>(indent(depth) + key, "sans-bold");

            nanogui::GradientComboBox * box = new nanogui::GradientComboBox(m_body,grad);
            box->setCallback([](const ColorGradient & grad)
            {
                std::cout << "new gradient "<< std::endl;
            });

        }
        /* -------- Unknown type: recurse if JSON object ---------- */
        else if (val.is_object()) {
            m_body->add<nanogui::Label>(indent(depth) + key + " (" + type + ')', "sans-bold");
            buildFields(path, meta["template"], val, depth + 1);  // treat value as its own template
        }
        /* -------- Unknown scalar -------------------------------- */
        else {
            m_body->add<nanogui::Label>(indent(depth) + key + " (" + type + ')', "sans-italic");
        }
    }

/* ===================  Import / Export row ========================= */
    void addImportExportButtons() {
        mRow=new nanogui::Widget(this);
        mRow->setLayout(new nanogui::BoxLayout(nanogui::Orientation::Horizontal,
                                              nanogui::Alignment::Middle,4,2));

        auto* exp=mRow->add<nanogui::Button>("Export");
        exp->setCallback([this]{
            nanogui::MessageDialog(this, nanogui::MessageDialog::Type::Information,
                                   "JSON", m_obj->GetJsonString());
        });

        auto* imp=mRow->add<nanogui::Button>("Import");
        imp->setCallback([this]{
            std::string f = nanogui::file_dialog({{"json","JSON"}}, false);
            if (f.empty()) return;
            ScopedLock L(m_mutex);
            if (m_obj->SetFromJsonString(f)) { rebuildBody(); emitChange(""); }
        });
    }
};
#endif /* JSON_MENU_WIDGET_HPP */
