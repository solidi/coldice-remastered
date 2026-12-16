/***
*
*	Copyright (c) 1996-2002, Valve LLC. All rights reserved.
*	
*	This product contains software technology licensed from Id 
*	Software, Inc. ("Id Technology").  Id Technology (c) 1996 Id Software, Inc. 
*	All Rights Reserved.
*
*   Use, distribution, and modification of this source code and/or resulting
*   object code is restricted to non-commercial enhancements to products from
*   Valve LLC.  All other use, distribution, or modification is prohibited
*   without written permission from Valve LLC.
*
****/
//
// text_message.cpp
//
// implementation of CHudTextMessage class
//
// this class routes messages through titles.txt for localisation
//

#include "hud.h"
#include "cl_util.h"
#include <string.h>
#include <stdio.h>
#include <ctype.h>
#include "parsemsg.h"

#include "vgui_TeamFortressViewport.h"

DECLARE_MESSAGE( m_TextMessage, TextMsg );

int CHudTextMessage::Init(void)
{
	HOOK_MESSAGE( TextMsg );

	m_iFlags |= HUD_ACTIVE | HUD_INTERMISSION;

	gHUD.AddHudElem( this );

	Reset();

	return 1;
};

int CHudTextMessage::VidInit( void )
{
	Reset();
	return 1;
}

void CHudTextMessage::Reset( void )
{
	m_szCenterPrint[0] = 0;
	m_flCenterPrintEnd = 0;
}

static bool HasNonAscii( const char *text )
{
	for ( const unsigned char *p = (const unsigned char *)text; *p; p++ )
	{
		if ( *p >= 0x80 )
			return true;
	}
	return false;
}

void CHudTextMessage::SetCenterPrint( const char *text )
{
	if ( !text || !text[0] || !HasNonAscii( text ) )
	{
		// ASCII keeps the engine's center print; it also clears ours.
		m_szCenterPrint[0] = 0;
		m_flCenterPrintEnd = 0;
		CenterPrint( text ? text : "" );
		return;
	}

	safe_strcpy( m_szCenterPrint, text, sizeof( m_szCenterPrint ) );
	float hold = gEngfuncs.pfnGetCvarFloat( "scr_centertime" );
	m_flCenterPrintEnd = gHUD.m_flTime + ( hold > 0 ? hold : 2.0f );
	CenterPrint( "" );
}

void CHudTextMessage::DrawCenterPrint( float flTime )
{
	if ( !m_szCenterPrint[0] )
		return;

	if ( flTime >= m_flCenterPrintEnd || flTime < m_flCenterPrintEnd - 30.0f )
	{
		Reset();
		return;
	}

	int r, g, b;
	UnpackRGB( r, g, b, HudColor() );
	float left = m_flCenterPrintEnd - flTime;
	if ( left < 0.5f )
		ScaleColors( r, g, b, (int)( 255 * ( left / 0.5f ) ) );

	int lineHeight = gHUD.m_iFontHeight > 0 ? gHUD.m_iFontHeight : 16;
	int y = (int)( ScreenHeight * 0.35f );
	char line[256];
	for ( const char *p = m_szCenterPrint; *p; )
	{
		int n = 0;
		for ( ; *p && *p != '\n' && n < (int)sizeof( line ) - 1; p++ )
			line[n++] = *p;
		line[n] = 0;
		if ( *p == '\n' )
			p++;

		if ( n )
			gHUD.DrawHudString( ( ScreenWidth - gHUD.HudStringWidth( line ) ) / 2, y, ScreenWidth, line, r, g, b );
		y += lineHeight;
	}
}

// Searches through the string for any msg names (indicated by a '#')
// any found are looked up in titles.txt and the new message substituted
// the new value is pushed into dst_buffer
char *CHudTextMessage::LocaliseTextString( const char *msg, char *dst_buffer, int buffer_size )
{
	char *dst = dst_buffer;
	for ( char *src = (char*)msg; *src != 0 && buffer_size > 0; buffer_size-- )
	{
		if ( *src == '#' )
		{
			// cut msg name out of string
			static char word_buf[255];
			char *wdst = word_buf, *word_start = src;
			for ( ++src ; (*src >= 'A' && *src <= 'z') || (*src >= '0' && *src <= '9'); wdst++, src++ )
			{
				*wdst = *src;
			}
			*wdst = 0;

			// lookup msg name in titles.txt
			client_textmessage_t *clmsg = TextMessageGet( word_buf );
			if ( !clmsg || !(clmsg->pMessage) )
			{
				src = word_start;
				*dst = *src;
				dst++, src++;
				continue;
			}

			// copy string into message over the msg name
			for ( char *wsrc = (char*)clmsg->pMessage; *wsrc != 0; wsrc++, dst++ )
			{
				*dst = *wsrc;
			}
			*dst = 0;
		}
		else
		{
			*dst = *src;
			dst++, src++;
			*dst = 0;
		}
	}

	dst_buffer[buffer_size-1] = 0; // ensure null termination
	return dst_buffer;
}

// As above, but with a local static buffer
char *CHudTextMessage::BufferedLocaliseTextString( const char *msg )
{
	static char dst_buffer[1024];
	LocaliseTextString( msg, dst_buffer, 1024 );
	return dst_buffer;
}

// Simplified version of LocaliseTextString;  assumes string is only one word
char *CHudTextMessage::LookupString( const char *msg, int *msg_dest )
{
	if ( !msg )
		return "";

	// '#' character indicates this is a reference to a string in titles.txt, and not the string itself
	if ( msg[0] == '#' ) 
	{
		// this is a message name, so look up the real message
		client_textmessage_t *clmsg = TextMessageGet( msg+1 );

		if ( !clmsg || !(clmsg->pMessage) )
			return (char*)msg; // lookup failed, so return the original string
		
		if ( msg_dest )
		{
			// check to see if titles.txt info overrides msg destination
			// if clmsg->effect is less than 0, then clmsg->effect holds -1 * message_destination
			if ( clmsg->effect < 0 )  // 
				*msg_dest = -clmsg->effect;
		}

		return (char*)clmsg->pMessage;
	}
	else
	{  // nothing special about this message, so just return the same string
		return (char*)msg;
	}
}

void StripEndNewlineFromString( char *str )
{
	int s = strlen( str ) - 1;
	if ( str[s] == '\n' || str[s] == '\r' )
		str[s] = 0;
}

// Looks up a titles.txt entry (name without '#') as a single line for labels.
// Returns fallback when the entry is missing, e.g. an older titles.txt.
const char *CHudTextMessage::LookupLine( const char *msg_name, const char *fallback )
{
	static char szLines[4][256];
	static int iNext = 0;

	client_textmessage_t *clmsg = TextMessageGet( msg_name );
	if ( !clmsg || !clmsg->pMessage || !clmsg->pMessage[0] )
		return fallback;

	char *dst = szLines[iNext];
	iNext = ( iNext + 1 ) % 4;
	safe_strcpy( dst, clmsg->pMessage, sizeof( szLines[0] ) );
	for ( char *ch = dst; *ch; ch++ )
	{
		if ( *ch == '\r' || *ch == '\n' )
		{
			*ch = 0;
			break;
		}
	}
	return dst;
}

// Like LookupLine, but keeps every line ("\r\n" -> "\n", trailing newline removed).
// Templates may contain %s only; callers format them with string arguments.
const char *CHudTextMessage::LookupText( const char *msg_name, const char *fallback )
{
	static char szTexts[8][256];
	static int iNext = 0;

	client_textmessage_t *clmsg = TextMessageGet( msg_name );
	if ( !clmsg || !clmsg->pMessage || !clmsg->pMessage[0] )
		return fallback;

	char *dst = szTexts[iNext];
	iNext = ( iNext + 1 ) % 8;
	int n = 0;
	for ( const char *src = clmsg->pMessage; *src && n < (int)sizeof( szTexts[0] ) - 1; src++ )
	{
		if ( *src != '\r' )
			dst[n++] = *src;
	}
	while ( n > 0 && dst[n - 1] == '\n' )
		n--;
	dst[n] = 0;
	return dst;
}

// The CI_VguiCharset entry of the mounted titles.txt picks the VGUI1 charset: "latin"
// (German, Spanish overlays) keeps the stock Latin-1 glyphs of the bitmap fonts, anything
// else (English, Russian) gets Cyrillic in cells C0-FF. Not cached until titles.txt answers.
bool VguiCharsetIsLatin( void )
{
	static int iLatin = -1;
	if ( iLatin < 0 )
	{
		client_textmessage_t *clmsg = TextMessageGet( "CI_VguiCharset" );
		if ( !clmsg || !clmsg->pMessage )
			return false;
		iLatin = !strncmp( clmsg->pMessage, "latin", 5 ) ? 1 : 0;
	}
	return iLatin == 1;
}

// VGUI1 lays out and draws text one glyph per byte with engine-side widths, so a
// two-byte UTF-8 letter leaves a letter-wide gap. VGUI1 text is therefore converted
// to one byte per letter: Windows-1251 (А-я = 0xC0-0xFF, Ё = 0xA8, ё = 0xB8) when the
// bitmap fonts carry Cyrillic in those cells (cyrillic_glyphs.cpp), or Latin-1/Windows-1252
// (U+00A0-U+00FF, e.g. ä ß ñ ¿) with the stock fonts (VguiCharsetIsLatin). The HUD, chat
// and console keep UTF-8. Other multi-byte UTF-8 characters become '?'; bytes that are
// not valid UTF-8 are kept.
char *Utf8ToVgui( char *text )
{
	if ( !text )
		return text;

	const bool latin = VguiCharsetIsLatin();
	unsigned char *src = (unsigned char *)text, *dst = (unsigned char *)text;
	while ( *src )
	{
		unsigned char c = src[0], c1 = src[1];
		if ( latin )
		{
			if ( ( c == 0xC2 && c1 >= 0xA0 && c1 <= 0xBF ) || ( c == 0xC3 && c1 >= 0x80 && c1 <= 0xBF ) )
			{
				*dst++ = (unsigned char)( ( ( c & 0x03 ) << 6 ) | ( c1 & 0x3F ) );
				src += 2;
				continue;
			}
		}
		else if ( c == 0xD0 && c1 >= 0x90 && c1 <= 0xBF ) { *dst++ = (unsigned char)( 0xC0 + c1 - 0x90 ); src += 2; continue; }
		else if ( c == 0xD1 && c1 >= 0x80 && c1 <= 0x8F ) { *dst++ = (unsigned char)( 0xF0 + c1 - 0x80 ); src += 2; continue; }
		else if ( c == 0xD0 && c1 == 0x81 ) { *dst++ = 0xA8; src += 2; continue; }
		else if ( c == 0xD1 && c1 == 0x91 ) { *dst++ = 0xB8; src += 2; continue; }

		if ( c >= 0xC2 && c <= 0xF4 && ( c1 & 0xC0 ) == 0x80 )
		{
			int len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2, i = 1;
			while ( i < len && ( src[i] & 0xC0 ) == 0x80 )
				i++;
			if ( i == len ) { *dst++ = '?'; src += len; }
			else *dst++ = *src++;
		}
		else
			*dst++ = *src++;
	}
	*dst = 0;
	return text;
}

static const char *CopyForVgui( const char *text )
{
	static char szVgui[8][256];
	static int iNext = 0;

	char *dst = szVgui[iNext];
	iNext = ( iNext + 1 ) % 8;
	safe_strcpy( dst, text ? text : "", sizeof( szVgui[0] ) );
	return Utf8ToVgui( dst );
}

const char *CHudTextMessage::VguiLine( const char *msg_name, const char *fallback )
{
	return CopyForVgui( LookupLine( msg_name, fallback ) );
}

const char *CHudTextMessage::VguiText( const char *msg_name, const char *fallback )
{
	return CopyForVgui( LookupText( msg_name, fallback ) );
}

char *CHudTextMessage::BufferedLocaliseVgui( const char *msg )
{
	return Utf8ToVgui( BufferedLocaliseTextString( msg ) );
}

char *CHudTextMessage::LocaliseVgui( const char *msg, char *dst_buffer, int buffer_size )
{
	return Utf8ToVgui( LocaliseTextString( msg, dst_buffer, buffer_size ) );
}

// Chat messages arrive as "[HH:MM] <msg>" (UTIL_ClientPrintAll/ClientPrint in dlls/util.cpp).
// When <msg> is a titles.txt token, copies the timestamp into prefix and returns the token.
static const char *SplitTimestampPrefix( const char *msg, char *prefix, int prefix_size )
{
	prefix[0] = 0;
	if ( !msg || strlen( msg ) < 9 || prefix_size < 9 )
		return msg;

	const unsigned char *m = (const unsigned char *)msg;
	if ( m[0] == '[' && isdigit( m[1] ) && isdigit( m[2] ) && m[3] == ':' &&
		isdigit( m[4] ) && isdigit( m[5] ) && m[6] == ']' && m[7] == ' ' && m[8] == '#' )
	{
		memcpy( prefix, msg, 8 );
		prefix[8] = 0;
		return msg + 8;
	}
	return msg;
}

// titles.txt entries keep their file line endings ("\r\n" in CRLF files, the last '\n' is cut by the engine).
// Collapses "\r\n" to '\n', turns any remaining '\r' into '\n', and optionally guarantees a trailing '\n'.
static char *NormalizeNewlines( char *str, int buffer_size, bool ensure_trailing )
{
	char *dst = str;
	for ( char *src = str; *src; src++ )
	{
		if ( *src == '\r' )
		{
			if ( src[1] == '\n' )
				continue;
			*dst++ = '\n';
		}
		else
			*dst++ = *src;
	}
	*dst = 0;

	int len = dst - str;
	if ( ensure_trailing && len > 0 && str[len - 1] != '\n' && len + 1 < buffer_size )
	{
		str[len] = '\n';
		str[len + 1] = 0;
	}
	return str;
}

// Message handler for text messages
// displays a string, looking them up from the titles.txt file, which can be localised
// parameters:
//   byte:   message direction  ( HUD_PRINTCONSOLE, HUD_PRINTNOTIFY, HUD_PRINTCENTER, HUD_PRINTTALK )
//   string: message
// optional parameters:
//   string: message parameter 1
//   string: message parameter 2
//   string: message parameter 3
//   string: message parameter 4
// any string that starts with the character '#' is a message name, and is used to look up the real message in titles.txt
// the next (optional) one to four strings are parameters for that string (which can also be message names if they begin with '#')
int CHudTextMessage::MsgFunc_TextMsg( const char *pszName, int iSize, void *pbuf )
{
	BEGIN_READ( pbuf, iSize );

	int msg_dest = READ_BYTE();

#define MSG_BUF_SIZE 256
	static char szBuf[6][MSG_BUF_SIZE];
	char szPrefix[16];
	const char *msg_body = SplitTimestampPrefix( READ_STRING(), szPrefix, sizeof( szPrefix ) );
	char *msg_text = LookupString( msg_body, &msg_dest );
	safe_sprintf( szBuf[0], MSG_BUF_SIZE, "%s%s", szPrefix, msg_text );
	msg_text = szBuf[0];

	// keep reading strings and using C format strings for subsituting the strings into the localised text string
	char *sstr1 = LookupString( READ_STRING() );
	sstr1 = safe_strcpy( szBuf[1], sstr1 , MSG_BUF_SIZE);
	StripEndNewlineFromString( sstr1 );  // these strings are meant for subsitution into the main strings, so cull the automatic end newlines
	char *sstr2 = LookupString( READ_STRING() );
	sstr2 = safe_strcpy( szBuf[2], sstr2 , MSG_BUF_SIZE);
	StripEndNewlineFromString( sstr2 );
	char *sstr3 = LookupString( READ_STRING() );
	sstr3 = safe_strcpy( szBuf[3], sstr3 , MSG_BUF_SIZE);
	StripEndNewlineFromString( sstr3 );
	char *sstr4 = LookupString( READ_STRING() );
	sstr4 = safe_strcpy( szBuf[4], sstr4 , MSG_BUF_SIZE);
	StripEndNewlineFromString( sstr4 );
	char *psz = szBuf[5];

	if ( gViewPort && gViewPort->AllowedToPrintText() == FALSE )
		return 1;

	switch ( msg_dest )
	{
	case HUD_PRINTCENTER:
		safe_sprintf( psz, MSG_BUF_SIZE, msg_text, sstr1, sstr2, sstr3, sstr4 );
		SetCenterPrint( NormalizeNewlines( psz, MSG_BUF_SIZE, false ) );
		break;

	case HUD_PRINTNOTIFY:
		psz[0] = 1;  // mark this message to go into the notify buffer
		safe_sprintf( psz+1, MSG_BUF_SIZE - 1, msg_text, sstr1, sstr2, sstr3, sstr4 );
		ConsolePrint( NormalizeNewlines( psz, MSG_BUF_SIZE, true ) );
		break;

	case HUD_PRINTTALK:
		safe_sprintf( psz, MSG_BUF_SIZE, msg_text, sstr1, sstr2, sstr3, sstr4 );
		gHUD.m_SayText.SayTextPrint( NormalizeNewlines( psz, MSG_BUF_SIZE, true ), MSG_BUF_SIZE );
		break;

	case HUD_PRINTCONSOLE:
		safe_sprintf( psz, MSG_BUF_SIZE, msg_text, sstr1, sstr2, sstr3, sstr4 );
		ConsolePrint( NormalizeNewlines( psz, MSG_BUF_SIZE, true ) );
		break;
	}

	return 1;
}
