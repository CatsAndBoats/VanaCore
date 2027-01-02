#pragma once

#include <windows.h>

// PlayOnline's saved logins (usr\all\login_w.bin, and noramim.bin, the key they're written with), kept whole while several
// PlayOnlines run. PlayOnline was made to run once: it opens the file so that no other program can read it while it writes,
// nor write while it reads, and takes any failure to open it as "there is no file": it makes a new, empty one in its place.
// With several starting together one opens it just as another has it open. If the other still had it a moment later the new
// file couldn't be made either, and only that PlayOnline's member list was empty until it was closed; if the other had let
// go, every saved login was gone. VanaCore waits for the other to be done and opens it then, and where it still can't be
// read, doesn't let PlayOnline write over it.
namespace vanacore::pollist {

// app.dll (or appEU.dll) as it loads, before its DllMain
void on_app(HMODULE module);

} // namespace vanacore::pollist
