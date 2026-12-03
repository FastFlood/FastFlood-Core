/*
    src/theme.cpp -- Storage class for basic theme-related properties

    The text box widget was contributed by Christian Schueller.

    NanoGUI was developed by Wenzel Jakob <wenzel.jakob@epfl.ch>.
    The widget drawing code is based on the NanoVG demo application
    by Mikko Mononen.

    All rights reserved. Use of this source code is governed by a
    BSD-style license that can be found in the LICENSE.txt file.
*/

#include <nanogui/theme.h>
#include <nanogui/opengl.h>
#include <nanogui/entypo.h>
#include <nanogui/nanogui_resources.h>

NAMESPACE_BEGIN(nanogui)

Theme::Theme(NVGcontext *ctx) {
    mStandardFontSize                 = 16;
    mButtonFontSize                   = 20;
    mTextBoxFontSize                  = 20;
    mIconScale                        = 0.77f;

    mWindowCornerRadius               = 2;
    mWindowHeaderHeight               = 30;
    mWindowDropShadowSize             = 10;
    mButtonCornerRadius               = 2;
    mTabBorderWidth                   = 0.75f;
    mTabInnerMargin                   = 5;
    mTabMinButtonWidth                = 20;
    mTabMaxButtonWidth                = 160;
    mTabControlWidth                  = 20;
    mTabButtonHorizontalPadding       = 10;
    mTabButtonVerticalPadding         = 2;

    mDropShadow                       = Color(0, 128);
    mTransparent                      = Color(0, 0);
    mBorderDark                       = Color(29, 255);
    mBorderLight                      = Color(92, 255);
    mBorderMedium                     = Color(35, 255);
    mTextColor                        = Color(255, 160);
    mDisabledTextColor                = Color(255, 80);
    mTextColorShadow                  = Color(0, 160);
    mIconColor                        = mTextColor;

    mButtonGradientTopFocused         = Color(64, 255);
    mButtonGradientBotFocused         = Color(48, 255);
    mButtonGradientTopUnfocused       = Color(74, 255);
    mButtonGradientBotUnfocused       = Color(58, 255);
    mButtonGradientTopPushed          = Color(41, 255);
    mButtonGradientBotPushed          = Color(29, 255);

    /* Window-related */
    mWindowFillUnfocused              = Color(43, 230);
    mWindowFillFocused                = Color(45, 230);
    mWindowTitleUnfocused             = Color(220, 160);
    mWindowTitleFocused               = Color(255, 190);

    mWindowHeaderGradientTop          = mButtonGradientTopUnfocused;
    mWindowHeaderGradientBot          = mButtonGradientBotUnfocused;
    mWindowHeaderSepTop               = mBorderLight;
    mWindowHeaderSepBot               = mBorderDark;

    mWindowPopup                      = Color(50, 255);
    mWindowPopupTransparent           = Color(50, 0);

    mCheckBoxIcon                     = ENTYPO_ICON_CHECK;
    mMessageInformationIcon           = ENTYPO_ICON_INFO_WITH_CIRCLE;
    mMessageQuestionIcon              = ENTYPO_ICON_HELP_WITH_CIRCLE;
    mMessageWarningIcon               = ENTYPO_ICON_WARNING;
    mMessageAltButtonIcon             = ENTYPO_ICON_CIRCLE_WITH_CROSS;
    mMessagePrimaryButtonIcon         = ENTYPO_ICON_CHECK;
    mPopupChevronRightIcon            = ENTYPO_ICON_CHEVRON_RIGHT;
    mPopupChevronLeftIcon             = ENTYPO_ICON_CHEVRON_LEFT;
    mTabHeaderLeftIcon                = ENTYPO_ICON_ARROW_BOLD_LEFT;
    mTabHeaderRightIcon               = ENTYPO_ICON_ARROW_BOLD_RIGHT;
    mTextBoxUpIcon                    = ENTYPO_ICON_CHEVRON_UP;
    mTextBoxDownIcon                  = ENTYPO_ICON_CHEVRON_DOWN;

    mFontNormal = nvgCreateFontMem(ctx, "sans", roboto_regular_ttf,
                                   roboto_regular_ttf_size, 0);
    mFontBold = nvgCreateFontMem(ctx, "sans-bold", roboto_bold_ttf,
                                 roboto_bold_ttf_size, 0);
    mFontMono = nvgCreateFontMem(ctx, "mono", robotomono_regular_ttf,
                                   robotomono_regular_ttf_size, 0);
    mFontMonoBold = nvgCreateFontMem(ctx, "monobold", robotomono_bold_ttf,
                                   robotomono_bold_ttf_size, 0);
    mFontMonoItalic = nvgCreateFontMem(ctx, "monoitalic", robotomono_italic_ttf,
                                   robotomono_italic_ttf_size, 0);
    mFontIcons = nvgCreateFontMem(ctx, "icons", entypo_ttf,
                                  entypo_ttf_size, 0);
    mAccent                           = Color(61, 161, 227, 255);
    mAccentHover                      = Color(37, 108, 155, 255);
    mAccentText                       = Color(255, 255);
    mBackground                       = Color(43, 255);
    mSurface                          = Color(45, 255);
    mSurfaceHover                     = Color(64, 255);
    mSurfacePushed                    = Color(41, 255);
    mBorderSubtle                     = Color(29, 255);
    mTextSecondary                    = Color(255, 110);
    mInputBackground                  = Color(32, 255);
    mScrollThumb                      = Color(128, 100);
    mHeaderBackground                 = Color(58, 255);
    mHeaderText                       = Color(255, 190);
    mSuccess                          = Color(34, 197, 94, 255);
    mWarning                          = Color(245, 158, 11, 255);
    mError                            = Color(239, 68, 68, 255);

    if (mFontNormal == -1 || mFontBold == -1 || mFontIcons == -1)
        throw std::runtime_error("Could not load fonts!");
}


void Theme::SetFlatLight() {
    //the colors of the FastHazard website (tailwind slate scale with the FastHazard blue)
    mFlat                             = true;
    mIsLight                          = true;
    mAccent                           = Color(61, 161, 227, 255);   // #3DA1E3
    mAccentHover                      = Color(37, 108, 155, 255);   // #256c9b
    mAccentText                       = Color(255, 255, 255, 255);
    mBackground                       = Color(241, 245, 249, 255);  // slate-100
    mSurface                          = Color(255, 255, 255, 255);
    mSurfaceHover                     = Color(241, 245, 249, 255);  // slate-100
    mSurfacePushed                    = Color(226, 232, 240, 255);  // slate-200
    mBorderSubtle                     = Color(226, 232, 240, 255);  // slate-200
    mTextColor                        = Color(30, 41, 59, 255);     // slate-800
    mTextSecondary                    = Color(100, 116, 139, 255);  // slate-500
    mDisabledTextColor                = Color(148, 163, 184, 255);  // slate-400
    mTextColorShadow                  = Color(0, 0);
    mIconColor                        = Color(71, 85, 105, 255);    // slate-600
    mInputBackground                  = Color(255, 255, 255, 255);
    mScrollThumb                      = Color(203, 213, 225, 255);  // slate-300
    mHeaderBackground                 = Color(255, 255, 255, 255);
    mHeaderText                       = Color(15, 23, 42, 255);     // slate-900
    mDropShadow                       = Color(15, 23, 42, 40);
    mBorderDark                       = mBorderSubtle;
    mBorderLight                      = mBorderSubtle;
    mBorderMedium                     = Color(203, 213, 225, 255);
    mButtonGradientTopFocused         = mSurfaceHover;
    mButtonGradientBotFocused         = mSurfaceHover;
    mButtonGradientTopUnfocused       = mSurface;
    mButtonGradientBotUnfocused       = mSurface;
    mButtonGradientTopPushed          = mSurfacePushed;
    mButtonGradientBotPushed          = mSurfacePushed;
    mWindowFillUnfocused              = mSurface;
    mWindowFillFocused                = mSurface;
    mWindowTitleUnfocused             = mTextSecondary;
    mWindowTitleFocused               = mHeaderText;
    mWindowHeaderGradientTop          = mSurface;
    mWindowHeaderGradientBot          = mSurface;
    mWindowHeaderSepTop               = mBorderSubtle;
    mWindowHeaderSepBot               = mBorderSubtle;
    mWindowPopup                      = mSurface;
    mWindowPopupTransparent           = Color(255, 255, 255, 0);
    mWindowCornerRadius               = 8;
    mButtonCornerRadius               = 6;
    mWindowDropShadowSize             = 16;
}

void Theme::SetFlatDark() {
    //the dark mode of the website (tailwind gray scale with the FastHazard blue)
    mFlat                             = true;
    mIsLight                          = false;
    mAccent                           = Color(61, 161, 227, 255);
    mAccentHover                      = Color(102, 188, 233, 255);
    mAccentText                       = Color(255, 255, 255, 255);
    mBackground                       = Color(17, 24, 39, 255);     // gray-900
    mSurface                          = Color(31, 41, 55, 255);     // gray-800
    mSurfaceHover                     = Color(55, 65, 81, 255);     // gray-700
    mSurfacePushed                    = Color(75, 85, 99, 255);     // gray-600
    mBorderSubtle                     = Color(55, 65, 81, 255);
    mTextColor                        = Color(243, 244, 246, 255);  // gray-100
    mTextSecondary                    = Color(156, 163, 175, 255);  // gray-400
    mDisabledTextColor                = Color(107, 114, 128, 255);
    mTextColorShadow                  = Color(0, 0);
    mIconColor                        = Color(209, 213, 219, 255);
    mInputBackground                  = Color(17, 24, 39, 255);
    mScrollThumb                      = Color(75, 85, 99, 255);
    mHeaderBackground                 = Color(31, 41, 55, 255);
    mHeaderText                       = Color(249, 250, 251, 255);
    mDropShadow                       = Color(0, 120);
    mBorderDark                       = mBorderSubtle;
    mBorderLight                      = mBorderSubtle;
    mBorderMedium                     = Color(75, 85, 99, 255);
    mButtonGradientTopFocused         = mSurfaceHover;
    mButtonGradientBotFocused         = mSurfaceHover;
    mButtonGradientTopUnfocused       = mSurface;
    mButtonGradientBotUnfocused       = mSurface;
    mButtonGradientTopPushed          = mSurfacePushed;
    mButtonGradientBotPushed          = mSurfacePushed;
    mWindowFillUnfocused              = mSurface;
    mWindowFillFocused                = mSurface;
    mWindowTitleUnfocused             = mTextSecondary;
    mWindowTitleFocused               = mHeaderText;
    mWindowHeaderGradientTop          = mSurface;
    mWindowHeaderGradientBot          = mSurface;
    mWindowHeaderSepTop               = mBorderSubtle;
    mWindowHeaderSepBot               = mBorderSubtle;
    mWindowPopup                      = mSurface;
    mWindowPopupTransparent           = Color(31, 41, 55, 0);
    mWindowCornerRadius               = 8;
    mButtonCornerRadius               = 6;
    mWindowDropShadowSize             = 16;
}

NAMESPACE_END(nanogui)
