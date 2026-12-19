#pragma once

// Crash protection on top of NickelHook's startup failsafe (see safety.cc).
// When nhui_off is true the mod stays loaded but does nothing: every hook
// passes straight through to Nickel, and Home is Nickel's own.
extern bool nhui_off;

// Called once from NickelHook's init, before Nickel builds any screen.
void nhui_safety_init();

// Called each time Home is built: once Home has run for a while, the boot
// counts as good and the crash counter is cleared.
void nhui_safety_home_shown();
