#ifndef FHPASSWORDMANAGER_H
#define FHPASSWORDMANAGER_H

/*
 * The sign-in of the account (user name and password) in the password manager of the device
 *
 *  - Android app: the Credential Manager of Android, so the password manager the user chose there (Google Password
 *    Manager, Samsung Pass, Microsoft Authenticator, Bitwarden, ...) offers a saved sign-in and asks to save a new one
 *    (android/.../MainActivity.kt, wasm/app/secure.js),
 *  - a browser (Chrome, Edge): the password manager of the browser, through the Credential Management API,
 *  - Windows, macOS, Linux: the credential store of the system (the Windows Credential Manager, the macOS Keychain,
 *    the Secret Service; fhsecretstore.h), only when the user asks for it; never a file.
 *
 *   fhpasswords::Available()        whether there is one here
 *   fhpasswords::StoreName()        its name, for the interface ("the Windows Credential Manager")
 *   fhpasswords::AsksToSave()       true when the device itself asks the user whether to save (Android, a browser);
 *                                   false when the program asks (desktop: a check box)
 *   fhpasswords::Get(done)          a saved sign-in; done(user,password,error) on some thread, user empty when none
 *   fhpasswords::Filled()           called with a sign-in that a password manager filled into the fields by itself (the
 *                                   suggestion above the keyboard of a phone, wasm/app/touch.js), on some thread; set
 *                                   by the interface
 *   fhpasswords::Save(user,pw)      saves it (or lets the device ask the user)
 *   fhpasswords::HasSaved()         desktop: whether one is saved (Android and browsers do not say)
 *   fhpasswords::Forget()           desktop: removes it
 */

#include <string>
#include <functional>

namespace fhpasswords
{

using Done = std::function<void(const std::string & user, const std::string & password, const std::string & error)>;

bool Available();
std::string StoreName();
bool AsksToSave();
void Get(Done done);
Done & Filled();
void Save(const std::string & user, const std::string & password);
bool HasSaved();
void Forget();

} // namespace fhpasswords

#endif // FHPASSWORDMANAGER_H
