#include "autocompleter.h"


TextToolTipperI::~TextToolTipperI()
{

}

AutocompleterI::~AutocompleterI()
{

}


FileSystemAutocompleter::~FileSystemAutocompleter() {
    RemoveFolderWatch(m_Fwid);
}
