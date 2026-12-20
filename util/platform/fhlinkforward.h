#ifndef FHLINKFORWARD_H
#define FHLINKFORWARD_H

/*
 * A link of the website (fasthazard://open?modelid=..., fhlinkhandler.h) to the FastHazard of this user that is open
 * already, instead of a second window: the browser starts fh with the link, fh gives it to the open one and ends.
 *
 *   FHForwardLink(link)       to the open FastHazard of this user: true when it took the link (then this one ends)
 *   FHListenForLinks(got)     this FastHazard takes the links of others (a thread of its own): got(text) on that
 *                             thread, for the window to show (the text is any text: check it, fhlink::Parse)
 *
 * The way is of this user alone:
 *  - Windows: a named pipe \\.\pipe\FastHazardLinks-<user>, local only; its default security lets only its owner (and
 *    the administrators) write to it, so a FastHazard of another user does not get the links of this one
 *  - Linux, macOS: a socket in the runtime folder of the user ($XDG_RUNTIME_DIR, else ~/.fasthazard), readable by the
 *    user alone, and only a peer of the same user is read
 *  - the browser: nothing (the page opens ?modelid= itself)
 * One message per connection, at most 100 kB (as fhlink::Parse takes).
 */

#include <string>
#include <functional>

bool FHForwardLink(const std::string & link);
void FHListenForLinks(std::function<void(const std::string &)> got);

#endif // FHLINKFORWARD_H
