#ifndef FHCLIPBOARD_H
#define FHCLIPBOARD_H

/*
 * Files and images between the application and the other programs of the computer:
 *  - FHCopyFilesToClipboard: files on the clipboard, to paste them in a folder (Explorer, Finder): Windows puts the files
 *    themselves (CF_HDROP), other systems their paths as text
 *  - FHDragFilesOut: files dragged out of the application to a folder or another program (Windows; elsewhere false)
 *  - FHCopyImageToClipboard: an image (RGB) on the clipboard, to paste it in a document or mail (Windows; elsewhere false)
 *  - FHPastedFiles: the files of the clipboard (Windows: copied in Explorer; elsewhere text lines that are files)
 * Only system libraries are used (ole32, shell32 and user32 on Windows).
 */

#include <string>
#include <vector>

// the files on the clipboard, to paste them in a folder (Windows; elsewhere false)
bool FHCopyFilesToClipboard(const std::vector<std::string> & files);

// files dragged out of the application (blocks until they are dropped); Windows only, elsewhere false
bool FHDragFilesOut(const std::vector<std::string> & files);

// an image (rows from the top, 3 bytes per pixel) on the clipboard; Windows only, elsewhere false
bool FHCopyImageToClipboard(int w, int h, const unsigned char * rgb);

// the files on the clipboard (copied in a file manager); otherwise the lines of the text that are existing files
std::vector<std::string> FHPastedFiles(const std::string & clipboard_text);

#endif // FHCLIPBOARD_H
