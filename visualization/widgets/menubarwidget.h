#ifndef MENUBARWIDGET_H
#define MENUBARWIDGET_H
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "../external/nanogui/nanogui.h"
#include <string>
#include <vector>
#include <memory>
#include <functional>

struct MenuWidgetItem
{
    std::vector<std::string> seq;
    std::string text;
    std::vector<MenuWidgetItem> children;
};

class PopupMenuButton : public nanogui::PopupButton
{

public:

    PopupMenuButton(nanogui::Widget*parent, std::string text, std::vector<MenuWidgetItem> items,nanogui::Popup::Side,std::vector<std::string> list, std::function<void(std::string, std::vector<std::string>)> cb);


public:
    EIGEN_MAKE_ALIGNED_OPERATOR_NEW
};

class MenuBar : public nanogui::Widget
{
private:

    std::string m_Font;

    std::vector<PopupMenuButton*> m_InternalButtons;

    std::vector<std::string> m_MenuTitles;
    std::vector<std::vector<std::string>> m_MenuItems;
    std::vector<std::vector<bool>> m_MenuActivated;

    std::vector<std::vector<std::string>> m_SubMenuSeq;
    std::vector<std::vector<std::string>> m_SubMenus;


    //default initialized from global theme
    nanogui::Color m_Color;
    nanogui::Color m_BackGroundColor;
    nanogui::Color m_HighlightColor;
    nanogui::Color m_SecundaryColor;

    nanogui::Screen * m_ParentScreen;

    void int_OnMenuItemClicked(std::string text, std::vector<std::string> item);
public:
    MenuBar(nanogui::Widget * parent, const std::string &font = "sans", int fontSize = -1);
    /// Get the label color
    nanogui::Color Color() const { return m_Color; }
    /// Set the label color
    void SetColor(const nanogui::Color& color) { m_Color = color; }
    /// Get the label color
    nanogui::Color BackGroundColor() const { return m_BackGroundColor; }
    /// Set the label color
    void SetBackGroundColor(const nanogui::Color& color) { m_BackGroundColor = color; }
    /// Get the label color
    nanogui::Color HighlightColor() const { return m_HighlightColor; }
    /// Set the label color
    void SetHighlightColor(const nanogui::Color& color) { m_HighlightColor = color; }
    /// Get the label color
    nanogui::Color SecundaryColor() const { return m_SecundaryColor; }
    /// Set the label color
    void SetSecundaryColor(const nanogui::Color& color) { m_SecundaryColor = color; }

    std::function<void(std::string, std::vector<std::string>)> m_CallBack;

    template <typename F>
    inline void SetCallBack(F && callback)
    {
        m_CallBack = callback;
    }


    void ResetInternalWidgets();
    void SetMenuOptions(std::vector<std::vector<std::string>> options) { m_MenuItems = options;ResetInternalWidgets();};
    void SetMenuTitles(std::vector<std::string> titles,std::vector<std::vector<std::string>> options)
    {
        m_MenuTitles = titles;
        m_MenuItems = options;
        ResetInternalWidgets();
    };
    void SetMenuOptionActive(std::string title, std::string option, bool active) {


    }

    void SetMenuShortcut(std::string title, std::string option, std::vector<std::string> keys) {


    }


    MenuWidgetItem MakeSubMenuItem(std::vector<std::string> seq_here, std::string text);


    /// Set the \ref Theme used to draw this widget
    virtual void setTheme(nanogui::Theme *theme) override;

    /// Compute the size needed to fully display the label
    virtual nanogui::Vector2i preferredSize(NVGcontext *ctx) const override;

    /// Draw the label
    virtual void draw(NVGcontext *ctx) override;

    virtual void save(nanogui::Serializer &s) const override;
    virtual bool load(nanogui::Serializer &s) override;

public:
    EIGEN_MAKE_ALIGNED_OPERATOR_NEW
};


#endif
#endif // MENUBARWIDGET_H
