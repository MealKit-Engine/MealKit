#pragma once

// Included before every source of core/ (CMakeLists.txt). Valve's phonon.h marks its functions dllexport when STEAMAUDIO_BUILDING_CORE is set, and a
// static library with those would put them into the exports of the game's exe and keep all of it from being stripped. So the header is read once
// without the define, and the define is set after it for the sources that need it.
#include "../core/phonon.h"

#ifndef STEAMAUDIO_BUILDING_CORE
#define STEAMAUDIO_BUILDING_CORE
#endif

#include "../core/pch.h"
