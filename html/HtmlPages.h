/*
HtmlPages.h - what the pages of the HTML menu ask the game for
Copyright (C) 2026 PrimeXT contributors
SPDX-License-Identifier: GPL-3.0-or-later
*/
#pragma once

#include "netadr.h"

// implemented in HtmlMenu.cpp
void HtmlSendState( const char *json );
bool HtmlInGame( void );

// implemented in HtmlPages.cpp
void HtmlPages_Command( const char *text );
// true: the key is taken as the new binding of an action
bool HtmlPages_Key( int key, bool down );
void HtmlPages_Reset( void );
// each frame after the picture of the page, whose size is given
void HtmlPages_Draw( int pageWidth, int pageHeight );
