#pragma once

namespace switchu::usb {

// The SD card on a computer over USB (MTP). The server is a service of its own
// (projects/mtp, GPLv2), which runs only while this is on. It stays on over a
// game, so a long copy is not cut, until it is turned off or the console is.
enum class Link { Off, Waiting, Connected, Moving };

Link link();  // cheap: asks sm, not the card
bool start(); // these two wait for the service: for a worker thread
bool stop();
bool installed();

} // namespace switchu::usb
