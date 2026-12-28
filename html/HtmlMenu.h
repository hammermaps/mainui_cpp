/*
HtmlMenu.h - start page of the menu drawn from HTML by a program of its own
Copyright (C) 2026 PrimeXT contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/
#pragma once

void UI_HtmlInit( void );
void UI_HtmlShutdown( void );
// each frame; true: the page is on the screen, the usual start page is not drawn
bool UI_HtmlDraw( bool startPage );
// true: the page took the event
bool UI_HtmlKey( int key, bool down );
bool UI_HtmlChar( int ch );
bool UI_HtmlMouse( int x, int y );
