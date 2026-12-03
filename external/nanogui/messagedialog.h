/*
    nanogui/messagedialog.h -- Simple "OK" or "Yes/No"-style modal dialogs

    NanoGUI was developed by Wenzel Jakob <wenzel.jakob@epfl.ch>.
    The widget drawing code is based on the NanoVG demo application
    by Mikko Mononen.

    All rights reserved. Use of this source code is governed by a
    BSD-style license that can be found in the LICENSE.txt file.
*/
/** \file */

#pragma once

#include "window.h"


NAMESPACE_BEGIN(nanogui)

/**
 * \class MessageDialog messagedialog.h nanogui/messagedialog.h
 *
 * \brief Simple "OK" or "Yes/No"-style modal dialogs.
 */
class NANOGUI_EXPORT MessageDialog : public Window {
public:
    /// Classification of the type of message this MessageDialog represents.
    enum class Type {
        Information,
        Question,
        Warning
    };

    MessageDialog(Widget *parent, Type type, const std::string &title = "Untitled",
                  const std::string &message = "Message",
                  const std::string &buttonText = "OK",
                  const std::string &altButtonText = "Cancel", bool altButton = false);

    Label *messageLabel() { return mMessageLabel; }
    const Label *messageLabel() const { return mMessageLabel; }

    std::function<void(int)> callback() const { return mCallback; }
    void setCallback(const std::function<void(int)> &callback) { mCallback = callback; }
protected:
    std::function<void(int)> mCallback;
    Label *mMessageLabel;
public:
    EIGEN_MAKE_ALIGNED_OPERATOR_NEW
};




/*====================================================================*/
/*   SimpleInputDialog – inline, modal text prompt                    */
/*====================================================================*/
class NANOGUI_EXPORT SimpleInputDialog : public Window {
public:
    /**
     * @param parent  parent Widget (usually a Screen)
     * @param title   dialog window title
     * @param initial initial text in the TextBox
     * @param cb      callback: (okPressed, newText)
     */
    SimpleInputDialog(Widget *parent,
                      const std::string& title,
                      const std::string& initial,
                      std::function<void(bool, const std::string&)> cb);
private:
    TextBox *m_edit;
    std::function<void(bool, const std::string&)> m_callback;
public:
    EIGEN_MAKE_ALIGNED_OPERATOR_NEW
};






NAMESPACE_END(nanogui)
