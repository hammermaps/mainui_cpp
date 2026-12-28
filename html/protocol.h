/*
protocol.h - between the menu library and the program which draws the HTML menu
Copyright (C) 2026 PrimeXT contributors
SPDX-License-Identifier: GPL-3.0-or-later

The menu starts the program with two descriptors: a socket (SOCK_SEQPACKET) for
messages in both directions and shared memory for the picture. The program ends
as soon as the socket is closed.
*/
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace htmlmenu
{
constexpr int SOCKET_FD = 3;
constexpr int PICTURE_FD = 4;
constexpr int MAX_WIDTH = 3840;
constexpr int MAX_HEIGHT = 2160;

// pixels follow the header: BGRA, alpha not premultiplied, width * 4 bytes per row
struct picture_t
{
	std::atomic<uint32_t>	sequence;	// odd while the picture is written
	uint32_t		width, height;
	uint32_t		reserved;
};

constexpr size_t PICTURE_BYTES = sizeof( picture_t ) + (size_t)MAX_WIDTH * MAX_HEIGHT * 4;

enum : uint32_t
{
	// to the program
	MSG_RESIZE = 1,		// a = width, b = height
	MSG_MOUSE_MOVE,		// a = x, b = y
	MSG_MOUSE_BUTTON,	// a = x, b = y, c = button (0 left, 2 right) | down << 8
	MSG_WHEEL,		// a = x, b = y, c = delta
	MSG_KEY,		// a = windows key code, b = down
	MSG_CHAR,		// a = unicode
	MSG_VISIBLE,		// a = 0: stop drawing
	MSG_STATE,		// text = JSON object for the page
	// to the menu
	MSG_COMMAND = 100,	// text = "verb argument" from the page
};

struct message_t
{
	uint32_t	type;
	int32_t		a, b, c;
	char		text[4096];	// only as long as the string is sent
};

constexpr size_t MESSAGE_HEADER = 4 * sizeof( uint32_t );

// bytes of a message on the socket
inline size_t MessageSize( const message_t &message )
{
	size_t length = 0;
	while( length < sizeof( message.text ) - 1 && message.text[length] )
		length++;
	return MESSAGE_HEADER + length + 1;
}
}
