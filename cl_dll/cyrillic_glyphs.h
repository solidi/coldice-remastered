#ifndef CYRILLIC_GLYPHS_H
#define CYRILLIC_GLYPHS_H

// А-я plus Ё/ё, drawn in the Windows-1251 cells of the VGUI1 bitmap fonts (see cyrillic_glyphs.cpp).
enum
{
	CYRILLIC_GLYPH_COUNT = 66,
};

#ifdef _WIN32
// Returns a new[] copy of a VGUI1 bitmap font TGA with Cyrillic in the Windows-1251 cells
// (А-я = 0xC0-0xFF, Ё = 0xA8, ё = 0xB8), styled to match the bitmap's Latin glyphs.
// VGUI1 text is converted to Windows-1251 by Utf8ToVgui (text_message.cpp).
bool PatchBitmapFontCyrillic( const unsigned char *pData, int dataLen, const char *fontName, int weight,
	unsigned char **ppOut, int *pOutLen );
#endif

#endif // CYRILLIC_GLYPHS_H
