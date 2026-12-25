/*
TEXT_HIRES.C

The game's text drawn with fonts at the display's resolution (text_hires.h).

Each font tag the fonts draw (port/assets/fonts/fonts.json) gets its font
sized so that its capitals are as tall as the tag's: the game's layout,
from the tag's character widths, is kept, and the fonts were chosen to fit
the Xbox maps' widths. A tag whose letters are narrower (the fonts of a
Custom Edition loc.map) gets its font narrowed until its letters are, on
the whole, as wide as the tag's, so that they do not run into each other;
the Xbox maps' fonts are narrowed by a few hundredths. A glyph is rasterized when first drawn, at the display's
pixels per unit of the 480 lines, into an 8-bit atlas; the GL texture the
game's placeholder bitmap stands for (xbox_textures.c) is the atlas, its new
rows uploaded when the placeholder is bound. A change of the display's
scale (a window made fullscreen) or a full atlas starts it over.
*/

#include "text_hires.h"
#include "halo_ui_theme.h"
#include "platform.h"
#include "port_config.h"
#include "xgpu.h"

#include "../../third_party/jsmn/jsmn.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <string.h>

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "../../third_party/stb/stb_truetype.h"

/* (the Xbox maps' tags and a Custom Edition loc.map's, which share names,
each at its quantized scales / oversamples) */
#define MAXIMUM_TAG_FONTS 64
#ifdef HALO_WINDOWS
#define CHAT_FONT_INDEX MAXIMUM_TAG_FONTS
#define MAXIMUM_FONTS (MAXIMUM_TAG_FONTS + 1)
unsigned char *win32_chat_font_load(void);
#else
#define MAXIMUM_FONTS MAXIMUM_TAG_FONTS
#endif
#define ATLAS_SIZE 2048
/* clear texels around each glyph, so that filtering never reaches the next */
#define ATLAS_PADDING 2
#define GLYPH_CACHE_SIZE 4096

static struct
{
	char tag[64];
	/* the tag's measures it was made for */
	float cap_height;
	long letters_width;
	stbtt_fontinfo info;
	/* font units to units of the 480 lines */
	float scale;
	/* the glyphs' widths, against their heights, to fit the tag's letters */
	float narrowing;
	/* how many times the display's pixels its glyphs are rasterized with */
	float oversample;
} fonts[MAXIMUM_FONTS];
static long font_count;

struct custom_theme_font
{
	char tag[64];
	char file[128];
	unsigned char *ttf_data;
	unsigned long ttf_size;
};
static struct custom_theme_font s_theme_fonts[MAXIMUM_FONTS];
static long s_theme_font_count;
static int s_theme_fonts_loaded;

static void theme_fonts_free(void)
{
	long i;

	for (i = 0; i < s_theme_font_count; i++)
		free(s_theme_fonts[i].ttf_data);
	memset(s_theme_fonts, 0, sizeof(s_theme_fonts));
	s_theme_font_count = 0;
	s_theme_fonts_loaded = 0;
}

static int jsmn_eq(const char *json, const jsmntok_t *tok, const char *s)
{
	size_t len = strlen(s);

	return tok->type == JSMN_STRING && (size_t)(tok->end - tok->start) == len &&
		strncmp(json + tok->start, s, len) == 0;
}

static void unescape_json_string(char const *src, int len, char *dst, size_t dst_cap, int normalize_slashes)
{
	int s = 0;
	size_t d = 0;

	if (!dst || dst_cap == 0)
		return;
	while (s < len && d + 1 < dst_cap)
	{
		char c = src[s++];
		if (c == '\\' && s < len)
		{
			char next = src[s++];
			if (next == '\\' || next == '/' || next == '"')
				c = next;
			else
				c = next;
		}
		if (normalize_slashes && c == '/')
			c = '\\';
		else if (!normalize_slashes && c == '\\')
			c = '/';
		dst[d++] = c;
	}
	dst[d] = 0;
}

static int theme_font_same_tag(char const *a, char const *b)
{
	while (*a && *b)
	{
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
			return 0;
		a++;
		b++;
	}
	return *a == *b;
}

static unsigned char *read_theme_font_file(char const *file_spec, char *resolved_rel, size_t rel_cap, unsigned long *out_sz)
{
	unsigned char *ttf_data = NULL;

	if (!file_spec || !*file_spec)
		return NULL;
	if (strchr(file_spec, '/') || strchr(file_spec, '\\'))
	{
		snprintf(resolved_rel, rel_cap, "%s", file_spec);
		ttf_data = ui_theme_read_file(resolved_rel, out_sz);
		if (ttf_data)
			return ttf_data;
	}
	snprintf(resolved_rel, rel_cap, "08_fonts_and_cursor/%s", file_spec);
	ttf_data = ui_theme_read_file(resolved_rel, out_sz);
	if (ttf_data)
		return ttf_data;
	snprintf(resolved_rel, rel_cap, "fonts/%s", file_spec);
	return ui_theme_read_file(resolved_rel, out_sz);
}

static void theme_fonts_normalize_tag(char const *raw_key, char *out_tag, size_t out_cap)
{
	size_t i = 0;

	if (!raw_key || !*raw_key)
	{
		out_tag[0] = '\0';
		return;
	}
	if (!strchr(raw_key, '\\') && !strchr(raw_key, '/'))
	{
		snprintf(out_tag, out_cap, "ui\\%s", raw_key);
		return;
	}
	while (*raw_key && i + 1 < out_cap)
	{
		char ch = *raw_key++;
		out_tag[i++] = (ch == '/') ? '\\' : ch;
	}
	out_tag[i] = '\0';
}

static void theme_fonts_ensure_loaded(void)
{
	unsigned long json_sz = 0;
	unsigned char *json_raw;
	jsmn_parser p;
	jsmntok_t toks[256];
	int r, i;
	long toml_count, ti;

	if (s_theme_fonts_loaded)
		return;
	s_theme_fonts_loaded = 1;

	/* 1. [fonts] section from theme.toml takes priority */
	toml_count = ui_theme_asset_map_count(UI_THEME_SECTION_FONTS);
	for (ti = 0; ti < toml_count && s_theme_font_count < MAXIMUM_FONTS; ti++)
	{
		char key[128], val[192], tag[64], rel[256];
		unsigned long ttf_sz = 0;
		unsigned char *ttf_data;

		if (!ui_theme_asset_map_get(UI_THEME_SECTION_FONTS, ti, key, sizeof(key), val, sizeof(val)))
			continue;
		theme_fonts_normalize_tag(key, tag, sizeof(tag));
		ttf_data = read_theme_font_file(val, rel, sizeof(rel), &ttf_sz);
		if (ttf_data)
		{
			struct custom_theme_font *cf = &s_theme_fonts[s_theme_font_count++];
			snprintf(cf->tag, sizeof(cf->tag), "%s", tag);
			snprintf(cf->file, sizeof(cf->file), "%s", val);
			cf->ttf_data = ttf_data;
			cf->ttf_size = ttf_sz;
			platform_log("theme_fonts: [fonts] mapped tag \"%s\" -> %s (%lu bytes)", tag, rel, ttf_sz);
		}
	}

	/* 2. fonts.json (08_fonts_and_cursor/fonts.json or legacy fonts/fonts.json) */
	json_raw = ui_theme_read_file("08_fonts_and_cursor/fonts.json", &json_sz);
	if (!json_raw)
		json_raw = ui_theme_read_file("fonts/fonts.json", &json_sz);
	if (!json_raw)
		return;
	jsmn_init(&p);
	r = jsmn_parse(&p, (const char *)json_raw, json_sz, toks, 256);
	if (r > 0 && toks[0].type == JSMN_OBJECT)
	{
		for (i = 1; i < r - 1; i++)
		{
			if (jsmn_eq((const char *)json_raw, &toks[i], "fonts") && toks[i + 1].type == JSMN_ARRAY)
			{
				int arr_end = toks[i + 1].end;
				int j = i + 2;

				while (j < r && toks[j].start < arr_end && s_theme_font_count < MAXIMUM_FONTS)
				{
					if (toks[j].type == JSMN_OBJECT)
					{
						int obj_end = toks[j].end;
						int k = j + 1;
						char tag[64] = "";
						char file[128] = "";

						while (k + 1 < r && toks[k].start < obj_end)
						{
							if (jsmn_eq((const char *)json_raw, &toks[k], "tag") && toks[k + 1].type == JSMN_STRING)
							{
								int len = toks[k + 1].end - toks[k + 1].start;
								if (len > 0)
									unescape_json_string((const char *)json_raw + toks[k + 1].start, len, tag, sizeof(tag), 1);
							}
							else if (jsmn_eq((const char *)json_raw, &toks[k], "file") && toks[k + 1].type == JSMN_STRING)
							{
								int len = toks[k + 1].end - toks[k + 1].start;
								if (len > 0)
									unescape_json_string((const char *)json_raw + toks[k + 1].start, len, file, sizeof(file), 0);
							}
							k += 2;
						}
						if (tag[0] && file[0])
						{
							int exists = 0;
							long ei;
							for (ei = 0; ei < s_theme_font_count; ei++)
							{
								if (theme_font_same_tag(s_theme_fonts[ei].tag, tag))
								{
									exists = 1;
									break;
								}
							}
							if (!exists)
							{
								char rel[256];
								unsigned long ttf_sz = 0;
								unsigned char *ttf_data = read_theme_font_file(file, rel, sizeof(rel), &ttf_sz);

								if (ttf_data)
								{
									struct custom_theme_font *cf = &s_theme_fonts[s_theme_font_count++];
									snprintf(cf->tag, sizeof(cf->tag), "%s", tag);
									snprintf(cf->file, sizeof(cf->file), "%s", file);
									cf->ttf_data = ttf_data;
									cf->ttf_size = ttf_sz;
									platform_log("theme_fonts: mapped tag \"%s\" -> %s (%lu bytes)", tag, rel, ttf_sz);
								}
							}
						}
						while (j < r && toks[j].start < obj_end)
							j++;
						continue;
					}
					j++;
				}
				break;
			}
		}
	}
	free(json_raw);
}

static struct
{
	long font;          /* -1: free */
	unsigned long code;
	short x, y, width, height;
	short left, top;    /* the glyph's corner, in pixels from the pen on the baseline */
	float advance;      /* in units of the 480 lines */
} glyphs[GLYPH_CACHE_SIZE];

static unsigned char *atlas;
static float atlas_scale;   /* the pixels per unit its glyphs have */
static int pack_x, pack_y, pack_row_height;
static int dirty_top = ATLAS_SIZE, dirty_bottom;
static unsigned long placeholder_data, placeholder_width, placeholder_height;
static GLuint atlas_texture;

/* tag names compared as the game does, ignoring case (and without the POSIX
strcasecmp, which the Windows build has not) */
static int names_differ(const char *a, const char *b)
{
	while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b))
	{
		a++;
		b++;
	}
	return tolower((unsigned char)*a) != tolower((unsigned char)*b);
}

int text_hires_enabled(void)
{
	static int enabled;
	static unsigned long read_at = (unsigned long)-1;

	if (read_at != config_changes())
	{
		read_at = config_changes();
		enabled = config_boolean("display.high_res_text");
	}
	return enabled;
}

static void (*reset_hook)(void);

void text_hires_set_reset_hook(void (*hook)(void))
{
	reset_hook = hook;
}

/* the atlas emptied: every glyph to be rasterized again */
static void atlas_reset(float scale)
{
	long index;

	/* (text batched from the glyphs there drawn first) */
	if (reset_hook && atlas)
		reset_hook();
	if (!atlas)
		atlas = malloc(ATLAS_SIZE * ATLAS_SIZE);
	if (atlas)
		memset(atlas, 0, ATLAS_SIZE * ATLAS_SIZE);
	for (index = 0; index < GLYPH_CACHE_SIZE; index++)
		glyphs[index].font = -1;
	atlas_scale = scale;
	pack_x = pack_y = pack_row_height = 0;
	dirty_top = 0;
	dirty_bottom = ATLAS_SIZE;
}

long text_hires_font(char const *tag_name, float cap_height, short const *letter_widths, float oversample)
{
	unsigned int index;
	long font;
	long letters_width = 0;
	int x0, y0, x1, y1;
	int letter;

	if (!text_hires_enabled() || !tag_name || cap_height <= 0.0f || !letter_widths)
		return -1;
	/* (allow native 1:1 rasterization down to 0.25x so non-mipmapped downscaled
	Forge/HUD text never aliases against 1.0x glyphs) */
	if (oversample < 0.25f)
		oversample = 0.25f;
	for (letter = 0; letter < TEXT_HIRES_FIT_LETTERS; letter++)
		letters_width += letter_widths[letter] > 0 ? letter_widths[letter] : 0;
	for (font = 0; font < font_count; font++)
	{
		if (!names_differ(fonts[font].tag, tag_name) && fonts[font].cap_height == cap_height &&
			fonts[font].letters_width == letters_width && fonts[font].oversample == oversample)
		{
			return fonts[font].scale > 0.0f ? font : -1;
		}
	}
	if (font_count >= MAXIMUM_TAG_FONTS)
		return -1;
	font = font_count++;
	snprintf(fonts[font].tag, sizeof(fonts[font].tag), "%s", tag_name);
	fonts[font].cap_height = cap_height;
	fonts[font].letters_width = letters_width;
	fonts[font].scale = 0.0f;
	fonts[font].narrowing = 1.0f;
	fonts[font].oversample = oversample;
	theme_fonts_ensure_loaded();
	for (index = 0; (long)index < s_theme_font_count; index++)
	{
		const unsigned char *data = s_theme_fonts[index].ttf_data;

		if (!data || names_differ(s_theme_fonts[index].tag, tag_name))
			continue;
		if (!stbtt_InitFont(&fonts[font].info, data, stbtt_GetFontOffsetForIndex(data, 0)) ||
			!stbtt_GetCodepointBox(&fonts[font].info, 'H', &x0, &y0, &x1, &y1) || y1 <= y0)
		{
			platform_log("high-res text: could not read theme font %s for %s", s_theme_fonts[index].file, tag_name);
			continue;
		}
		fonts[font].scale = cap_height / (float)(y1 - y0);
		{
			float tag_width = 0.0f;
			float font_width = 0.0f;

			for (letter = 0; letter < TEXT_HIRES_FIT_LETTERS; letter++)
			{
				int glyph = stbtt_FindGlyphIndex(&fonts[font].info, letter < 26 ? 'A' + letter : 'a' + letter - 26);
				int advance = 0, bearing = 0;

				if (letter_widths[letter] <= 0 || !glyph)
					continue;
				stbtt_GetGlyphHMetrics(&fonts[font].info, glyph, &advance, &bearing);
				tag_width += letter_widths[letter];
				font_width += advance * fonts[font].scale;
			}
			if (tag_width > 0.0f && font_width > tag_width)
				fonts[font].narrowing = tag_width / font_width;
		}
		platform_log("high-res text: %s (capitals %.0f units) drawn with theme font %s, %.0f%% wide",
			tag_name, cap_height, s_theme_fonts[index].file, fonts[font].narrowing * 100.0f);
		return fonts[font].scale > 0.0f ? font : -1;
	}
	for (index = 0; index < text_hires_embedded_count; index++)
	{
		const struct text_hires_embedded *embedded = &text_hires_embedded[index];
		const unsigned char *data = (const unsigned char *)embedded->data;

		if (!embedded->tag || names_differ(embedded->tag, tag_name))
			continue;
		if (!stbtt_InitFont(&fonts[font].info, data, stbtt_GetFontOffsetForIndex(data, 0)) ||
			!stbtt_GetCodepointBox(&fonts[font].info, 'H', &x0, &y0, &x1, &y1) || y1 <= y0)
		{
			platform_log("high-res text: could not read %s for %s", embedded->file, tag_name);
			break;
		}
		fonts[font].scale = cap_height / (float)(y1 - y0);
		{
			float tag_width = 0.0f;
			float font_width = 0.0f;

			for (letter = 0; letter < TEXT_HIRES_FIT_LETTERS; letter++)
			{
				int glyph = stbtt_FindGlyphIndex(&fonts[font].info, letter < 26 ? 'A' + letter : 'a' + letter - 26);
				int advance = 0, bearing = 0;

				if (letter_widths[letter] <= 0 || !glyph)
					continue;
				stbtt_GetGlyphHMetrics(&fonts[font].info, glyph, &advance, &bearing);
				tag_width += letter_widths[letter];
				font_width += advance * fonts[font].scale;
			}
			if (tag_width > 0.0f && font_width > tag_width)
				fonts[font].narrowing = tag_width / font_width;
		}
		platform_log("high-res text: %s (capitals %.0f units) drawn with %s, %.0f%% wide",
			tag_name, cap_height, embedded->file, fonts[font].narrowing * 100.0f);
		break;
	}
	return fonts[font].scale > 0.0f ? font : -1;
}

static int text_hires_font_valid(long font)
{
	return font >= 0 && font < MAXIMUM_FONTS &&
		(font < font_count || font == CHAT_FONT_INDEX) &&
		fonts[font].scale > 0.0f;
}

int text_hires_covers(long font, unsigned long code)
{
	if (!text_hires_font_valid(font))
		return 0;
	/* (control characters are never drawn) */
	return code < 32 || code == ' ' || stbtt_FindGlyphIndex(&fonts[font].info, (int)code) != 0;
}

#ifdef HALO_WINDOWS
/* the separately sized system font shares the atlas with map text, without
needing a tag or the high-res setting */
long text_hires_chat_font(short line_height)
{
	static int attempted;
	static int available;
	float scale;

	if (line_height <= 0)
		return -1;
	if (!attempted)
	{
		unsigned char *data = win32_chat_font_load();
		int offset = data ? stbtt_GetFontOffsetForIndex(data, 0) : -1;

		attempted = 1;
		available = offset >= 0 && stbtt_InitFont(&fonts[CHAT_FONT_INDEX].info, data, offset);
		if (!available)
			platform_log("chat: Windows SimSun font unavailable");
	}
	if (!available)
		return -1;
	scale = stbtt_ScaleForPixelHeight(&fonts[CHAT_FONT_INDEX].info, (float)line_height);
	if (fonts[CHAT_FONT_INDEX].scale > 0.0f && fonts[CHAT_FONT_INDEX].scale != scale && atlas)
		atlas_reset(atlas_scale);
	fonts[CHAT_FONT_INDEX].scale = scale;
	fonts[CHAT_FONT_INDEX].narrowing = 1.0f;
	fonts[CHAT_FONT_INDEX].oversample = 1.0f;
	return CHAT_FONT_INDEX;
}

short text_hires_chat_advance(long font, unsigned long code)
{
	int advance, bearing;

	if (!text_hires_covers(font, code))
		return 0;
	stbtt_GetCodepointHMetrics(&fonts[font].info, (int)code, &advance, &bearing);
	return (short)(advance * fonts[font].scale + 0.5f);
}
#endif

int text_hires_glyph(long font, unsigned long code, struct text_hires_glyph *glyph)
{
	float scale = halo_screen_pixel_scale();
	float pixel_scale;
	unsigned long slot;
	long probe;

	if (!text_hires_font_valid(font) || !placeholder_data || scale <= 0.0f)
		return 0;
	if (!atlas || scale != atlas_scale)
		atlas_reset(scale);
	if (!atlas)
		return 0;
	slot = ((unsigned long)font * 2654435761UL ^ code * 40503UL) & (GLYPH_CACHE_SIZE - 1);
	for (probe = 0; probe < GLYPH_CACHE_SIZE; probe++, slot = (slot + 1) & (GLYPH_CACHE_SIZE - 1))
	{
		if (glyphs[slot].font == -1 || (glyphs[slot].font == font && glyphs[slot].code == code))
			break;
	}
	if (probe == GLYPH_CACHE_SIZE)
	{
		atlas_reset(scale);
		return text_hires_glyph(font, code, glyph);
	}
	if (glyphs[slot].font == -1)
	{
		/* rasterized now */
		float pixels = fonts[font].scale * scale * fonts[font].oversample;
		float pixels_x = pixels * fonts[font].narrowing;
		int index = stbtt_FindGlyphIndex(&fonts[font].info, (int)code);
		int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
		int width, height, advance = 0, bearing = 0;

		if (index)
		{
			stbtt_GetGlyphBitmapBox(&fonts[font].info, index, pixels_x, pixels, &x0, &y0, &x1, &y1);
			stbtt_GetGlyphHMetrics(&fonts[font].info, index, &advance, &bearing);
		}
		width = x1 - x0;
		height = y1 - y0;
		if (width > 0 && height > 0)
		{
			if (width + 2 * ATLAS_PADDING > ATLAS_SIZE || height + 2 * ATLAS_PADDING > ATLAS_SIZE)
				return 0;
			if (pack_x + width + 2 * ATLAS_PADDING > ATLAS_SIZE)
			{
				pack_x = 0;
				pack_y += pack_row_height;
				pack_row_height = 0;
			}
			if (pack_y + height + 2 * ATLAS_PADDING > ATLAS_SIZE)
			{
				atlas_reset(scale);
				return text_hires_glyph(font, code, glyph);
			}
			stbtt_MakeGlyphBitmap(&fonts[font].info,
				atlas + (pack_y + ATLAS_PADDING) * ATLAS_SIZE + pack_x + ATLAS_PADDING,
				width, height, ATLAS_SIZE, pixels_x, pixels, index);
			if (pack_y < dirty_top)
				dirty_top = pack_y;
			if (pack_y + height + 2 * ATLAS_PADDING > dirty_bottom)
				dirty_bottom = pack_y + height + 2 * ATLAS_PADDING;
		}
		glyphs[slot].font = font;
		glyphs[slot].code = code;
		glyphs[slot].x = (short)(pack_x + ATLAS_PADDING);
		glyphs[slot].y = (short)(pack_y + ATLAS_PADDING);
		glyphs[slot].width = (short)(width > 0 && height > 0 ? width : 0);
		glyphs[slot].height = (short)(width > 0 && height > 0 ? height : 0);
		glyphs[slot].left = (short)x0;
		glyphs[slot].top = (short)y0;
		glyphs[slot].advance = advance * fonts[font].scale * fonts[font].narrowing;
		if (width > 0 && height > 0)
		{
			pack_x += width + 2 * ATLAS_PADDING;
			if (height + 2 * ATLAS_PADDING > pack_row_height)
				pack_row_height = height + 2 * ATLAS_PADDING;
		}
	}
	if (!glyphs[slot].width || !glyphs[slot].height)
		return 0;
	pixel_scale = scale * fonts[font].oversample;
	glyph->left = glyphs[slot].left / pixel_scale;
	glyph->top = glyphs[slot].top / pixel_scale;
	glyph->right = (glyphs[slot].left + glyphs[slot].width) / pixel_scale;
	glyph->bottom = (glyphs[slot].top + glyphs[slot].height) / pixel_scale;
	glyph->advance = glyphs[slot].advance;
	glyph->u0 = (float)glyphs[slot].x * placeholder_width / ATLAS_SIZE;
	glyph->v0 = (float)glyphs[slot].y * placeholder_height / ATLAS_SIZE;
	glyph->u1 = (float)(glyphs[slot].x + glyphs[slot].width) * placeholder_width / ATLAS_SIZE;
	glyph->v1 = (float)(glyphs[slot].y + glyphs[slot].height) * placeholder_height / ATLAS_SIZE;
	return 1;
}

void text_hires_register_atlas(const unsigned long *texture, unsigned long width, unsigned long height)
{
	placeholder_data = texture ? texture[1] : 0;
	placeholder_width = width;
	placeholder_height = height;
}

unsigned int text_hires_atlas_texture(unsigned long data)
{
	if (!data || data != placeholder_data || !atlas || !xgpu_gl_ready())
		return 0;
	if (!atlas_texture)
	{
		glGenTextures(1, &atlas_texture);
		glBindTexture(GL_TEXTURE_2D, atlas_texture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_BASE_LEVEL, 0);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, ATLAS_SIZE, ATLAS_SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		xgpu_gl_state_invalidate();
		dirty_top = 0;
		dirty_bottom = ATLAS_SIZE;
	}
	if (dirty_top < dirty_bottom)
	{
		/* (white, the glyph's coverage its alpha, as the maps' fonts are) */
		long rows = dirty_bottom - dirty_top;
		unsigned char *texels = malloc((size_t)rows * ATLAS_SIZE * 4);

		if (texels)
		{
			long index;
			const unsigned char *coverage = atlas + (long)dirty_top * ATLAS_SIZE;

			for (index = 0; index < rows * ATLAS_SIZE; index++)
			{
				texels[index * 4 + 0] = texels[index * 4 + 1] = texels[index * 4 + 2] = 255;
				texels[index * 4 + 3] = coverage[index];
			}
			glBindTexture(GL_TEXTURE_2D, atlas_texture);
			glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
			glTexSubImage2D(GL_TEXTURE_2D, 0, 0, dirty_top, ATLAS_SIZE, (GLsizei)rows, GL_RGBA, GL_UNSIGNED_BYTE, texels);
			xgpu_gl_state_invalidate();
			free(texels);
			dirty_top = ATLAS_SIZE;
			dirty_bottom = 0;
		}
	}
	return atlas_texture;
}

void text_hires_reload_theme(void)
{
	if (reset_hook && atlas)
		reset_hook();
	font_count = 0;
	memset(fonts, 0, sizeof(fonts[0]) * MAXIMUM_TAG_FONTS);
	theme_fonts_free();
	if (atlas_scale > 0.0f)
		atlas_reset(atlas_scale);
	else
	{
		long index;
		for (index = 0; index < GLYPH_CACHE_SIZE; index++)
			glyphs[index].font = -1;
		pack_x = pack_y = pack_row_height = 0;
		dirty_top = 0;
		dirty_bottom = ATLAS_SIZE;
	}
}

#if defined(HALO_SWITCH) || defined(HALO_ANDROID) || defined(HALO_PS5)
const unsigned char *text_hires_atlas_rows(unsigned long data, long *size, int all, long *top, long *bottom)
{
	if (!data || data != placeholder_data || !atlas)
		return NULL;
	*size = ATLAS_SIZE;
	*top = all ? 0 : dirty_top;
	*bottom = all ? ATLAS_SIZE : dirty_bottom;
	dirty_top = ATLAS_SIZE;
	dirty_bottom = 0;
	return atlas;
}
#endif

unsigned char *text_hires_rasterize_banner_ex(const char *text, int pixel_height, int use_ui_font, int *out_width, int *out_height)
{
	const unsigned char *font_data = NULL;
	stbtt_fontinfo info;
	unsigned long index;
	float scale;
	int ascent = 0, descent = 0, line_gap = 0;
	int x0, y0, x1, y1;
	int min_x = 0, max_x = 0, min_y = 0, max_y = 0;
	int have_ink = 0;
	int pad = 10;
	int width, height;
	float pen_x;
	const char *p;
	unsigned char *bitmap;
	unsigned char *glyph_scratch = NULL;
	int glyph_scratch_cap = 0;
	int prev_glyph = 0;

	if (out_width) *out_width = 0;
	if (out_height) *out_height = 0;
	if (!text || !*text || pixel_height < 8)
		return NULL;

	if (!use_ui_font)
	{
		for (index = 0; index < text_hires_embedded_count; index++)
		{
			const struct text_hires_embedded *e = &text_hires_embedded[index];
			if (e->file && strstr(e->file, "OpenCE"))
			{
				font_data = (const unsigned char *)e->data;
				break;
			}
		}
	}
	if (!font_data)
	{
		for (index = 0; index < text_hires_embedded_count; index++)
		{
			const struct text_hires_embedded *e = &text_hires_embedded[index];
			if (e->file && strstr(e->file, "Overpass-900"))
			{
				font_data = (const unsigned char *)e->data;
				break;
			}
		}
	}
	if (!font_data)
	{
		for (index = 0; index < text_hires_embedded_count; index++)
		{
			const struct text_hires_embedded *e = &text_hires_embedded[index];
			if (e->file && strstr(e->file, "Overpass-750"))
			{
				font_data = (const unsigned char *)e->data;
				break;
			}
		}
	}
	if (!font_data && text_hires_embedded_count > 0)
		font_data = (const unsigned char *)text_hires_embedded[0].data;
	if (!font_data)
		return NULL;

	if (!stbtt_InitFont(&info, font_data, stbtt_GetFontOffsetForIndex(font_data, 0)))
		return NULL;
	if (stbtt_GetCodepointBox(&info, 'H', &x0, &y0, &x1, &y1) && y1 > y0)
		scale = (float)pixel_height / (float)(y1 - y0);
	else
		scale = stbtt_ScaleForPixelHeight(&info, (float)pixel_height);

	stbtt_GetFontVMetrics(&info, &ascent, &descent, &line_gap);
	(void)ascent;
	(void)descent;
	(void)line_gap;

	/* Measure exact tight ink bounds (independent of non-standard font descent signs). */
	for (;;)
	{
		pen_x = 0.0f;
		prev_glyph = 0;
		have_ink = 0;
		min_x = 0; max_x = 0; min_y = 0; max_y = 0;
		for (p = text; *p; p++)
		{
			unsigned int cp = (unsigned char)*p;
			int g = stbtt_FindGlyphIndex(&info, (int)cp);
			int adv = 0, lsb = 0;
			int gx0 = 0, gy0 = 0, gx1 = 0, gy1 = 0;
			if (!g) g = stbtt_FindGlyphIndex(&info, ' ');
			if (prev_glyph && g)
				pen_x += (float)stbtt_GetGlyphKernAdvance(&info, prev_glyph, g) * scale;
			stbtt_GetGlyphBitmapBoxSubpixel(&info, g, scale, scale, 0.0f, 0.0f, &gx0, &gy0, &gx1, &gy1);
			if (gx1 > gx0 && gy1 > gy0)
			{
				int x_lo = (int)floorf(pen_x) + gx0;
				int x_hi = (int)floorf(pen_x) + gx1;
				if (!have_ink)
				{
					min_x = x_lo; max_x = x_hi;
					min_y = gy0;  max_y = gy1;
					have_ink = 1;
				}
				else
				{
					if (x_lo < min_x) min_x = x_lo;
					if (x_hi > max_x) max_x = x_hi;
					if (gy0 < min_y) min_y = gy0;
					if (gy1 > max_y) max_y = gy1;
				}
			}
			stbtt_GetGlyphHMetrics(&info, g, &adv, &lsb);
			pen_x += (float)adv * scale + (float)pixel_height * 0.04f;
			prev_glyph = g;
		}
		if (!have_ink)
			return NULL;

		width = (max_x - min_x) + pad * 2;
		height = (max_y - min_y) + pad * 2;
		if (width <= 4096 || scale <= 0.005f)
			break;
		scale *= 3900.0f / (float)width;
	}

	if (width <= 0 || height <= 0 || width > 4096 || height > 512)
		return NULL;

	bitmap = (unsigned char *)calloc((size_t)width * (size_t)height, 1);
	if (!bitmap)
		return NULL;

	pen_x = 0.0f;
	prev_glyph = 0;
	for (p = text; *p; p++)
	{
		unsigned int cp = (unsigned char)*p;
		int g = stbtt_FindGlyphIndex(&info, (int)cp);
		int adv = 0, lsb = 0;
		int gx0 = 0, gy0 = 0, gx1 = 0, gy1 = 0;
		if (!g) g = stbtt_FindGlyphIndex(&info, ' ');
		if (prev_glyph && g)
			pen_x += (float)stbtt_GetGlyphKernAdvance(&info, prev_glyph, g) * scale;
		stbtt_GetGlyphBitmapBoxSubpixel(&info, g, scale, scale, 0.0f, 0.0f, &gx0, &gy0, &gx1, &gy1);
		if (gx1 > gx0 && gy1 > gy0)
		{
			int dx = (int)floorf(pen_x) + gx0 - min_x + pad;
			int dy = gy0 - min_y + pad;
			int bw = gx1 - gx0;
			int bh = gy1 - gy0;
			int need = bw * bh;
			if (dx >= 0 && dy >= 0 && dx + bw <= width && dy + bh <= height && need > 0)
			{
				if (need > glyph_scratch_cap)
				{
					unsigned char *grown = (unsigned char *)realloc(glyph_scratch, (size_t)need);
					if (grown)
					{
						glyph_scratch = grown;
						glyph_scratch_cap = need;
					}
				}
				if (glyph_scratch && need <= glyph_scratch_cap)
				{
					int ry, rx;
					memset(glyph_scratch, 0, (size_t)need);
					stbtt_MakeGlyphBitmap(&info, glyph_scratch, bw, bh, bw, scale, scale, g);
					for (ry = 0; ry < bh; ry++)
					{
						unsigned char *dst_row = bitmap + (dy + ry) * width + dx;
						unsigned char const *src_row = glyph_scratch + ry * bw;
						for (rx = 0; rx < bw; rx++)
						{
							if (src_row[rx] > dst_row[rx])
								dst_row[rx] = src_row[rx];
						}
					}
				}
			}
		}
		stbtt_GetGlyphHMetrics(&info, g, &adv, &lsb);
		pen_x += (float)adv * scale + (float)pixel_height * 0.04f;
		prev_glyph = g;
	}
	free(glyph_scratch);

	if (out_width) *out_width = width;
	if (out_height) *out_height = height;
	return bitmap;
}

unsigned char *text_hires_rasterize_banner(const char *text, int pixel_height, int *out_width, int *out_height)
{
	return text_hires_rasterize_banner_ex(text, pixel_height, 0, out_width, out_height);
}
