#pragma once

#include <windows.h>

// PlayOnline's login done for the player (retail): [client] retail.slot=<n> (1 to 20, VanaCore App's profile form writes
// it; unset or 0: off, PlayOnline as it is). Once a start, when PlayOnline's member list is up, VanaCore moves its cursor to
// the n-th member (the list's order, from the top), opens it and presses Log In, as the keyboard would (Up, Down, Enter
// posted to PlayOnline's window). At the password prompt (Connect to PlayOnline) it calls what Connect runs, with the slot's
// password from Windows Credential Manager ("VanaCore/PlayOnline/slot <n>", a generic credential the App saves) in place
// of the dialog's field. An account with a One-Time Password (two-step) connects the same way when the slot has its key
// ("VanaCore/PlayOnline/slot <n>/otp", what the authenticator app was set up with): the six digits are made from it as
// the app makes them (totp.h) and go in with the password. With [client] retail.region=eu or jp the names are
// "VanaCore/PlayOnline/EU/slot <n>" and JP's: each PlayOnline has its own member list. Where Connect can't be called (another dialog) it types the
// password, and the One-Time Password, on the dialog's software keyboards and presses Connect; with a One-Time Password
// and no key saved, that one's keyboard is left open for the player. No password saved: PlayOnline asks as usual. From the
// member list on, PlayOnline gets no mouse till it's done (the mouse is held still for it, its DirectInput mouse reads
// nothing and its window's mouse messages are dropped), so a mouse moved over it can't pick another member or button; a
// login still not done a minute after the member list came up is let go, the mouse with it.
// Anything it doesn't find as it expects (another PlayOnline build, fewer members than n) ends it for this start, with a
// line in the log; it never tries twice.
namespace vanacore::pollogin {

// Reads [client] retail.slot and retail.region from `ini`. Retail only, from polviewer::install.
void install(const wchar_t* ini);

// Once a PlayOnline frame, on its thread (polviewer.cpp's frame wait)
void on_frame();

} // namespace vanacore::pollogin
