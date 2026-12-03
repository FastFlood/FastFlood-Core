#include "menubarwidget.h"
#include "../../common/defines.h"

#if FF_HAS_VISUAL
#include <nanogui/layout.h>

PopupMenuButton::PopupMenuButton(nanogui::Widget*parent, std::string text, std::vector<MenuWidgetItem> items,nanogui::Popup::Side side, std::vector<std::string> list, std::function<void(std::string, std::vector<std::string>)> cb):nanogui::PopupButton(parent,text)
{
    nanogui::Popup * p = this->popup();
    this->setSide(side);
    this->setFontSize(12);
    this->setPopupCanBeVisible(items.size() > 0);
    p->SetAnchorWidget(this);
    p->setLayout(new nanogui::BoxLayout(nanogui::Orientation::Vertical,nanogui::Alignment::Fill));
    p->setAnchorHeight(0);
    for(int  i = 0; i < items.size(); i++)
    {
        std::vector<std::string> list2 = list;
        list2.push_back(text);

        std::function<void(std::string, std::vector<std::string>)> cbin = [cb](std::string textsub, std::vector<std::string> listsub){

                    cb(textsub, listsub);
                };
        new PopupMenuButton(p,items[i].text,items[i].children,nanogui::Popup::Side::Right, list2, cbin);
    }
    if(items.size() ==0)
    {

        setFlags(nanogui::Button::NormalButton);
        this->setChevronIcon(0);
        p->setFixedSize({0.0,0.0});
    }

    this->setCallback([text,list,cb]()
    {
        FF::cout << "item clicked "<< text << std::endl;

        cb(text,list);

    });

}
MenuBar::MenuBar(nanogui::Widget *parent, const std::string &font, int fontSize) : Widget(parent)
{

    m_ParentScreen = parent->screen();
    if (mTheme) {
        mFontSize = mTheme->mStandardFontSize;
        m_Color = mTheme->mTextColor;
        m_BackGroundColor = mTheme->mWindowFillUnfocused;
    }
    if (fontSize >= 0) mFontSize = fontSize;

    this->setLayout(new nanogui::BoxLayout(nanogui::Orientation::Horizontal));

    ResetInternalWidgets();

}

void MenuBar::int_OnMenuItemClicked(std::string item, std::vector<std::string> itemlist)
{

    if(m_CallBack)
    {
        m_CallBack(item,itemlist);
    }

}


void MenuBar::setTheme(nanogui::Theme *theme)
{
    Widget::setTheme(theme);

}

MenuWidgetItem MenuBar::MakeSubMenuItem(std::vector<std::string> seq_here, std::string text)
{
    MenuWidgetItem mwi;
    mwi.seq = seq_here;
    mwi.text= text;

    for(int k = 0;k < m_SubMenuSeq.size(); k++)
    {
        bool allsame= true;
        if(seq_here.size() == m_SubMenuSeq[k].size())
        {
            for(int l = 0; l < seq_here.size(); l++)
            {
                if(!(seq_here[l] == m_SubMenuSeq[k][l]))
                {
                    allsame =false;
                }
            }
        }else
        {
            allsame = false;
        }

        if(allsame)
        {
            std::vector<MenuWidgetItem> children = {};
            std::vector<std::string> seq_here2 = seq_here;
            seq_here2.push_back(text);
            for(int l = 0; l < m_SubMenus[k].size(); l++)
            {
                children.push_back(MakeSubMenuItem(seq_here2,m_SubMenus[k][l]));
            }

            mwi.children = children;
        }
    }
    return mwi;

}


void MenuBar::ResetInternalWidgets()
{
    for(int i = 0; i < this->m_InternalButtons.size(); i++)
    {
        this->removeChild(this->m_InternalButtons[i]);
    }
    this->m_InternalButtons.clear();

    for(int i = 0; i < m_MenuTitles.size();i++)
    {
        std::vector<MenuWidgetItem> items;
        if(!( i >= m_MenuItems.size()))
        {
            for(int j = 0; j < m_MenuItems.at(i).size(); j++)
            {

                std::vector seq_here = {m_MenuTitles[i]};

                MenuWidgetItem mwi = MakeSubMenuItem(seq_here,m_MenuItems.at(i).at(j));
                items.push_back(mwi);

            }
        }
        PopupMenuButton * b = new PopupMenuButton(this,m_MenuTitles[i],items,nanogui::Popup::Side::Bottom,{},[this](std::string te, std::vector<std::string> li)
        {

            int_OnMenuItemClicked(te,li);

        });
        b->setFontSize(mFontSize);
        b->setFixedHeight(this->size()[1]);
        this->m_InternalButtons.push_back(b);
    }
}

/// Compute the size needed to fully display the label
nanogui::Vector2i MenuBar::preferredSize(NVGcontext *ctx) const
{
    int ysize = 0;

    if (m_MenuTitles.size() == 0)
        ysize = 15;
    nvgFontFace(ctx, m_Font.c_str());
    nvgFontSize(ctx, mFontSize);
    if (mFixedSize.x() > 0) {
        float bounds[4];
        nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
        nvgTextBoxBounds(ctx, mPos.x(), mPos.y(), mFixedSize.x(), "text", nullptr, bounds);
        ysize = 6 + bounds[3] - bounds[1];
    } else {
        nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);

        ysize = 6 + mFontSize;
    }
    //text height + 6
    int xsize = screenconst()->size()[0] ;
    if(xsize <= 1)
    {
        xsize = 10000;
    }
    return nanogui::Vector2i(xsize,ysize);
}

/// Draw the label
void MenuBar::draw(NVGcontext *ctx)
{

    int xsize = screenconst()->size()[0] + 250;
    if(xsize <= 1)
    {
        xsize = 10000;
    }

    nvgBeginPath(ctx);

    nvgRoundedRect(ctx, mPos.x() + 1, mPos.y() + 1.0f, mSize.x() - 2,
                   mSize.y() - 2, mTheme->mButtonCornerRadius - 1);

    nvgFillColor(ctx, nanogui::Color(m_BackGroundColor.head<3>(), 1.f));
    nvgFill(ctx);


    /*nvgFontFace(ctx, "sans");
    nvgFontSize(ctx, fontSize());

    //we are going to elide and divide the space for the text that we have,
    //just in case the window is very small

    //is there any highlighting now?

    int pos_x = 0;

    nvgFillColor(ctx, nanogui::Color(1.0f,1.0f,1.0f,1.0f));
    for(int i = 0; i < m_MenuTitles.size(); i++)
    {

        nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);

        FF::cout << "draw " << m_MenuTitles[i].c_str() << " " << pos_x << " " << mPos.x() << " " << mPos.y() << " " << fontSize() << " " << xsize << std::endl;
        float bounds[4];
        nvgTextBoxBounds(ctx, mPos.x() + pos_x, mPos.y() +3, xsize,m_MenuTitles[i].c_str(), nullptr, bounds);
        nvgText(ctx, mPos.x() + pos_x, mPos.y() +3, m_MenuTitles[i].c_str(), nullptr);

        pos_x = pos_x + 10.0 + bounds[2] - bounds[0];
        FF::cout << bounds[0] << " " << bounds[1] << " " << bounds[2] << " " << bounds[3] << std::endl;

    }*/

    //if a menu title was clicked, add a dropdown region with all options

    //if a dropdown option was clicked, we can add further dropdown options

    nanogui::Widget::draw(ctx);

}

void MenuBar::save(nanogui::Serializer &s) const
{

}
bool MenuBar::load(nanogui::Serializer &s)
{
    return true;
}

#endif
