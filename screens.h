// screens.h - renders the active screen mode onto the panel
#pragma once
#include <Arduino.h>

void screensBegin();      // reset state after boot
void screensRequest();    // redraw on the next loop pass
void screensTick();       // periodic work (table refresh, weather)
void screensDraw();       // render now (blocking ~20 s)
uint32_t screensLastDraw();
bool screensDirty();
