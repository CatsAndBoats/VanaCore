#pragma once

// The Network window's byte counters, answered off the game's thread. PlayOnline's polcore.dll (reached from the game's
// thread through its function table, FFXiMain's call at +0xDAF51 in retail) asks IPHLPAPI's GetIfTable for the adapters'
// counts of bytes sent and received, the window's S and R. Windows answers that from the kernel, which takes
// milliseconds on a PC with virtual adapters (WSL, Hyper-V): a frame the game spends waiting. polcore finds GetIfTable
// by name (LoadLibrary("Iphlpapi.dll"), GetProcAddress); its GetProcAddress import is hooked to hand it a stand-in that
// copies a table a thread of VanaCore's reads every 500 ms. The first call, one with another sort order, and the first
// after 5 s without one go to Windows' own; the thread stops when the calls do.
namespace vanacore::polnet {

// From client::install, before polcore loads (as pollocks::install).
void install();

} // namespace vanacore::polnet
