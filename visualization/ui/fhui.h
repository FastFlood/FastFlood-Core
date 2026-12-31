#ifndef FHUI_H
#define FHUI_H

/*
 * Look of the FastHazard application (Dear ImGui)
 *
 * Quiet, so that the map has the attention: Inter for text, Lucide for icons, neutral grays with one blue, panels as
 * rounded cards on the background, fields and buttons as filled areas without outlines. A dark theme (the default) and a
 * light one, both scaled to the screen.
 * Small helpers draw the recurring elements (ribbon buttons, section headers, icon buttons, cards, badges).
 */

#include <string>
#include <vector>
#include <map>
#include <functional>
#include "imgui.h"
#include "imgui_internal.h"
#include "icons_lucide.h"

struct NVGcontext;

namespace FHUI
{

enum FontId
{
    FontRegular = 0,     // body text with icons
    FontBold,            // headings, labels
    FontSmall,           // secondary text
    FontTitle,           // titles of panels
    FontIconLarge,       // icons of the ribbon
    FontMono,            // code
    FontCount
};

struct Palette
{
    ImVec4 accent;
    ImVec4 accent_hover;
    ImVec4 accent_soft;      // light tint of the accent (selected rows)
    ImVec4 accent_pressed;   // the accent while pressed
    ImVec4 on_accent;        // text and icons on the accent
    ImVec4 background;       // the window, between the panels
    ImVec4 surface;          // the panels
    ImVec4 raised;           // what opens over them: menus, dialogs, the ribbon while it is not kept open
    ImVec4 field;            // fields and buttons
    ImVec4 surface_hover;
    ImVec4 surface_pushed;
    ImVec4 border;
    ImVec4 text;
    ImVec4 text_secondary;
    ImVec4 text_disabled;
    ImVec4 success;
    ImVec4 warning;
    ImVec4 error;
    bool light = true;
};

// initialize fonts and style (call once after ImGui::CreateContext), scale is the content scale of the monitor
void Init(float scale, bool light);
// switch theme at runtime
void SetTheme(bool light);
// the theme of the settings (dark when none was chosen), and the background of a theme: known before the interface is
// there, for the window at the start
bool SavedThemeIsLight();
ImVec4 ThemeBackground(bool light);
// gives an area that was drawn already (the map) round corners: what is outside them gets the colour
void RoundCorners(ImDrawList * dl, const ImVec2 & min, const ImVec2 & max, float radius, const ImVec4 & color);
bool IsLight();
const Palette & Colors();
float Scale();
// the layout of small windows and screens (set by the shell every frame): the ribbon with icons only, its group names
// left out, less room everywhere
void SetCompact(bool compact);
// the buttons drawn now are those of the ribbon (small in the compact layout; elsewhere they keep their names)
void SetRibbonArea(bool in);
bool Compact();
// a touch screen (the page of the browser says so, or the setting): larger targets, drags scroll
bool Touch();
void SetTouch(bool touch);
// the mouse is a finger now: a touch screen as above, or a finger on the screen of a desktop (Dear ImGui is told where
// a press comes from); things on the map are then hit from further away (HitScale times), and double taps may wander
bool Finger();
float HitScale();
// a size for a window of the interface that fits on the screen (at most 96% of it)
ImVec2 FitScreen(ImVec2 size);
ImFont * Font(FontId id);
// the folder with the data of the application (fonts, images), data/ next to the program or above it
std::string DataFolder();

// images of data/img as textures (cached), 0 when the image is not there
ImTextureID Image(const std::string & name, ImVec2 * size = nullptr);
// the same for a picture with dark lines or letters (the logo, the hazards): lighter in the dark theme
ImTextureID ThemeImage(const std::string & name, ImVec2 * size = nullptr);
// an image file as a texture (cached by its path and time), 0 when it can not be read
ImTextureID ImageFile(const std::string & path, ImVec2 * size = nullptr);
// draws one of them, sharp: on whole pixels of the screen, an icon from a copy of exactly its size
void DrawImage(ImDrawList * dl, ImTextureID img, const ImVec2 & pos, const ImVec2 & size, ImU32 tint = IM_COL32_WHITE, float rounding = 0.0f);
// the same as an item of the window, for ImGui::Image
void ImageItem(ImTextureID img, const ImVec2 & size);
// an icon of the icon font around a point, sharp at every size and on every screen
void DrawIcon(ImDrawList * dl, const ImVec2 & center, float size, ImU32 col, const char * icon);
// the icon image of a hazard (flood, slide, wind, ...)
ImTextureID HazardImage(const std::string & hazard, ImVec2 * size = nullptr);
// the nanovg context used to load images (images are loaded through nanovg so they share its texture handling)
void SetImageContext(NVGcontext * ctx);

// --- animation ---

// a value that follows target smoothly (about a tenth of a second) for the item id: hover, press and selection fade
// in and out instead of switching; asks the window for frames while it moves (fhframepacing.h)
float Anim(ImGuiID id, float target, float speed = 16.0f);
// a mix of two colours (t 0: a, 1: b)
ImVec4 Mix(const ImVec4 & a, const ImVec4 & b, float t);

// --- widgets ---

// a large button of the ribbon: icon above the label
bool RibbonButton(const char * icon, const char * label, bool active = false, const char * tooltip = nullptr, bool enabled = true);
// a ribbon button with an image (the hazard icons)
bool RibbonImageButton(ImTextureID img, const char * label, bool active = false, const char * tooltip = nullptr);
// a separator between groups of ribbon buttons, with the group name below
void RibbonGroupEnd(const char * name);
void RibbonGroupBegin();

// the layout of the ribbon: the groups that do not fit go to a menu at the right ("More"). The buttons of a tab are drawn
// between RibbonLayoutBegin and RibbonLayoutEnd: in the ribbon (RibbonInRibbon) only the groups that fit in width are
// shown, in the menu (RibbonInMenu, the same drawing code called again in the popup) only the others, each group on a
// row. Every group is measured every frame (also hidden ones, drawn outside the window), so the split follows the size
// of the window without any per button code. key: the tab (a group index of one tab is not one of another).
// On a page (RibbonInPage: the menu of a phone) every button is a row with its name and what it does, every group has
// its name above it: the same drawing code again, so whatever is in the ribbon, also of a module, is on a phone too.
enum RibbonPlace { RibbonInRibbon = 0, RibbonInMenu = 1, RibbonInPage = 2 };
void RibbonLayoutBegin(const std::string & key, float width, RibbonPlace place);
// true when groups did not fit (a "More" menu is needed)
bool RibbonLayoutEnd();
// the width the "More" button takes at the right of the ribbon
float RibbonMoreWidth();
// for a group that shows as many buttons as fit (such as the categories): the width from where the group starts to the
// right end of the ribbon (also when the group is measured outside the window), and whether it is drawn in the "More"
// menu (then all buttons, a few per row)
float RibbonGroupAvail();
bool RibbonInMenuNow();
bool RibbonInPageNow();
// a button of the ribbon on a page was clicked since the last call
bool RibbonPageClicked();
// small square icon button (toolbars, rows)
bool IconButton(const char * icon, const char * tooltip = nullptr, bool active = false, float size = 0.0f);
// a button in the accent color
bool PrimaryButton(const char * label, const ImVec2 & size = ImVec2(0,0));
// a button with a border (secondary action)
bool SecondaryButton(const char * label, const ImVec2 & size = ImVec2(0,0));
// a heading of a section in a panel
void SectionHeader(const char * text);
// the next window (popup, modal) at most a part of the window of the program (85%), so it always fits
inline void CapNextWindow(float frac = 0.85f)
{
    ImVec2 v = ImGui::GetMainViewport()->Size;
    ImGui::SetNextWindowSizeConstraints(ImVec2(0,0),ImVec2(v.x * frac,v.y * frac));
}
// a dialog (modal) in the middle of the window when it opens, at most a part of the window large
inline void CenterNextWindow(float frac = 0.85f)
{
    const ImGuiViewport * vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(vp->Pos.x + vp->Size.x * 0.5f,vp->Pos.y + vp->Size.y * 0.5f),ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
    CapNextWindow(frac);
}
// secondary (gray) text, wrapped
// a section of a form or panel that opens and closes: a row across the width (icon, title, a note at the right such as
// "2 changed", a chevron) with a line above it; open, its contents are indented with a line at their left. Level 0 is
// a section of a form, level 1 a smaller one inside it. The open state is kept (default_open the first time);
// force_open opens it without changing that (a search in the options). EndSection only when it returned true;
// SectionListEnd draws the line under the last section of a list.
bool BeginSection(const char * id, const char * icon, const char * title, const char * note, bool default_open, const char * tip = nullptr, int level = 0, bool force_open = false);
void EndSection();
// the row of such a section alone (the caller keeps whether it is open, and draws what is in it without an indent); true
// when it was clicked
bool SectionRow(const char * id, const char * icon, const char * title, const char * note, bool open, const char * tip = nullptr, int level = 0);
void SectionListEnd();
void TextSecondary(const char * fmt, ...);
// a small rounded label
void Badge(const char * text, const ImVec4 & color);
// a text field with a placeholder and an icon (search boxes)
bool SearchField(const char * id, std::string & value, const char * hint, float width = -1.0f);
// a tooltip after a short hover
void Tooltip(const char * text);
// a tooltip now (the item is hovered already), wrapped to fit in the window
void ShowTooltip(const std::string & text);
// the widest a tooltip is: about 26 characters of text, at most the window less a margin
float TooltipWidth();
// a row of a list (selectable with an icon, a title and an optional secondary text on the right)
bool ListRow(const char * icon, const char * title, const char * right = nullptr, bool selected = false);
// a row for an action, the same wherever something can be started (the start page, empty panels, the menu of a phone):
// the icon (or an image) at the left, the name, and below it in gray what it does (at most two lines; optional). right:
// a short text or an icon at the right. boxed: with a border, as a card
bool ActionRow(const char * icon, const char * title, const char * detail = nullptr, const char * right = nullptr, bool boxed = false, ImTextureID image = 0, bool active = false, bool enabled = true);
// start and end of a card (rounded area with a border)
void BeginCard(const char * id, const ImVec2 & size = ImVec2(0,0));
void EndCard();
// a spinner for things that run
void Spinner(float radius);

}

#endif // FHUI_H
