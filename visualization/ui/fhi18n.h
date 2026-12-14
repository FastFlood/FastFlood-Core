#ifndef FHI18N_H
#define FHI18N_H

/*
 * The language of the interface: the main items (the ribbon, the panels and their headers, buttons, the forms of the
 * hazard models, the results, the settings) in English, Dutch, German, French, Spanish, Portuguese, Italian, Chinese or
 * Japanese. Not the documentation, the scripts, the names of tools and their parameters in scripts, or messages of the
 * models.
 *
 *  - Tr(text): the text in the language of the interface (the text itself when it has no translation)
 *  - Label(text): the same for a label with an icon before it ("<icon>  Save") or an id after it ("Save##x"): only the
 *    words are translated, the id stays, so the widget keeps its state when the language changes
 *  - the translations are in the program (fhi18n_tables.cpp); a file translations/<code>.json in the settings folder
 *    ({"English text": "translation", ...}) adds or replaces them
 * The helpers of fhui (buttons, ribbon buttons, section headers, secondary text, tooltips, panels) translate their
 * texts, so most of the interface follows without changes at the places that use them.
 */

#include <string>
#include <vector>

namespace fhi18n
{

struct Language
{
    const char * code;
    const char * name;          // in the language itself
};

const std::vector<Language> & Languages();
// the language (code, "en" by default), from the settings at the first call
const std::string & Current();
// sets the language (keep: and keeps it in the settings)
void Set(const std::string & code, bool keep = true);
const char * Tr(const char * en);
// widget: an ImGui widget (the English stays its id); else text that is only drawn
std::string Label(const char * label, bool widget = true);
inline std::string Label(const std::string & label, bool widget = true) { return Label(label.c_str(),widget); }
inline std::string Text(const char * text) { return Label(text,false); }

}

#endif
