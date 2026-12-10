//
// cyrillic_glyphs.cpp
//
// Adds Cyrillic to the VGUI1 bitmap fonts (gfx/vgui/fonts/<res>_<scheme>.tga). VGUI1
// text is converted to Windows-1251 by Utf8ToVgui (text_message.cpp), so each letter is
// one byte and gets one glyph cell. Windows GDI renders the letters; kept in its own file
// because the SDK headers (common/PlatformHeaders.h) include windows.h with NOGDI.
//

#ifdef _WIN32

#include <windows.h>
#include <string.h>
#include <stdlib.h>

#include "cyrillic_glyphs.h"

// Glyph i: Windows-1251 byte and the Unicode letter drawn in that cell.
// А-я are 0xC0-0xFF (U+0410-U+044F); Ё is 0xA8 (U+0401), ё is 0xB8 (U+0451).
static int CyrillicCell( int i )
{
	return i < 64 ? 0xC0 + i : ( i == 64 ? 0xA8 : 0xB8 );
}

static WCHAR CyrillicLetter( int i )
{
	return (WCHAR)( i < 64 ? 0x0410 + i : ( i == 64 ? 0x0401 : 0x0451 ) );
}

// One GDI font and a top-down 32-bit DIB to render single glyphs into.
class CGlyphCanvas
{
public:
	CGlyphCanvas( const char *fontName, int fontHeight, int weight, int wide, int tall, int fontWidth = 0 )
		: m_dc( NULL ), m_bmp( NULL ), m_font( NULL ), m_oldBmp( NULL ), m_oldFont( NULL ), m_pBits( NULL ),
		  m_wide( wide ), m_tall( tall )
	{
		m_dc = CreateCompatibleDC( NULL );
		if ( !m_dc )
			return;

		BITMAPINFO bmi;
		memset( &bmi, 0, sizeof( bmi ) );
		bmi.bmiHeader.biSize = sizeof( BITMAPINFOHEADER );
		bmi.bmiHeader.biWidth = wide;
		bmi.bmiHeader.biHeight = -tall; // top-down
		bmi.bmiHeader.biPlanes = 1;
		bmi.bmiHeader.biBitCount = 32;
		bmi.bmiHeader.biCompression = BI_RGB;
		m_bmp = CreateDIBSection( m_dc, &bmi, DIB_RGB_COLORS, &m_pBits, NULL, 0 );
		m_font = CreateFontA( fontHeight, fontWidth, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_PRECIS,
			CLIP_DEFAULT_PRECIS, NONANTIALIASED_QUALITY, DEFAULT_PITCH, fontName && fontName[0] ? fontName : "Arial" );
		if ( !m_bmp || !m_pBits || !m_font )
			return;

		m_oldBmp = SelectObject( m_dc, m_bmp );
		m_oldFont = SelectObject( m_dc, m_font );
		SetTextColor( m_dc, RGB( 255, 255, 255 ) );
		SetBkMode( m_dc, TRANSPARENT );
	}

	~CGlyphCanvas()
	{
		if ( m_oldFont )
			SelectObject( m_dc, m_oldFont );
		if ( m_oldBmp )
			SelectObject( m_dc, m_oldBmp );
		if ( m_font )
			DeleteObject( m_font );
		if ( m_bmp )
			DeleteObject( m_bmp );
		if ( m_dc )
			DeleteDC( m_dc );
	}

	bool IsValid() const { return m_oldFont != NULL; }

	int AverageCharWidth() const
	{
		TEXTMETRICA tm;
		return GetTextMetricsA( m_dc, &tm ) ? tm.tmAveCharWidth : 0;
	}

	// Draws one glyph at (x, y) on a cleared canvas and returns its ink box (false if empty).
	bool Draw( WCHAR wc, int x, int y, int &minX, int &maxX, int &minY, int &maxY, int &ink )
	{
		memset( m_pBits, 0, m_wide * m_tall * 4 );
		TextOutW( m_dc, x, y, &wc, 1 );
		GdiFlush();

		minX = m_wide; maxX = -1; minY = m_tall; maxY = -1; ink = 0;
		for ( int py = 0; py < m_tall; py++ )
		{
			for ( int px = 0; px < m_wide; px++ )
			{
				if ( !Ink( px, py ) )
					continue;
				ink++;
				if ( px < minX ) minX = px;
				if ( px > maxX ) maxX = px;
				if ( py < minY ) minY = py;
				if ( py > maxY ) maxY = py;
			}
		}
		return maxX >= minX;
	}

	bool Ink( int x, int y ) const { return ( ( (const unsigned int *)m_pBits )[y * m_wide + x] & 0x00FFFFFF ) != 0; }

private:
	HDC m_dc;
	HBITMAP m_bmp;
	HFONT m_font;
	HGDIOBJ m_oldBmp, m_oldFont;
	void *m_pBits;
	int m_wide, m_tall;
};

// Extra pixels between Cyrillic letters in VGUI1. The engine advances each byte by its own
// width for that cell, so the gap grows only by drawing the letter narrower.
#define CYRILLIC_EXTRA_SPACING 2

// Renders А-я into CYRILLIC_GLYPH_COUNT cells of cellWide x cellTall (1 = ink), each
// cropped to its ink and starting at column 0; pWidths receives the ink widths.
// Each letter is drawn with the widest condensed font that makes it CYRILLIC_EXTRA_SPACING
// pixels narrower than its natural width.
static bool RenderCyrillicGlyphs( const char *fontName, int fontHeight, int weight, int yOffset, int cellWide,
	int cellTall, unsigned char *pCells, int *pWidths )
{
	if ( fontHeight <= 0 || cellTall <= 0 || cellWide <= fontHeight )
		return false;

	weight = weight > 0 ? weight : FW_NORMAL;
	const int pad = fontHeight / 4 + 1; // room for glyphs with a negative left bearing
	int target[CYRILLIC_GLYPH_COUNT];
	bool done[CYRILLIC_GLYPH_COUNT];
	int avgWide = 0;

	{
		CGlyphCanvas canvas( fontName, fontHeight, weight, cellWide, cellTall );
		if ( !canvas.IsValid() )
			return false;
		avgWide = canvas.AverageCharWidth();
		for ( int i = 0; i < CYRILLIC_GLYPH_COUNT; i++ )
		{
			int minX, maxX, minY, maxY, ink;
			done[i] = !canvas.Draw( CyrillicLetter( i ), pad, yOffset, minX, maxX, minY, maxY, ink );
			target[i] = done[i] ? 0 : maxX - minX + 1 - CYRILLIC_EXTRA_SPACING;
			if ( done[i] )
			{
				memset( &pCells[i * cellWide * cellTall], 0, cellWide * cellTall );
				pWidths[i] = fontHeight / 3;
			}
		}
	}

	const int minWide = avgWide / 2 > 1 ? avgWide / 2 : 1;
	for ( int fontWidth = avgWide; fontWidth >= minWide; fontWidth-- )
	{
		CGlyphCanvas canvas( fontName, fontHeight, weight, cellWide, cellTall, fontWidth );
		if ( !canvas.IsValid() )
			continue;

		const bool last = fontWidth == minWide;
		for ( int i = 0; i < CYRILLIC_GLYPH_COUNT; i++ )
		{
			if ( done[i] )
				continue;

			int minX, maxX, minY, maxY, ink;
			if ( !canvas.Draw( CyrillicLetter( i ), pad, yOffset, minX, maxX, minY, maxY, ink ) )
				continue;
			if ( maxX - minX + 1 > target[i] && !last )
				continue;

			// Crop to the ink so every glyph starts at column 0, like the bitmap fonts.
			unsigned char *cell = &pCells[i * cellWide * cellTall];
			memset( cell, 0, cellWide * cellTall );
			pWidths[i] = maxX - minX + 1;
			for ( int y = 0; y < cellTall; y++ )
			{
				for ( int x = minX; x <= maxX; x++ )
					cell[y * cellWide + ( x - minX )] = canvas.Ink( x, y ) ? 1 : 0;
			}
			done[i] = true;
		}
	}

	for ( int i = 0; i < CYRILLIC_GLYPH_COUNT; i++ )
	{
		if ( !done[i] ) // no condensed font drew it; leave the cell blank rather than garbage
		{
			memset( &pCells[i * cellWide * cellTall], 0, cellWide * cellTall );
			pWidths[i] = fontHeight / 3;
		}
	}
	return avgWide > 0;
}

// Bitmap fonts are RLE 32-bit TGAs with 256 glyph cells side by side, drawn one glyph
// per byte. Writing the Cyrillic letters into the Windows-1251 cells lets VGUI1 draw the
// text produced by Utf8ToVgui; the Latin-1 letters normally in those cells are replaced.
#pragma pack( push, 1 )
struct TgaHeader
{
	unsigned char idLength, colorMapType, imageType;
	unsigned short cmapStart, cmapLength;
	unsigned char cmapDepth;
	unsigned short xOffset, yOffset, width, height;
	unsigned char pixelDepth, descriptor;
};
#pragma pack( pop )

// Picks the GDI size and weight whose Cyrillic А best matches the bitmap's Latin A
// (cap height, width, stroke weight) and the vertical offset that puts it on the same baseline.
static bool MatchBitmapStyle( const char *fontName, const unsigned int *img, int wide, int tall, int cell,
	int &bestHeight, int &bestWeight, int &bestOffset )
{
	int aMinX = cell, aMaxX = -1, aMinY = tall, aMaxY = -1, aInk = 0;
	for ( int y = 0; y < tall; y++ )
	{
		for ( int x = 0; x < cell; x++ )
		{
			if ( !img[y * wide + 'A' * cell + x] )
				continue;
			aInk++;
			if ( x < aMinX ) aMinX = x;
			if ( x > aMaxX ) aMaxX = x;
			if ( y < aMinY ) aMinY = y;
			if ( y > aMaxY ) aMaxY = y;
		}
	}
	if ( aMaxX < aMinX )
		return false;

	const int capTall = aMaxY - aMinY + 1, capWide = aMaxX - aMinX + 1;
	const int canvasTall = tall * 3, canvasWide = tall * 3;
	const int weights[] = { FW_NORMAL, FW_BOLD };
	float bestScore = 1e9f;

	for ( int w = 0; w < 2; w++ )
	{
		for ( int h = tall / 2; h <= tall * 2; h++ )
		{
			CGlyphCanvas canvas( fontName, h, weights[w], canvasWide, canvasTall );
			int minX, maxX, minY, maxY, ink;
			if ( !canvas.IsValid() || !canvas.Draw( 0x0410, tall / 2, 0, minX, maxX, minY, maxY, ink ) )
				continue;

			float score = 3.0f * abs( ( maxY - minY + 1 ) - capTall ) + 2.0f * abs( ( maxX - minX + 1 ) - capWide )
				+ 8.0f * abs( ink - aInk ) / (float)aInk;
			if ( score < bestScore )
			{
				bestScore = score;
				bestHeight = h;
				bestWeight = weights[w];
				bestOffset = aMaxY - maxY; // align baselines (bottom of A)
			}
		}
	}
	return bestScore < 1e9f;
}

bool PatchBitmapFontCyrillic( const unsigned char *pData, int dataLen, const char *fontName, int weight,
	unsigned char **ppOut, int *pOutLen )
{
	if ( !pData || dataLen < (int)sizeof( TgaHeader ) )
		return false;

	TgaHeader hdr;
	memcpy( &hdr, pData, sizeof( hdr ) );
	if ( hdr.imageType != 10 || hdr.pixelDepth != 32 || hdr.width < 256 || !hdr.height || hdr.height > 128 )
		return false;

	const int wide = hdr.width, tall = hdr.height, cell = wide / 256;
	unsigned int *img = new unsigned int[wide * tall];

	// Decode the same way the engine does: the first file row is the bottom row.
	const unsigned char *src = pData + sizeof( hdr ) + hdr.idLength, *end = pData + dataLen;
	bool ok = true;
	for ( int y = tall - 1; y >= 0 && ok; y-- )
	{
		unsigned int *line = &img[y * wide];
		for ( int x = 0; x < wide && ok; )
		{
			if ( src >= end ) { ok = false; break; }
			int run = ( *src & 0x7F ) + 1;
			bool rle = ( *src & 0x80 ) != 0;
			src++;
			if ( x + run > wide || src + ( rle ? 4 : 4 * run ) > end ) { ok = false; break; }
			for ( int i = 0; i < run; i++ )
			{
				memcpy( &line[x + i], src, 4 );
				if ( !rle )
					src += 4;
			}
			if ( rle )
				src += 4;
			x += run;
		}
	}

	int fontHeight = tall, fontWeight = weight > 0 ? weight : FW_NORMAL, yOffset = 0;
	if ( ok )
		MatchBitmapStyle( fontName, img, wide, tall, cell, fontHeight, fontWeight, yOffset );

	const int scratchWide = fontHeight * 2 + fontHeight / 4 + 1;
	unsigned char *glyphs = new unsigned char[CYRILLIC_GLYPH_COUNT * scratchWide * tall];
	int widths[CYRILLIC_GLYPH_COUNT];
	if ( ok )
		ok = RenderCyrillicGlyphs( fontName, fontHeight, fontWeight, yOffset, scratchWide, tall, glyphs, widths );

	if ( ok )
	{
		// Column 0 stays empty so letters keep a 1 pixel gap, like the Latin glyphs.
		for ( int i = 0; i < CYRILLIC_GLYPH_COUNT; i++ )
		{
			const int x0 = CyrillicCell( i ) * cell;
			const int w = widths[i];
			const int dstW = w < cell - 2 ? w : cell - 2; // squeeze the rare glyph wider than its cell
			const unsigned char *g = &glyphs[i * scratchWide * tall];
			for ( int y = 0; y < tall; y++ )
			{
				unsigned int *row = &img[y * wide + x0];
				memset( row, 0, cell * 4 );
				for ( int x = 0; x < dstW; x++ )
					row[1 + x] = g[y * scratchWide + x * w / dstW] ? 0xFFFFFFFF : 0;
			}
		}

		// Re-encode as raw RLE packets (at most 128 pixels, never crossing a row).
		const int packetsPerRow = ( wide + 127 ) / 128;
		const int outLen = (int)sizeof( hdr ) + tall * ( packetsPerRow + wide * 4 );
		unsigned char *out = new unsigned char[outLen];
		TgaHeader outHdr = hdr;
		outHdr.idLength = 0;
		memcpy( out, &outHdr, sizeof( outHdr ) );
		unsigned char *dst = out + sizeof( outHdr );
		for ( int y = tall - 1; y >= 0; y-- )
		{
			for ( int x = 0; x < wide; )
			{
				int run = wide - x < 128 ? wide - x : 128;
				*dst++ = (unsigned char)( run - 1 );
				memcpy( dst, &img[y * wide + x], run * 4 );
				dst += run * 4;
				x += run;
			}
		}
		*ppOut = out;
		*pOutLen = (int)( dst - out );
	}

	delete [] glyphs;
	delete [] img;
	return ok;
}

#endif // _WIN32
