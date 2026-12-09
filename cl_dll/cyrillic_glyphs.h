#ifndef CYRILLIC_GLYPHS_H
#define CYRILLIC_GLYPHS_H

// Glyphs for UTF-8 continuation bytes 0x80-0xBF (Cyrillic А-я), see cyrillic_glyphs.cpp.
enum
{
	CYRILLIC_GLYPH_FIRST = 0x80,
	CYRILLIC_GLYPH_LAST = 0xBF,
	CYRILLIC_GLYPH_COUNT = CYRILLIC_GLYPH_LAST - CYRILLIC_GLYPH_FIRST + 1,
};

#ifdef _WIN32
// Fills pCells (CYRILLIC_GLYPH_COUNT cells of cellWide x cellTall, 1 = ink) and
// pWidths (ink width per glyph). cellWide must be larger than cellTall.
bool RenderCyrillicGlyphs( const char *fontName, int cellTall, int weight, int cellWide,
	unsigned char *pCells, int *pWidths );
#endif

#endif // CYRILLIC_GLYPHS_H
