#ifndef SCRIPTLINE_H
#define SCRIPTLINE_H

#include <nanogui/popup.h>
#include <nanogui/layout.h>
#include <nanogui/textbox.h>
#include <nanogui/window.h>            // Needed to get the parent window.
#include "multilinetextbox.h"          // Your multi–line text box.
#include <nanogui/screen.h>
#include <nanogui/opengl.h>
#include <nanogui/theme.h>
#include <nanogui/serializer/core.h>
#include <regex>
#include <iostream>

namespace nanogui {

class ScriptLine : public TextBox {
public:
    explicit ScriptLine(Widget *parent, const std::string &text)
        : TextBox(parent, text),
          mPopup(nullptr),
          mOutputLog(nullptr) {

        // Ensure this widget can receive focus.
        //setFocusable(true);

        // Create the popup output log only if attached to a screen.
        if (screen()) {
            // Get the parent window of this widget.
            Window *parentWindow = window();
            // Create a new Popup. Note: we set its parent to the parent's parent,
            // so it appears above other widgets (similar to PopupButton).
            mPopup = new Popup(parentWindow->parent(), window());
            mPopup->SetActivePlacement(false);
            //mPopup->setSide(Popup::Side::Top);
            // Set a vertical BoxLayout with no margins.
            mPopup->setLayout(new BoxLayout(nanogui::Orientation::Vertical, nanogui::Alignment::Fill, 0, 0));

            // Set an initial size.
            int popupHeight = static_cast<int>(fontSize() * 10);
            int popupWidth  = this->width() + 20;
            mPopup->setSize(Vector2i(popupWidth, popupHeight));

            // Create the output log (a read–only multi–line text box) inside the popup.
            mOutputLog = new MultiLineTextBox(mPopup, "");
            mOutputLog->setEditable(false);
            mOutputLog->setShowLineNumbers(false);
            mOutputLog->setFixedHeight(popupHeight);

            // Hide the popup by default.
            mPopup->setVisible(false);

            // When a click occurs outside the popup (and neither the textbox nor popup are focused),
            // hide the popup.
            mPopup->setCallbackClickOutside([this]() {
                if (!this->focused() && (mPopup && !mPopup->focused()))
                    mPopup->setVisible(false);
            });
        }
    }

    virtual ~ScriptLine();

    // Called when this ScriptLine gains or loses focus.
    virtual bool focusEvent(bool focused) override {
        if (mPopup && mOutputLog) {
            if (focused) {
                mPopup->setVisible(true);
                // Update the popup's size and position.
                int popupHeight = static_cast<int>(fontSize() * 10);
                int popupWidth  = this->width() + 20;
                mPopup->setSize(Vector2i(popupWidth, popupHeight));

                // Compute the absolute position of this ScriptLine.
                Vector2i absPos = this->absolutePosition();
                // Position the popup directly above the ScriptLine.
                mPopup->setPosition(Vector2i(absPos.x(), absPos.y() -  popupHeight));

                if (screen() && screen()->nvgContext())
                    mPopup->performLayout(screen()->nvgContext());
            } else {
                // If the textbox loses focus and the popup is not focused, hide it.
                if (mPopup && !mPopup->focused())
                    mPopup->setVisible(false);
            }
        }
        return TextBox::focusEvent(focused);
    }

    // Override the keyboard event to catch the Enter key.
    virtual bool keyboardEvent(int key, int scancode, int action, int modifiers) override {
        // Check for Enter key (either the main or keypad Enter).
        if ((key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) && action == GLFW_PRESS) {
            RunCommand(mValueTemp);
            mCursorPos = 0;
            mSelectionPos = 0;
            mValueTemp = "";
            return true; // Consume the event.
        }
        return TextBox::keyboardEvent(key, scancode, action, modifiers);
    }

    // Update the popup's position and size during layout.
    virtual void performLayout(NVGcontext *ctx) override {
        TextBox::performLayout(ctx);
        if (mPopup && mPopup->visible()) {
            int popupHeight = static_cast<int>(fontSize() * 10);
            int popupWidth  = this->width() + 20;
            mPopup->setSize(Vector2i(popupWidth, popupHeight));

            Vector2i absPos = this->absolutePosition();
            mPopup->setPosition(Vector2i(absPos.x(), absPos.y() - popupHeight));
            mPopup->performLayout(ctx);
        }
    }

    // Use the same preferred size as the base TextBox.
    virtual Vector2i preferredSize(NVGcontext *ctx) const override {
        return TextBox::preferredSize(ctx);
    }

    // Function to run a command when the Enter key is pressed.
    virtual void RunCommand(const std::string &command) {
        // For demonstration, simply print the command to stdout.
        FF::cout << "Running command: " << command << std::endl;
        mOutputLog->AddLine(command);
        // Insert additional command processing logic here.
    }

protected:
    Popup            *mPopup;      // The popup container shown on focus.
    MultiLineTextBox *mOutputLog;  // The read–only output log inside the popup.
};

} // namespace nanogui

#endif // SCRIPTLINE_H
