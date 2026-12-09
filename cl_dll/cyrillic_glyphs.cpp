//
// cyrillic_glyphs.cpp
//
// Renders the Cyrillic letters А-я with Windows GDI for the VGUI1 font in
// vgui_SchemeManager.cpp (CUtf8Font). Kept in its own file because the SDK
// headers (common/PlatformHeaders.h) include windows.h with NOGDI.
//

#ifdef _WIN32

#include <windows.h>
#include <string.h>

#include "cyrillic_glyphs.h"

// Byte b in 0x80-0xBF is a UTF-8 continuation byte: 0x90-0xBF after 0xD0 is
// U+0410-U+043F (А-п), 0x80-0x8F after 0xD1 is U+0440-U+044F (р-я).
static WCHAR CyrillicForContinuationByte( int b )
{
	return (WCHAR)( b < 0x90 ? 0x0440 + ( b - 0x80 ) : 0x0410 + ( b - 0x90 ) );
}

bool RenderCyrillicGlyphs( const char *fontName, int cellTall, int weight, int cellWide,
	unsigned char *pCells, int *pWidths )
{
	if ( cellTall <= 0 || cellWide <= cellTall )
		return false;

	const int pad = cellTall / 4 + 1; // room for glyphs with a negative left bearing
	bool ok = false;

	HDC dc = CreateCompatibleDC( NULL );
	if ( !dc )
		return false;

	BITMAPINFO bmi;
	memset( &bmi, 0, sizeof( bmi ) );
	bmi.bmiHeader.biSize = sizeof( BITMAPINFOHEADER );
	bmi.bmiHeader.biWidth = cellWide;
	bmi.bmiHeader.biHeight = -cellTall; // top-down
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	void *pBits = NULL;
	HBITMAP bmp = CreateDIBSection( dc, &bmi, DIB_RGB_COLORS, &pBits, NULL, 0 );
	HFONT font = CreateFontA( cellTall, 0, 0, 0, weight > 0 ? weight : FW_NORMAL, FALSE, FALSE, FALSE,
		DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH,
		fontName && fontName[0] ? fontName : "Arial" );

	if ( bmp && pBits && font )
	{
		HGDIOBJ oldBmp = SelectObject( dc, bmp );
		HGDIOBJ oldFont = SelectObject( dc, font );
		SetTextColor( dc, RGB( 255, 255, 255 ) );
		SetBkMode( dc, TRANSPARENT );

		const unsigned int *pixels = (const unsigned int *)pBits;
		for ( int i = 0; i < CYRILLIC_GLYPH_COUNT; i++ )
		{
			WCHAR wc = CyrillicForContinuationByte( CYRILLIC_GLYPH_FIRST + i );
			memset( pBits, 0, cellWide * cellTall * 4 );
			TextOutW( dc, pad, 0, &wc, 1 );
			GdiFlush();

			int minX = cellWide, maxX = -1;
			for ( int y = 0; y < cellTall; y++ )
			{
				for ( int x = 0; x < cellWide; x++ )
				{
					if ( pixels[y * cellWide + x] & 0x00FFFFFF )
					{
						if ( x < minX ) minX = x;
						if ( x > maxX ) maxX = x;
					}
				}
			}

			// Crop to the ink so every glyph starts at column 0, like the bitmap fonts.
			unsigned char *cell = &pCells[i * cellWide * cellTall];
			memset( cell, 0, cellWide * cellTall );
			if ( maxX < minX )
			{
				pWidths[i] = cellTall / 3;
				continue;
			}
			pWidths[i] = maxX - minX + 1;
			for ( int y = 0; y < cellTall; y++ )
			{
				for ( int x = minX; x <= maxX; x++ )
					cell[y * cellWide + ( x - minX )] = ( pixels[y * cellWide + x] & 0x00FFFFFF ) ? 1 : 0;
			}
		}

		SelectObject( dc, oldFont );
		SelectObject( dc, oldBmp );
		ok = true;
	}

	if ( font )
		DeleteObject( font );
	if ( bmp )
		DeleteObject( bmp );
	DeleteDC( dc );
	return ok;
}

#endif // _WIN32
