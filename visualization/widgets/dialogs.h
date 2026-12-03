#ifndef DIALOGS_H
#define DIALOGS_H

#include "nanogui/window.h"
#include "functional"
#include "multilinetextbox.h"
#include "listwidget.h"

#include "../geospatial/geoprojectiondb.h"
#include "../geospatial/geoprojection.h"
namespace nanogui {
/**
 * \class MessageDialog messagedialog.h nanogui/messagedialog.h
 *
 * \brief Simple "OK" or "Yes/No"-style modal dialogs.
 */
class TextDialog : public nanogui::Window {
protected:
    std::function<void(int)> mCallback;
    nanogui::Label *mMessageLabel;
    MultiLineTextBox *mMessageLabel2;

public:
    /// Classification of the type of message this MessageDialog represents.
    enum class Type {
        Information,
        Question,
        Warning
    };

    inline TextDialog(Widget *parent, Type type, const std::string &title = "Untitled",
                  const std::string &message = "Message",
                  const std::string &buttonText = "OK",
                  const std::string &altButtonText = "Cancel", bool altButton = false): Window(parent, title)
    {
        setLayout(new nanogui::BoxLayout(nanogui::Orientation::Vertical,
                                nanogui::Alignment::Middle, 10, 10));
        setModal(true);

        Widget *panel1 = new Widget(this);
        panel1->setLayout(new nanogui::BoxLayout(Orientation::Horizontal,
                                        Alignment::Middle, 10, 15));
        int icon = 0;
        switch (type) {
            case Type::Information: icon = mTheme->mMessageInformationIcon; break;
            case Type::Question: icon = mTheme->mMessageQuestionIcon; break;
            case Type::Warning: icon = mTheme->mMessageWarningIcon; break;
        }
        nanogui::Label *iconLabel = new nanogui::Label(panel1, std::string(utf8(icon).data()), "icons");
        iconLabel->setFontSize(50);
        mMessageLabel = new nanogui::Label(panel1, message);
        mMessageLabel->setFixedWidth(200);
        mMessageLabel2 = new MultiLineTextBox(panel1, "testmessage /na/na/na");
        Widget *panel2 = new Widget(this);
        panel2->setLayout(new nanogui::BoxLayout(Orientation::Horizontal,
                                        Alignment::Middle, 0, 15));

        if (altButton) {
            nanogui::Button *button = new nanogui::Button(panel2, altButtonText, mTheme->mMessageAltButtonIcon);
            button->setCallback([&] { if (mCallback) mCallback(1); dispose(); });
        }
        nanogui::Button *button = new nanogui::Button(panel2, buttonText, mTheme->mMessagePrimaryButtonIcon);
        button->setCallback([&] { if (mCallback) mCallback(0); dispose(); });
        center();
        requestFocus();

    }

    Label *messageLabel() { return mMessageLabel; }
    const Label *messageLabel() const { return mMessageLabel; }

    std::function<void(int)> callback() const { return mCallback; }
    void setCallback(const std::function<void(int)> &callback) { mCallback = callback; }

public:
    EIGEN_MAKE_ALIGNED_OPERATOR_NEW
};

/**
 * \class MessageDialog messagedialog.h nanogui/messagedialog.h
 *
 * \brief Simple "OK" or "Yes/No"-style modal dialogs.
 */
class CRSDialog : public nanogui::Window {
protected:
    nanogui::Label *mMessageLabel;
    ListWidget *mFavoriteList;
    ListWidget *mMessageLabel2;
    nanogui::Label *mCurrentLabel;
    std::function<void(GeoProjection)> m_cb;
    GeoProjection m_Current;
    TextBox *mSearchBox;
    bool mSelectFav = false;
    std::vector<std::string> filtered;
    std::vector<size_t> m_Indices;
    std::vector<std::string> m_Favs;
    std::vector<int> m_FavEPSG;
public:
    /// Classification of the type of message this MessageDialog represents.
    enum class Type {
        Information,
        Question,
        Warning
    };

    inline CRSDialog(Widget *parent, Type type, GeoProjection current,
                     std::function<void(GeoProjection)> cb,
                     const std::string &title = "Coordinate system for Map",
                  const std::string &message = "Select a coordinate system for the map window",
                  const std::string &buttonText = "OK",
                  const std::string &altButtonText = "Cancel", bool altButton = true): Window(parent, title)
    {
        m_cb = cb;
        m_Current = current;
        setLayout(new nanogui::BoxLayout(nanogui::Orientation::Vertical,
                                nanogui::Alignment::Middle, 10, 10));
        setModal(true);

        Widget *panel1 = new Widget(this);
        panel1->setLayout(new nanogui::BoxLayout(Orientation::Vertical,
                                        Alignment::Middle, 10, 15));
        int icon = 0;
        switch (type) {
            case Type::Information: icon = mTheme->mMessageInformationIcon; break;
            case Type::Question: icon = mTheme->mMessageQuestionIcon; break;
            case Type::Warning: icon = mTheme->mMessageWarningIcon; break;
        }
        nanogui::Label *iconLabel = new nanogui::Label(panel1, std::string(utf8(icon).data()), "icons");
        iconLabel->setFontSize(50);
        mMessageLabel = new nanogui::Label(panel1, message);

        this->setResizeAble(true);
        mSearchBox = new TextBox(panel1);
        mSearchBox->setFixedWidth(350);

        mSearchBox->setCallback([this](const std::string &s){

            this->UpdateSearch(s);
            return true;
        });
        mSearchBox->setEditable(true);
        mSearchBox->setSize(Vector2i(100,mSearchBox->size().y()));
        mSearchBox->setValue("");

        //Table g_CRSTable
        m_Favs ={"WGS84","PseudoMercator"};
        m_FavEPSG = {4326,3857};
        mFavoriteList = new ListWidget(panel1,m_Favs);
        mFavoriteList->setHeaderNames({"CRS (Favorites)"});
        mFavoriteList->setAllowMultipleSelect(false);

        mFavoriteList->setFixedWidth(350);
        mFavoriteList->setFixedHeight(100);

        mMessageLabel2 = new ListWidget(panel1,g_CRSTable.GetColC(1));
        mMessageLabel2->setHeaderNames({"CRS"});
        mMessageLabel2->setAllowMultipleSelect(false);
        mMessageLabel2->setFixedWidth(350);
        mMessageLabel2->setFixedHeight(100);
        Widget *panel2 = new Widget(this);
        panel2->setLayout(new nanogui::BoxLayout(Orientation::Horizontal,
                                        Alignment::Middle, 0, 15));

        mFavoriteList->setCallbackSelected([this](int s,bool x,const std::vector<int> &list)
        {
            mSelectFav = true;


        });
        mMessageLabel2->setCallbackSelected([this](int s,bool x,const std::vector<int> &list)
        {
            mSelectFav = false;


        });
        if (altButton) {
            nanogui::Button *button = new nanogui::Button(panel2, altButtonText, mTheme->mMessageAltButtonIcon);
            button->setCallback([&,current] {
                if (m_cb)
                {
                    m_cb(current);
                }
                dispose();
            });
        }
        nanogui::Button *button = new nanogui::Button(panel2, buttonText, mTheme->mMessagePrimaryButtonIcon);
        button->setCallback([&,current]
        {
            if(mSelectFav)
            {
                std::vector<size_t> selected =  mFavoriteList->GetSelected();
                if(selected.size() > 0)
                {
                    FF::cout << "selected CRS: " << m_Favs[selected[0]]<<std::endl;
                    GeoProjection p = GeoProjection::GetFromEPSG(m_FavEPSG[selected[0]]);
                    m_cb(p);

                }else
                {
                    m_cb(GeoProjection());
                }

            }else
            {
                std::vector<size_t> selected =  mMessageLabel2->GetSelected();
                if(m_cb)
                {
                    if(filtered.size() > 0)
                    {
                        FF::cout << "selected CRS: " << g_CRSTable.GetValueConst<String>(m_Indices[selected[0]],0).GetStdString() << " " << g_CRSTable.GetValueConst<String>(m_Indices[selected[0]],1).GetStdString()<<std::endl;
                        GeoProjection p = GeoProjection::GetFromEPSG(StringToInt((g_CRSTable.GetValueConst<String>(m_Indices[selected[0]],0)).GetStdString()));
                        m_cb(p);
                    }else
                    {
                        if(selected.size() > 0)
                        {
                            FF::cout << "selected CRS: " << g_CRSTable.GetValueConst<String>(selected[0],0).GetStdString() << " " << g_CRSTable.GetValueConst<String>(selected[0],1).GetStdString()<<std::endl;
                            GeoProjection p = GeoProjection::GetFromEPSG(StringToInt((std::string)(g_CRSTable.GetValueConst<String>(selected[0],0))));
                            m_cb(p);

                        }else
                        {
                            m_cb(GeoProjection());
                        }
                    }

                }
            }

            dispose();

        });
        center();
        requestFocus();

    }

    inline void UpdateSearch(std::string s)
    {
        if(s.size() > 0)
        {
            filtered = {};
            m_Indices = {};
            std::vector<std::string> all = g_CRSTable.GetColC(1);
            for(int i = 0; i < all.size(); i++)
            {
                if(all[i].find(s) != std::string::npos)
                {
                    filtered.push_back(all[i]);
                    m_Indices.push_back(i);
                }
            }
            mMessageLabel2->SetSimpleData(filtered);
        }else
        {

            filtered = {};
            m_Indices = {};
            mMessageLabel2->SetSimpleData(g_CRSTable.GetColC(1));
        }

    }

    Label *messageLabel() { return mMessageLabel; }
    const Label *messageLabel() const { return mMessageLabel; }

public:
    EIGEN_MAKE_ALIGNED_OPERATOR_NEW
};



} // namespace nanogui

#endif // DIALOGS_H
