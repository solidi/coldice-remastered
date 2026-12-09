#ifndef CYRILLIC_GLYPHS_H
#define CYRILLIC_GLYPHS_H

// UTF-8 continuation bytes 0x80-0xBF carry Cyrillic А-я (see cyrillic_glyphs.cpp).
enum
{
	CYRILLIC_GLYPH_FIRST = 0x80,
	CYRILLIC_GLYPH_LAST = 0xBF,
	CYRILLIC_GLYPH_COUNT = CYRILLIC_GLYPH_LAST - CYRILLIC_GLYPH_FIRST + 1,
};

#ifdef _WIN32
// Returns a new[] copy of a VGUI1 bitmap font TGA with Cyrillic in cells 0x80-0xBF (styled to
// match the bitmap's Latin glyphs) and blank UTF-8 lead bytes 0xD0/0xD1, so UTF-8 А-я draws
// with the engine's own glyph widths.
bool PatchBitmapFontCyrillic( const unsigned char *pData, int dataLen, const char *fontName, int weight,
	unsigned char **ppOut, int *pOutLen );
#endif

#endif // CYRILLIC_GLYPHS_H
