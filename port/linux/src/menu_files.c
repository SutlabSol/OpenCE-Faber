/*
MENU_FILES.C

The menus written in XML (halo_menus.h): the files embedded from
port/assets/menus (menu_files.h), each replaced by a file of the same name
in a menus folder beside config.toml, and on the desktop any other .xml file
there too, read with Expat (port/third_party/expat) into the description the
game builds its widget tags from (port/linux/game/menu_tags.c).

Only the files' shape is checked here: their elements, which attributes
each may have, and numbers; the game checks what the names mean, against
the loaded map. Any problem is logged with its file and line, and then no
file is used: the game keeps its own menus.

Also the menus' art: the PNGs of their bitmaps' frames, each drawn for the
D3D texture the game made for it (menu_art_texture, xbox_textures.c), as the
high-res HUD's are (hud_hires.c).
*/

#include "halo_menus.h"
#include "halo_ui_theme.h"
#include "hud_hires.h"
#include "launchpad_art.h"
#include "launchpad_bridge.h"
#include "menu_files.h"
#include "platform.h"
#include "port_config.h"
#include "posix.h"
#include "xgpu.h"

#include "expat.h"

#include <SDL3/SDL.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXIMUM_DEPTH 32
#define MAXIMUM_ART 2048

/* tracked string allocations for clean zero-leak halo_menus_reload() */
static char **tracked_strings;
static long tracked_string_count;
static long tracked_string_cap;
static int s_menus_read;
static struct halo_menus s_menus_cached;
static int s_menus_succeeded;
static int s_force_embedded;
static int s_skip_full_theme_xml;
static int s_used_external_xml;

/* ---------- the files */

struct menu_file
{
	char *path;
	const unsigned char *data;
	unsigned long size;
	int loaded;
};

static struct menu_file *files;
static long file_count;
static char folder[1024];

static long file_find(const char *path)
{
	long index;

	for (index = 0; index < file_count; index++)
	{
		if (!strcmp(files[index].path, path))
			return index;
	}
	return -1;
}

/* the file's index, or -1 when out of memory (and a loaded file's data is
freed) */
static long file_add(const char *path, const unsigned char *data, unsigned long size, int loaded)
{
	long index = file_find(path);

	if (index < 0)
	{
		struct menu_file *grown = realloc(files, (file_count + 1) * sizeof(*files));
		char *name = strdup(path);

		if (!grown || !name)
		{
			platform_log("menus: out of memory for %s", path);
			if (grown)
				files = grown;
			free(name);
			if (loaded)
				free((void *)data);
			return -1;
		}
		files = grown;
		index = file_count++;
		files[index].path = name;
	}
	else if (files[index].loaded)
	{
		free((void *)files[index].data);
	}
	files[index].data = data;
	files[index].size = size;
	files[index].loaded = loaded;
	return index;
}

static unsigned char *file_read(const char *path, unsigned long *size)
{
#ifdef HALO_GUEST
	FILE *file = fopen(path, "rb");
	unsigned char *data = NULL;
	long length;

	if (!file)
		return NULL;
	if (fseek(file, 0, SEEK_END) == 0 && (length = ftell(file)) >= 0 && fseek(file, 0, SEEK_SET) == 0)
	{
		data = malloc((size_t)length + 1);
		if (data && fread(data, 1, (size_t)length, file) == (size_t)length)
		{
			*size = (unsigned long)length;
		}
		else
		{
			free(data);
			data = NULL;
		}
	}
	fclose(file);
	return data;
#else
	size_t length = 0;
	void *loaded = SDL_LoadFile(path, &length);
	unsigned char *data;

	if (!loaded)
		return NULL;
	data = malloc(length + 1);
	if (data)
		memcpy(data, loaded, length);
	SDL_free(loaded);
	*size = (unsigned long)length;
	return data;
#endif
}

static void files_clear(void)
{
	long index;

	for (index = 0; index < file_count; index++)
	{
		free(files[index].path);
		if (files[index].loaded)
			free((void *)files[index].data);
	}
	free(files);
	files = NULL;
	file_count = 0;
}

static void theme_scan_menus_dir(char const *root_dir, char const *sub_rel, int depth)
{
	char dir_path[1200];
	void *dir;
	char entry[256];

	if (depth > 3)
		return;
	if (sub_rel[0])
		snprintf(dir_path, sizeof(dir_path), "%s/%s", root_dir, sub_rel);
	else
		snprintf(dir_path, sizeof(dir_path), "%s", root_dir);
	dir = posix_directory_open(dir_path);
	if (!dir)
		return;
	while (posix_directory_next(dir, entry, sizeof(entry)))
	{
		char rel[1024];
		char full[1200];
		struct posix_file_information info;
		size_t len;

		if (entry[0] == '.')
			continue;
		if (sub_rel[0])
			snprintf(rel, sizeof(rel), "%s/%s", sub_rel, entry);
		else
			snprintf(rel, sizeof(rel), "%s", entry);
		snprintf(full, sizeof(full), "%s/%s", root_dir, rel);
		if (posix_stat(full, &info) != 0)
			continue;
		if (info.flags & _posix_file_is_directory)
		{
			theme_scan_menus_dir(root_dir, rel, depth + 1);
			continue;
		}
		len = strlen(entry);
		if (len > 4 && !strcmp(entry + len - 4, ".xml") && file_find(rel) < 0)
		{
			unsigned long size = 0;
			unsigned char *data = file_read(full, &size);

			if (data)
			{
				platform_log("menus: theme adds %s", full);
				file_add(rel, data, size, 1);
			}
		}
	}
	posix_directory_close(dir);
}

static int is_mergeable_xml(const char *path)
{
	return path && (!strcmp(path, "ce/bitmaps.xml") || !strcmp(path, "ce/strings.xml"));
}

static int file_is_xml(const char *path)
{
	size_t len = path ? strlen(path) : 0;
	return len > 4 && !strcmp(path + len - 4, ".xml");
}

/* the embedded files, then active theme's, then legacy menus folder: one of
the same name replaces an embedded one (or merges bitmaps.xml/strings.xml),
and additional .xml files are added */
static void files_gather(void)
{
	unsigned int index;
	char path[1200];
	char theme_menus_dir[1200];

	ui_theme_init();
	files_clear();
	s_used_external_xml = 0;
	config_folder(folder, sizeof(folder));
	snprintf(folder + strlen(folder), sizeof(folder) - strlen(folder), "menus");
	for (index = 0; index < menu_files_embedded_count; index++)
	{
		const struct menu_file_embedded *embedded = &menu_files_embedded[index];
		unsigned long size = 0;
		unsigned char *data = NULL;
		int is_xml = file_is_xml(embedded->path);

		if (!s_force_embedded)
		{
			if (!is_xml)
			{
				char mapped_rel[256];

				if (ui_theme_asset_map_lookup(UI_THEME_SECTION_BITMAPS, embedded->path, mapped_rel, sizeof(mapped_rel)))
				{
					data = ui_theme_read_file(mapped_rel, &size);
					if (data)
					{
						if (size == embedded->size && memcmp(data, embedded->data, size) == 0)
						{
							free(data);
							data = NULL;
						}
						else
						{
							platform_log("menus: theme.toml maps %s -> %s", embedded->path, mapped_rel);
							file_add(embedded->path, data, size, 1);
							continue;
						}
					}
				}
			}
			if (!is_xml || !s_skip_full_theme_xml)
			{
				char rel_theme[1100];

				snprintf(rel_theme, sizeof(rel_theme), "menus/%s", embedded->path);
				data = ui_theme_read_file(rel_theme, &size);
				if (data)
				{
					if (size == embedded->size && memcmp(data, embedded->data, size) == 0)
					{
						free(data);
						data = NULL;
					}
					else if (is_xml && is_mergeable_xml(embedded->path))
					{
						char merge_name[512];

						s_used_external_xml = 1;
						platform_log("menus: theme merges %s onto built-in", embedded->path);
						file_add(embedded->path, (const unsigned char *)embedded->data, embedded->size, 0);
						snprintf(merge_name, sizeof(merge_name), "__merge_theme__/%s", embedded->path);
						file_add(merge_name, data, size, 1);
						continue;
					}
					else
					{
						if (is_xml)
							s_used_external_xml = 1;
						platform_log("menus: theme replaces %s", embedded->path);
						file_add(embedded->path, data, size, 1);
						continue;
					}
				}
				snprintf(path, sizeof(path), "%s/%s", folder, embedded->path);
				data = file_read(path, &size);
				if (data)
				{
					if (size == embedded->size && memcmp(data, embedded->data, size) == 0)
					{
						free(data);
						data = NULL;
					}
					else if (is_xml && is_mergeable_xml(embedded->path))
					{
						char merge_name[512];

						s_used_external_xml = 1;
						platform_log("menus: %s merges onto built-in", path);
						file_add(embedded->path, (const unsigned char *)embedded->data, embedded->size, 0);
						snprintf(merge_name, sizeof(merge_name), "__merge_disk__/%s", embedded->path);
						file_add(merge_name, data, size, 1);
						continue;
					}
					else
					{
						if (is_xml)
							s_used_external_xml = 1;
						platform_log("menus: %s replaces the built-in one", path);
						file_add(embedded->path, data, size, 1);
						continue;
					}
				}
			}
		}
		file_add(embedded->path, (const unsigned char *)embedded->data, embedded->size, 0);
	}
	if (!s_force_embedded && !ui_theme_is_default_active())
	{
		if (s_skip_full_theme_xml)
		{
			unsigned long ov_sz = 0;
			unsigned char *ov_data = ui_theme_read_file("menus/overrides.xml", &ov_sz);

			if (ov_data)
			{
				file_add("overrides.xml", ov_data, ov_sz, 1);
			}
		}
		else
		{
			char const *root = platform_data_root();

			if (root && *root)
			{
				long prev_count = file_count;
				snprintf(theme_menus_dir, sizeof(theme_menus_dir), "%s/Faber_data/themes/%s/menus",
					root, ui_theme_active_id());
				theme_scan_menus_dir(theme_menus_dir, "", 0);
				if (file_count > prev_count)
				{
					long k;
					for (k = prev_count; k < file_count; k++)
					{
						if (strcmp(files[k].path, "overrides.xml") != 0)
							s_used_external_xml = 1;
					}
				}
			}
		}
	}
#ifndef HALO_ANDROID
	if (!s_force_embedded && !s_skip_full_theme_xml)
	{
		/* (the folder's own and its folders': SDL's * does not cross a /) */
		static const char *const patterns[] = { "*.xml", "*/*.xml" };
		int pattern;

		for (pattern = 0; pattern < 2; pattern++)
		{
		int count = 0;
		char **names = SDL_GlobDirectory(folder, patterns[pattern], 0, &count);
		int name;

		for (name = 0; names && name < count; name++)
		{
			unsigned long size = 0;
			unsigned char *data;

			if (file_find(names[name]) >= 0)
				continue;
			snprintf(path, sizeof(path), "%s/%s", folder, names[name]);
			data = file_read(path, &size);
			if (data)
			{
				s_used_external_xml = 1;
				platform_log("menus: adding %s", path);
				file_add(names[name], data, size, 1);
			}
		}
		SDL_free(names);
		}
	}
#endif
}

/* whether a bitmap's path stays inside the menus folder: relative, with no
drive (c:) and no .. (nor Windows' spellings of it, such as ".. ") */
static int path_inside_folder(const char *path)
{
	const char *component = path;

	if (!*path || *path == '/' || *path == '\\' || strchr(path, ':'))
		return 0;
	while (*component)
	{
		size_t length = strcspn(component, "/\\");

		/* (only dots and spaces, but a lone .) */
		if (length && strspn(component, ". ") == length && !(length == 1 && *component == '.'))
			return 0;
		component += length;
		component += strspn(component, "/\\");
	}
	return 1;
}

/* a file's data (a bitmap's PNG, by the path its <bitmap> gives): the
menus folder's, else the embedded one */
static const unsigned char *file_data(const char *path, unsigned long *size)
{
	long index;

	if (!path_inside_folder(path))
	{
		platform_log("menus: %s is not a path inside the menus folder", path);
		return NULL;
	}
	index = file_find(path);
	if (index < 0)
	{
		char full[1200];
		unsigned char *data = NULL;
		char rel_theme[1100];

		if (ui_theme_asset_map_lookup(UI_THEME_SECTION_BITMAPS, path, rel_theme, sizeof(rel_theme)))
			data = ui_theme_read_file(rel_theme, size);
		if (!data)
			data = ui_theme_read_file(path, size);
		if (!data)
		{
			snprintf(rel_theme, sizeof(rel_theme), "menus/%s", path);
			data = ui_theme_read_file(rel_theme, size);
		}
		if (!data)
		{
			snprintf(full, sizeof(full), "%s/%s", folder, path);
			data = file_read(full, size);
		}
		if (!data && strncmp(path, "ui/", 3) == 0)
		{
			char forge_rel[1100];

			snprintf(forge_rel, sizeof(forge_rel), "forge/%s", path + 3);
			data = ui_theme_read_file(forge_rel, size);
			if (!data)
				data = ui_theme_read_file(path, size);
			if (!data)
			{
				snprintf(full, sizeof(full), "Faber_data/%s", path);
				data = file_read(full, size);
			}
		}
		if (!data)
			return NULL;
		index = file_add(path, data, *size, 1);
		if (index < 0)
			return NULL;
	}
	*size = files[index].size;
	return files[index].data;
}

/* ---------- reading */

enum element
{
	_element_none,
	_element_menus,
	_element_bitmap,
	_element_frame,
	_element_strings,
	_element_string,
	_element_widget,
	_element_child,
	_element_on,
	_element_data,
	_element_conditional,
	_element_replace,
	_element_override,
};

struct menu_override_entry
{
	char const *widget;
	char const *parent;
	char const *child;
	char const *bitmap;
	char const *color;
	char const *font;
	char const *align;
	char const *text;
	char const *png;
	char const *hidden;
	long x, has_x;
	long y, has_y;
	long left, has_left;
	long top, has_top;
	long width, has_width;
	long height, has_height;
	long text_x, has_text_x;
	long text_y, has_text_y;
	long text_scale, has_text_scale;
	long frame, has_frame;
};

static struct menu_override_entry *s_overrides;
static long s_override_count;

/* an attribute an element may have: its text (text) or number (number,
with given set when it is there) */
struct attribute
{
	const char *name;
	const char **text;
	long *number;
	long *given;
};

struct reader
{
	struct halo_menus menus;
	const char *file;
	XML_Parser parser;
	int failed;
	int soft_errors;
	int soft_failed;
	/* the open elements, and the widget, bitmap or strings each is in */
	enum element elements[MAXIMUM_DEPTH];
	long owners[MAXIMUM_DEPTH];
	int depth;
	/* how deep inside an element for the other platform we are (0: not) */
	int skipping;
	/* the open <bitmap> has frames= (its <frame>s cannot be added too) */
	int bitmap_frames_attribute;
	/* each widget's last child, handler, input, conditional and replace,
	for adding the next */
	long *last_child, *last_handler, *last_input, *last_conditional, *last_replace;
};

static void reader_error(struct reader *reader, const char *format, ...)
{
	char message[512];
	va_list arguments;

	va_start(arguments, format);
	vsnprintf(message, sizeof(message), format, arguments);
	va_end(arguments);
	if (reader->soft_errors)
	{
		if (!reader->soft_failed)
		{
			platform_log("menus: %s:%lu: ignoring invalid <override> (%s)", reader->file,
				(unsigned long)XML_GetCurrentLineNumber(reader->parser), message);
		}
		reader->soft_failed = 1;
		return;
	}
	if (!reader->failed)
	{
		platform_log("menus: %s:%lu: %s", reader->file,
			(unsigned long)XML_GetCurrentLineNumber(reader->parser), message);
	}
	reader->failed = 1;
	XML_StopParser(reader->parser, XML_FALSE);
}

static char *copy_length(const char *text, size_t length)
{
	char *result = malloc(length + 1);

	if (result)
	{
		memcpy(result, text, length);
		result[length] = 0;
		if (tracked_string_count == tracked_string_cap)
		{
			long new_cap = tracked_string_cap ? tracked_string_cap * 2 : 1024;
			char **grown = realloc(tracked_strings, (size_t)new_cap * sizeof(*tracked_strings));

			if (grown)
			{
				tracked_strings = grown;
				tracked_string_cap = new_cap;
			}
		}
		if (tracked_string_count < tracked_string_cap)
			tracked_strings[tracked_string_count++] = result;
	}
	return result;
}

static char *copy(const char *text)
{
	return text ? copy_length(text, strlen(text)) : NULL;
}

static int parse_long(struct reader *reader, const char *name, const char *text, long *value)
{
	char *end;

	errno = 0;
	*value = strtol(text, &end, 10);
	if (!*text || *end)
	{
		reader_error(reader, "%s=\"%s\" is not a whole number", name, text);
		return 0;
	}
	/* (the tags keep them in shorts) */
	if (errno == ERANGE || *value < -32768 || *value > 32767)
	{
		reader_error(reader, "%s=\"%s\" is out of range (-32768 to 32767)", name, text);
		return 0;
	}
	return 1;
}

/* the element's attributes into the table's fields; one not in the table
(but platform, which for_this_platform reads) is an error */
static void read_attributes(struct reader *reader, const char *element, const XML_Char **attributes,
	const struct attribute *table, size_t count)
{
	int index;

	for (index = 0; attributes[index] && !reader->failed; index += 2)
	{
		const char *name = attributes[index], *value = attributes[index + 1];
		size_t field;

		if (!strcmp(name, "platform"))
			continue;
		for (field = 0; field < count; field++)
		{
			if (strcmp(name, table[field].name))
				continue;
			if (table[field].text)
			{
				*table[field].text = copy(value);
				if (!*table[field].text)
					reader_error(reader, "out of memory");
			}
			else if (parse_long(reader, name, value, table[field].number) && table[field].given)
				*table[field].given = 1;
			break;
		}
		if (field == count)
			reader_error(reader, "<%s> has no attribute %s", element, name);
	}
}

static long current_line(struct reader *reader)
{
	return (long)XML_GetCurrentLineNumber(reader->parser);
}

/* this build's platform, as the platform attribute names it (the Switch's
game is built as Android's, with HALO_SWITCH too: "android" is the Android
app's; the PS5's as the desktop's, with HALO_PS5: "desktop" is the PC's) */
#if defined(HALO_SWITCH)
#define MENU_PLATFORM "switch"
#elif defined(HALO_PS5)
#define MENU_PLATFORM "ps5"
#elif defined(HALO_ANDROID)
#define MENU_PLATFORM "android"
#elif defined(HALO_WEB)
#define MENU_PLATFORM "web"
#else
#define MENU_PLATFORM "desktop"
#endif

/* whether the element is for this platform (its platform attribute: the
platforms it is for, separated by spaces) */
static int for_this_platform(struct reader *reader, const XML_Char **attributes)
{
	int index;

	for (index = 0; attributes[index]; index += 2)
	{
		if (!strcmp(attributes[index], "platform"))
		{
			const char *name = attributes[index + 1];
			int found = 0;

			while (*name)
			{
				size_t length = strcspn(name, " ");

				if (length)
				{
					if ((length != 7 || strncmp(name, "desktop", 7)) && (length != 7 || strncmp(name, "android", 7)) &&
						(length != 3 || strncmp(name, "web", 3)) && (length != 6 || strncmp(name, "switch", 6)) &&
						(length != 3 || strncmp(name, "ps5", 3)))
					{
						reader_error(reader, "platform=\"%s\" names one that is not desktop, android, switch, ps5 or web",
							attributes[index + 1]);
						return 1;
					}
					if (length == strlen(MENU_PLATFORM) && !strncmp(name, MENU_PLATFORM, length))
						found = 1;
				}
				name += length;
				while (*name == ' ')
					name++;
			}
			return found;
		}
	}
	return 1;
}

/* room for one more element in an array of count; NULL when out of memory,
which fails the reading (the array is then as it was) */
static void *grow(struct reader *reader, void *array, long count, size_t size)
{
	void *grown = realloc(array, (size_t)(count + 1) * size);

	if (!grown)
		reader_error(reader, "out of memory");
	return grown;
}

static int grow_last(struct reader *reader, long **array, long count)
{
	long *grown = grow(reader, *array, count, sizeof(**array));

	if (!grown)
		return 0;
	grown[count] = HALO_MENU_NONE;
	*array = grown;
	return 1;
}

/* room in array for one more of its count elements, else the reading
function returns (out of memory: the reading has failed) */
#define GROW(reader, array, count) \
	do \
	{ \
		void *grown = grow((reader), (array), (count), sizeof(*(array))); \
		if (!grown) \
			return; \
		(array) = grown; \
	} while (0)

#define GROW_RET(reader, array, count, retval) \
	do \
	{ \
		void *grown = grow((reader), (array), (count), sizeof(*(array))); \
		if (!grown) \
			return (retval); \
		(array) = grown; \
	} while (0)

/* adds index to a widget's list (first, and each item's next) */
#define LIST_ADD(reader, owner, first, last, items, index) \
	do \
	{ \
		if ((reader)->last[owner] == HALO_MENU_NONE) \
			(reader)->menus.widgets[owner].first = (index); \
		else \
			(reader)->menus.items[(reader)->last[owner]].next = (index); \
		(reader)->last[owner] = (index); \
	} while (0)

static long read_bitmap(struct reader *reader, const XML_Char **attributes)
{
	struct halo_menus *menus = &reader->menus;
	struct halo_menu_bitmap bitmap;
	const char *frames = NULL;
	long width = 0, height = 0;
	long i, target = HALO_MENU_NONE;
	struct attribute table[] =
	{
		{ "name", &bitmap.name }, { "frames", &frames }, { "width", NULL, &width }, { "height", NULL, &height },
	};

	memset(&bitmap, 0, sizeof(bitmap));
	bitmap.first_frame = menus->frame_count;
	bitmap.file = reader->file;
	bitmap.line = current_line(reader);
	read_attributes(reader, "bitmap", attributes, table, sizeof(table) / sizeof(*table));
	reader->bitmap_frames_attribute = frames != NULL;
	/* (frames="a.png b.png", all width by height, or <frame>s) */
	while (frames && *frames && !reader->failed)
	{
		struct halo_menu_frame *grown;
		size_t length;

		frames += strspn(frames, " \t\r\n");
		length = strcspn(frames, " \t\r\n");
		if (!length)
			break;
		/* (a bitmap's count of frames is a short of the game's) */
		if (bitmap.frame_count >= 32767)
		{
			reader_error(reader, "a bitmap has too many frames");
			break;
		}
		grown = grow(reader, menus->frames, menus->frame_count, sizeof(*menus->frames));
		if (!grown)
			break;
		menus->frames = grown;
		memset(&menus->frames[menus->frame_count], 0, sizeof(*menus->frames));
		menus->frames[menus->frame_count].png = copy_length(frames, length);
		if (!menus->frames[menus->frame_count].png)
		{
			reader_error(reader, "out of memory");
			break;
		}
		menus->frames[menus->frame_count].width = width;
		menus->frames[menus->frame_count].height = height;
		menus->frame_count++;
		bitmap.frame_count++;
		frames += length;
	}
	if (!reader->failed && !bitmap.name)
		reader_error(reader, "a <bitmap> needs a name");
	if (!reader->failed && bitmap.name)
	{
		for (i = 0; i < menus->bitmap_count; i++)
		{
			if (!strcmp(menus->bitmaps[i].name, bitmap.name))
			{
				target = i;
				break;
			}
		}
	}
	if (target >= 0)
	{
		menus->bitmaps[target] = bitmap;
		return target;
	}
	GROW_RET(reader, menus->bitmaps, menus->bitmap_count, HALO_MENU_NONE);
	target = menus->bitmap_count++;
	menus->bitmaps[target] = bitmap;
	return target;
}

static void read_frame(struct reader *reader, const XML_Char **attributes, long owner)
{
	struct halo_menus *menus = &reader->menus;
	struct halo_menu_frame frame;
	struct attribute table[] =
	{
		{ "png", &frame.png }, { "map", &frame.map }, { "index", NULL, &frame.index },
		{ "width", NULL, &frame.width }, { "height", NULL, &frame.height },
		{ "x", NULL, &frame.x }, { "y", NULL, &frame.y },
	};

	memset(&frame, 0, sizeof(frame));
	frame.index = -1;
	read_attributes(reader, "frame", attributes, table, sizeof(table) / sizeof(*table));
	if (!reader->failed && (frame.png != NULL) == (frame.map != NULL))
		reader_error(reader, "a <frame> has a png or a map bitmap, not both");
	else if (!reader->failed && frame.png && (frame.width <= 0 || frame.height <= 0))
		reader_error(reader, "a <frame> with a png needs width and height");
	else if (!reader->failed && frame.map && frame.index < 0)
		reader_error(reader, "a <frame> of a map bitmap needs its index");
	else if (!reader->failed && frame.map && (frame.width < 0 || frame.height < 0 || !frame.width != !frame.height))
		reader_error(reader, "a <frame> of a map bitmap is scaled to a width and a height, or neither");
	else if (!reader->failed && (frame.x || frame.y) && (!frame.map || !frame.width))
		reader_error(reader, "only a scaled <frame> of a map bitmap is placed at an x and y");
	if (!reader->failed && reader->bitmap_frames_attribute)
		reader_error(reader, "a bitmap's <frame>s and frames= cannot be mixed");
	if (frame.index < 0)
		frame.index = 0;
	if (menus->bitmaps[owner].frame_count >= 32767)
	{
		reader_error(reader, "a bitmap has too many frames");
		return;
	}
	GROW(reader, menus->frames, menus->frame_count);
	menus->frames[menus->frame_count++] = frame;
	menus->bitmaps[owner].frame_count++;
}

static long read_strings(struct reader *reader, const XML_Char **attributes)
{
	struct halo_menus *menus = &reader->menus;
	struct halo_menu_strings strings;
	long i, target = HALO_MENU_NONE;
	struct attribute table[] = { { "name", &strings.name }, { "map", &strings.map } };

	memset(&strings, 0, sizeof(strings));
	strings.first = menus->string_count;
	strings.file = reader->file;
	strings.line = current_line(reader);
	read_attributes(reader, "strings", attributes, table, sizeof(table) / sizeof(*table));
	if (!reader->failed && !strings.name)
		reader_error(reader, "a <strings> needs a name");
	if (!reader->failed && strings.name)
	{
		for (i = 0; i < menus->string_list_count; i++)
		{
			if (!strcmp(menus->string_lists[i].name, strings.name))
			{
				target = i;
				break;
			}
		}
	}
	if (target >= 0)
	{
		menus->string_lists[target] = strings;
		return target;
	}
	GROW_RET(reader, menus->string_lists, menus->string_list_count, HALO_MENU_NONE);
	target = menus->string_list_count++;
	menus->string_lists[target] = strings;
	return target;
}

static void read_string(struct reader *reader, const XML_Char **attributes, long owner)
{
	struct halo_menus *menus = &reader->menus;
	const char *text = NULL;
	long map = HALO_MENU_NONE, map_given = 0;
	struct attribute table[] = { { "text", &text }, { "map", NULL, &map, &map_given } };

	read_attributes(reader, "string", attributes, table, sizeof(table) / sizeof(*table));
	if (!reader->failed && !text)
		reader_error(reader, "a <string> needs text");
	if (!reader->failed && map_given && (map < 0 || !menus->string_lists[owner].map))
		reader_error(reader, "a <string>'s map= is an index in its <strings>' map list");
	GROW(reader, menus->string_maps, menus->string_count);
	menus->string_maps[menus->string_count] = map_given ? map : HALO_MENU_NONE;
	GROW(reader, menus->strings, menus->string_count);
	menus->strings[menus->string_count++] = text ? text : "";
	menus->string_lists[owner].count++;
}

static void child_add(struct reader *reader, long parent, long nested, const char *widget, long x, long y,
	const char *controller)
{
	struct halo_menus *menus = &reader->menus;
	struct halo_menu_child child;
	long index = menus->child_count;

	memset(&child, 0, sizeof(child));
	child.nested = nested;
	child.widget = widget;
	child.x = x;
	child.y = y;
	child.controller = controller;
	child.next = HALO_MENU_NONE;
	child.file = reader->file;
	child.line = current_line(reader);
	GROW(reader, menus->children, menus->child_count);
	menus->children[menus->child_count++] = child;
	LIST_ADD(reader, parent, first_child, last_child, children, index);
}

static void read_widget(struct reader *reader, const XML_Char **attributes, long parent)
{
	struct halo_menus *menus = &reader->menus;
	struct halo_menu_widget widget;
	long index = menus->widget_count;
	const char *child_controller = NULL;
	struct attribute table[] =
	{
		{ "name", &widget.name }, { "type", &widget.type }, { "controller", &widget.controller },
		{ "flags", &widget.flags }, { "bitmap", &widget.bitmap }, { "text", &widget.text },
		{ "strings", &widget.strings }, { "values", &widget.values }, { "setting", &widget.setting },
		{ "font", &widget.font }, { "color", &widget.color }, { "align", &widget.align },
		{ "description", &widget.description }, { "string_list", &widget.string_list },
		{ "list_flags", &widget.list_flags }, { "text_flags", &widget.text_flags },
		{ "header_bitmap", &widget.header_bitmap }, { "footer_bitmap", &widget.footer_bitmap },
		{ "header_bounds", &widget.header_bounds }, { "footer_bounds", &widget.footer_bounds },
		{ "child_controller", &child_controller },
		{ "x", NULL, &widget.x }, { "y", NULL, &widget.y }, { "left", NULL, &widget.left },
		{ "top", NULL, &widget.top }, { "width", NULL, &widget.width, &widget.has_width },
		{ "height", NULL, &widget.height, &widget.has_height }, { "text_x", NULL, &widget.text_x },
		{ "text_y", NULL, &widget.text_y }, { "auto_close", NULL, &widget.auto_close },
		{ "auto_close_fade", NULL, &widget.auto_close_fade }, { "string_index", NULL, &widget.string_index },
		{ "text_scale", NULL, &widget.text_scale },
	};

	memset(&widget, 0, sizeof(widget));
	widget.parent = parent;
	widget.first_child = widget.first_handler = widget.first_input = HALO_MENU_NONE;
	widget.first_conditional = widget.first_replace = HALO_MENU_NONE;
	widget.file = reader->file;
	widget.line = current_line(reader);
	read_attributes(reader, "widget", attributes, table, sizeof(table) / sizeof(*table));
	if (!reader->failed && !widget.name)
		reader_error(reader, "a <widget> needs a name");
	GROW(reader, menus->widgets, index);
	menus->widgets[index] = widget;
	menus->widget_count++;
	if (!grow_last(reader, &reader->last_child, index))
		return;
	if (!grow_last(reader, &reader->last_handler, index))
		return;
	if (!grow_last(reader, &reader->last_input, index))
		return;
	if (!grow_last(reader, &reader->last_conditional, index))
		return;
	if (!grow_last(reader, &reader->last_replace, index))
		return;
	if (parent != HALO_MENU_NONE)
		child_add(reader, parent, index, NULL, widget.x, widget.y, child_controller);
}

static void read_child(struct reader *reader, const XML_Char **attributes, long owner)
{
	const char *widget = NULL, *controller = NULL;
	long x = 0, y = 0;
	struct attribute table[] =
	{
		{ "widget", &widget }, { "controller", &controller }, { "x", NULL, &x }, { "y", NULL, &y },
	};

	read_attributes(reader, "child", attributes, table, sizeof(table) / sizeof(*table));
	if (!reader->failed && !widget)
		reader_error(reader, "a <child> needs a widget");
	child_add(reader, owner, HALO_MENU_NONE, widget, x, y, controller);
}

static void read_handler(struct reader *reader, const XML_Char **attributes, long owner)
{
	struct halo_menus *menus = &reader->menus;
	struct halo_menu_handler handler;
	long index = menus->handler_count;
	const char *back = NULL, *branch = NULL;
	struct attribute table[] =
	{
		{ "event", &handler.event }, { "run", &handler.run }, { "script", &handler.script },
		{ "open", &handler.open }, { "replace", &handler.replace }, { "close", &handler.close },
		{ "widget", &handler.widget }, { "focus", &handler.focus }, { "reload", &handler.reload },
		{ "sound", &handler.sound }, { "otherwise", &handler.otherwise }, { "label", &handler.label },
		{ "back", &back }, { "branch", &branch },
	};

	memset(&handler, 0, sizeof(handler));
	handler.next = HALO_MENU_NONE;
	handler.file = reader->file;
	handler.line = current_line(reader);
	read_attributes(reader, "on", attributes, table, sizeof(table) / sizeof(*table));
	if ((back && strcmp(back, "true") && strcmp(back, "false")) ||
		(branch && strcmp(branch, "true") && strcmp(branch, "false")))
		reader_error(reader, "back and branch are \"true\" or \"false\"");
	handler.back = back && !strcmp(back, "true");
	handler.branch = branch && !strcmp(branch, "true");
	if (!reader->failed && !handler.event)
		reader_error(reader, "an <on> needs an event");
	GROW(reader, menus->handlers, index);
	menus->handlers[index] = handler;
	menus->handler_count++;
	LIST_ADD(reader, owner, first_handler, last_handler, handlers, index);
}

static void read_input(struct reader *reader, const XML_Char **attributes, long owner)
{
	struct halo_menus *menus = &reader->menus;
	struct halo_menu_input input;
	long index = menus->input_count;
	struct attribute table[] = { { "input", &input.input } };

	memset(&input, 0, sizeof(input));
	input.next = HALO_MENU_NONE;
	input.file = reader->file;
	input.line = current_line(reader);
	read_attributes(reader, "data", attributes, table, sizeof(table) / sizeof(*table));
	if (!reader->failed && !input.input)
		reader_error(reader, "a <data> needs an input");
	GROW(reader, menus->inputs, index);
	menus->inputs[index] = input;
	menus->input_count++;
	LIST_ADD(reader, owner, first_input, last_input, inputs, index);
}

static void read_conditional(struct reader *reader, const XML_Char **attributes, long owner)
{
	struct halo_menus *menus = &reader->menus;
	struct halo_menu_conditional conditional;
	long index = menus->conditional_count;
	const char *if_failed = NULL;
	struct attribute table[] = { { "widget", &conditional.widget }, { "if_failed", &if_failed } };

	memset(&conditional, 0, sizeof(conditional));
	conditional.next = HALO_MENU_NONE;
	conditional.file = reader->file;
	conditional.line = current_line(reader);
	read_attributes(reader, "conditional", attributes, table, sizeof(table) / sizeof(*table));
	if (if_failed && strcmp(if_failed, "true") && strcmp(if_failed, "false"))
		reader_error(reader, "if_failed is \"true\" or \"false\"");
	conditional.if_failed = if_failed && !strcmp(if_failed, "true");
	if (!reader->failed && !conditional.widget)
		reader_error(reader, "a <conditional> needs a widget");
	GROW(reader, menus->conditionals, index);
	menus->conditionals[index] = conditional;
	menus->conditional_count++;
	LIST_ADD(reader, owner, first_conditional, last_conditional, conditionals, index);
}

static void read_replace(struct reader *reader, const XML_Char **attributes, long owner)
{
	struct halo_menus *menus = &reader->menus;
	struct halo_menu_replace replace;
	long index = menus->replace_count;
	struct attribute table[] = { { "search", &replace.search }, { "function", &replace.function } };

	memset(&replace, 0, sizeof(replace));
	replace.next = HALO_MENU_NONE;
	replace.file = reader->file;
	replace.line = current_line(reader);
	read_attributes(reader, "replace", attributes, table, sizeof(table) / sizeof(*table));
	if (!reader->failed && !replace.search)
		reader_error(reader, "a <replace> needs a search");
	GROW(reader, menus->replaces, index);
	menus->replaces[index] = replace;
	menus->replace_count++;
	LIST_ADD(reader, owner, first_replace, last_replace, replaces, index);
}

static void read_menus(struct reader *reader, const XML_Char **attributes)
{
	const char *root = NULL;
	struct attribute table[] = { { "root", &root } };

	read_attributes(reader, "menus", attributes, table, sizeof(table) / sizeof(*table));
	if (root)
		reader->menus.root = root;
}

static void read_override(struct reader *reader, const XML_Char **attributes)
{
	struct menu_override_entry ov;
	struct menu_override_entry *grown;
	struct attribute table[] =
	{
		{ "widget", &ov.widget }, { "parent", &ov.parent }, { "child", &ov.child },
		{ "bitmap", &ov.bitmap }, { "color", &ov.color }, { "font", &ov.font },
		{ "align", &ov.align }, { "text", &ov.text }, { "png", &ov.png }, { "hidden", &ov.hidden },
		{ "x", NULL, &ov.x, &ov.has_x }, { "y", NULL, &ov.y, &ov.has_y },
		{ "left", NULL, &ov.left, &ov.has_left }, { "top", NULL, &ov.top, &ov.has_top },
		{ "width", NULL, &ov.width, &ov.has_width }, { "height", NULL, &ov.height, &ov.has_height },
		{ "text_x", NULL, &ov.text_x, &ov.has_text_x }, { "text_y", NULL, &ov.text_y, &ov.has_text_y },
		{ "text_scale", NULL, &ov.text_scale, &ov.has_text_scale },
		{ "frame", NULL, &ov.frame, &ov.has_frame },
	};

	memset(&ov, 0, sizeof(ov));
	reader->soft_errors = 1;
	reader->soft_failed = 0;
	read_attributes(reader, "override", attributes, table, sizeof(table) / sizeof(*table));
	reader->soft_errors = 0;
	if (reader->soft_failed || reader->failed)
	{
		reader->soft_failed = 0;
		return;
	}
	grown = grow(reader, s_overrides, s_override_count, sizeof(*s_overrides));
	if (!grown)
		return;
	s_overrides = grown;
	s_overrides[s_override_count++] = ov;
}

static void menu_frame_ensure_png_dims(struct halo_menu_frame *fr, char const *png_path)
{
	unsigned long sz = 0;
	unsigned char const *d = NULL;
	unsigned char *owned = NULL;

	if (!fr)
		return;
	if (fr->width > 0 && fr->height > 0)
	{
		if (fr->width > 4096) fr->width = 4096;
		if (fr->height > 4096) fr->height = 4096;
		return;
	}
	if (png_path && png_path[0] && path_inside_folder(png_path))
	{
		d = file_data(png_path, &sz);
		if (!d)
		{
			owned = ui_theme_read_file(png_path, &sz);
			d = owned;
		}
	}
	if (d && sz >= 24 && memcmp(d, "\x89PNG\r\n\x1a\n", 8) == 0)
	{
		unsigned long pw = ((unsigned long)d[16] << 24) | ((unsigned long)d[17] << 16) |
			((unsigned long)d[18] << 8) | (unsigned long)d[19];
		unsigned long ph = ((unsigned long)d[20] << 24) | ((unsigned long)d[21] << 16) |
			((unsigned long)d[22] << 8) | (unsigned long)d[23];

		if (pw >= 1 && ph >= 1)
		{
			fr->width = (long)(pw > 4096 ? 4096 : pw);
			fr->height = (long)(ph > 4096 ? 4096 : ph);
		}
	}
	if (owned)
		free(owned);
	if (fr->width <= 0) fr->width = 256;
	if (fr->height <= 0) fr->height = 256;
}

static long clamp_override_coord(long v)
{
	if (v < -1200) return -1200;
	if (v > 1800) return 1800;
	return v;
}

static long clamp_override_size(long v)
{
	if (v < 1) return 1;
	if (v > 2048) return 2048;
	return v;
}

static void apply_overrides(struct reader *reader)
{
	struct halo_menus *menus = &reader->menus;
	long idx;

	for (idx = 0; idx < s_override_count && !reader->failed; idx++)
	{
		struct menu_override_entry const *ov = &s_overrides[idx];
		long i;

		if (ov->bitmap && !ov->widget)
		{
			for (i = 0; i < menus->bitmap_count; i++)
			{
				if (!strcmp(menus->bitmaps[i].name, ov->bitmap))
				{
					long fidx = ov->has_frame ? ov->frame : 0;

					if (fidx >= 0 && fidx < menus->bitmaps[i].frame_count)
					{
						struct halo_menu_frame *fr = &menus->frames[menus->bitmaps[i].first_frame + fidx];

						if (ov->png) { fr->png = ov->png; fr->map = NULL; fr->fit_bounds = 1; }
						if (ov->has_width && ov->width > 0) { fr->width = ov->width; fr->fit_bounds = 1; }
						if (ov->has_height && ov->height > 0) { fr->height = ov->height; fr->fit_bounds = 1; }
						if (ov->png) menu_frame_ensure_png_dims(fr, fr->png);
					}
					break;
				}
			}
		}
		if (ov->parent && ov->child)
		{
			for (i = 0; i < menus->widget_count; i++)
			{
				if (!strcmp(menus->widgets[i].name, ov->parent))
				{
					long c = menus->widgets[i].first_child;

					while (c != HALO_MENU_NONE)
					{
						struct halo_menu_child *ch = &menus->children[c];
						char const *cname = ch->widget ? ch->widget :
							(ch->nested >= 0 && ch->nested < menus->widget_count ? menus->widgets[ch->nested].name : "");

						if (!strcmp(cname, ov->child))
						{
							if (ov->has_x) ch->x = clamp_override_coord(ov->x);
							if (ov->has_y) ch->y = clamp_override_coord(ov->y);
							if (ov->hidden && (!strcmp(ov->hidden, "true") || !strcmp(ov->hidden, "false")))
							{
								int hide_flag = !strcmp(ov->hidden, "true") ? 1 : 0;
								long wi;
								for (wi = 0; wi < menus->widget_count; wi++)
								{
									if (!strcmp(menus->widgets[wi].name, cname))
										menus->widgets[wi].hidden = hide_flag;
								}
							}
						}
						c = ch->next;
					}
				}
			}
		}
		if (ov->widget)
		{
			for (i = 0; i < menus->widget_count; i++)
			{
				if (!strcmp(menus->widgets[i].name, ov->widget))
				{
					struct halo_menu_widget *w = &menus->widgets[i];
					long k;

					if (ov->has_x) w->x = clamp_override_coord(ov->x);
					if (ov->has_y) w->y = clamp_override_coord(ov->y);
					if (ov->has_left) w->left = clamp_override_coord(ov->left);
					if (ov->has_top) w->top = clamp_override_coord(ov->top);
					if (ov->has_width && ov->width > 0)
					{
						long cw = clamp_override_size(ov->width);
						if (!w->has_width || cw != w->width)
							w->fit_bounds = 1;
						w->width = cw;
						w->has_width = 1;
					}
					if (ov->has_height && ov->height > 0)
					{
						long ch_val = clamp_override_size(ov->height);
						if (!w->has_height || ch_val != w->height)
							w->fit_bounds = 1;
						w->height = ch_val;
						w->has_height = 1;
					}
					if (ov->color) w->color = ov->color;
					if (ov->font) w->font = ov->font;
					if (ov->align) w->align = ov->align;
					if (ov->text) { w->text = ov->text; w->string_list = NULL; }
					if (ov->bitmap) w->bitmap = ov->bitmap;
					if (ov->has_text_x) w->text_x = ov->text_x;
					if (ov->has_text_y) w->text_y = ov->text_y;
					if (ov->has_text_scale) w->text_scale = ov->text_scale;
					if (ov->png && ov->png[0])
					{
						char bname[220];
						long bmatch = -1;
						long bi;

						w->fit_bounds = 1;
						snprintf(bname, sizeof(bname), "custom/%s", ov->widget);
						for (bi = 0; bi < menus->bitmap_count; bi++)
						{
							if (!strcmp(menus->bitmaps[bi].name, bname))
							{
								bmatch = bi;
								break;
							}
						}
						if (bmatch < 0)
						{
							struct halo_menu_bitmap bmp;
							struct halo_menu_frame fr;
							struct halo_menu_bitmap *bg;
							struct halo_menu_frame *fg;

							memset(&bmp, 0, sizeof(bmp));
							memset(&fr, 0, sizeof(fr));
							bmp.name = copy(bname);
							bmp.first_frame = menus->frame_count;
							bmp.frame_count = 1;
							bmp.fit_bounds = 1;
							bmp.file = ov->widget;
							bmp.line = 1;
							fr.png = ov->png;
							fr.width = w->width > 0 ? (w->width > 4096 ? 4096 : w->width) : 0;
							fr.height = w->height > 0 ? (w->height > 4096 ? 4096 : w->height) : 0;
							menu_frame_ensure_png_dims(&fr, fr.png);
							fg = grow(reader, menus->frames, menus->frame_count, sizeof(*menus->frames));
							if (fg)
							{
								menus->frames = fg;
								menus->frames[menus->frame_count++] = fr;
								bg = grow(reader, menus->bitmaps, menus->bitmap_count, sizeof(*menus->bitmaps));
								if (bg)
								{
									menus->bitmaps = bg;
									menus->bitmaps[menus->bitmap_count++] = bmp;
									w->bitmap = bmp.name;
								}
							}
						}
						else
						{
							struct halo_menu_frame *fr = &menus->frames[menus->bitmaps[bmatch].first_frame];
							fr->png = ov->png;
							fr->map = NULL;
							fr->fit_bounds = 1;
							if (w->width > 0) fr->width = w->width;
							if (w->height > 0) fr->height = w->height;
							w->bitmap = menus->bitmaps[bmatch].name;
						}
					}
					if (ov->hidden)
					{
						if (!strcmp(ov->hidden, "true"))
							w->hidden = 1;
						else if (!strcmp(ov->hidden, "false"))
							w->hidden = 0;
					}
					if (ov->has_x || ov->has_y)
					{
						for (k = 0; k < menus->child_count; k++)
						{
							struct halo_menu_child *ch = &menus->children[k];
							char const *cname = ch->widget ? ch->widget :
								(ch->nested == i ? ov->widget : NULL);

							if (cname && !strcmp(cname, ov->widget))
							{
								if (ov->has_x) ch->x = clamp_override_coord(ov->x);
								if (ov->has_y) ch->y = clamp_override_coord(ov->y);
							}
						}
					}
					break;
				}
			}
		}
	}
	/* Also apply any [bitmaps] entries in theme.toml keyed by bitmap group name (e.g. "bitmaps/alert_bkd" or "bitmaps/alert_bkd:0") */
	if (!reader->failed && !s_force_embedded && !ui_theme_is_default_active())
	{
		long bcount = ui_theme_asset_map_count(UI_THEME_SECTION_BITMAPS);
		long bi;

		for (bi = 0; bi < bcount; bi++)
		{
			char bkey[160], bpath[256];
			size_t klen;
			char *colon;
			long fidx = 0;
			long i;

			if (!ui_theme_asset_map_get(UI_THEME_SECTION_BITMAPS, bi, bkey, sizeof(bkey), bpath, sizeof(bpath)))
				continue;
			klen = strlen(bkey);
			if (klen > 4 && (!strcmp(bkey + klen - 4, ".png") || !strcmp(bkey + klen - 4, ".PNG")))
				continue;
			colon = strrchr(bkey, ':');
			if (colon && colon[1] >= '0' && colon[1] <= '9')
			{
				*colon = '\0';
				fidx = strtol(colon + 1, NULL, 10);
			}
			for (i = 0; i < menus->bitmap_count; i++)
			{
				if (!strcmp(menus->bitmaps[i].name, bkey) &&
					fidx >= 0 && fidx < menus->bitmaps[i].frame_count)
				{
					struct halo_menu_frame *fr = &menus->frames[menus->bitmaps[i].first_frame + fidx];
					unsigned long test_sz = 0;
					unsigned char *test_data = ui_theme_read_file(bpath, &test_sz);

					if (test_data)
					{
						free(test_data);
						fr->png = copy(bpath);
						fr->map = NULL;
						fr->fit_bounds = 1;
						menu_frame_ensure_png_dims(fr, fr->png);
					}
					break;
				}
			}
		}
	}
}

static void XMLCALL element_start(void *data, const XML_Char *name, const XML_Char **attributes)
{
	struct reader *reader = data;
	enum element parent = reader->depth ? reader->elements[reader->depth - 1] : _element_none;
	long owner = reader->depth ? reader->owners[reader->depth - 1] : HALO_MENU_NONE;
	enum element element = _element_none;

	if (reader->failed)
		return;
	if (reader->skipping || !for_this_platform(reader, attributes))
	{
		reader->skipping++;
		return;
	}
	if (reader->depth == MAXIMUM_DEPTH)
	{
		reader_error(reader, "elements nested too deeply");
		return;
	}
	if (!strcmp(name, "menus") && parent == _element_none)
	{
		element = _element_menus;
		read_menus(reader, attributes);
	}
	else if (!strcmp(name, "bitmap") && parent == _element_menus)
	{
		element = _element_bitmap;
		owner = read_bitmap(reader, attributes);
	}
	else if (!strcmp(name, "frame") && parent == _element_bitmap)
	{
		element = _element_frame;
		read_frame(reader, attributes, owner);
	}
	else if (!strcmp(name, "strings") && parent == _element_menus)
	{
		element = _element_strings;
		owner = read_strings(reader, attributes);
	}
	else if (!strcmp(name, "override") && parent == _element_menus)
	{
		element = _element_override;
		read_override(reader, attributes);
	}
	else if (!strcmp(name, "string") && parent == _element_strings)
	{
		element = _element_string;
		read_string(reader, attributes, owner);
	}
	else if (!strcmp(name, "widget") && (parent == _element_menus || parent == _element_widget))
	{
		element = _element_widget;
		read_widget(reader, attributes, parent == _element_widget ? owner : HALO_MENU_NONE);
		owner = reader->menus.widget_count - 1;
	}
	else if (parent == _element_widget)
	{
		if (!strcmp(name, "child"))
		{
			element = _element_child;
			read_child(reader, attributes, owner);
		}
		else if (!strcmp(name, "on"))
		{
			element = _element_on;
			read_handler(reader, attributes, owner);
		}
		else if (!strcmp(name, "data"))
		{
			element = _element_data;
			read_input(reader, attributes, owner);
		}
		else if (!strcmp(name, "conditional"))
		{
			element = _element_conditional;
			read_conditional(reader, attributes, owner);
		}
		else if (!strcmp(name, "replace"))
		{
			element = _element_replace;
			read_replace(reader, attributes, owner);
		}
	}
	if (element == _element_none)
	{
		reader_error(reader, "<%s> cannot be here", name);
		return;
	}
	reader->elements[reader->depth] = element;
	reader->owners[reader->depth] = owner;
	reader->depth++;
}

static void XMLCALL element_end(void *data, const XML_Char *name)
{
	struct reader *reader = data;

	(void)name;
	if (reader->skipping)
		reader->skipping--;
	else if (reader->depth)
		reader->depth--;
}

static void XMLCALL text(void *data, const XML_Char *characters, int length)
{
	struct reader *reader = data;
	int index;

	if (reader->failed || reader->skipping)
		return;
	for (index = 0; index < length; index++)
	{
		if (!strchr(" \t\r\n", characters[index]))
		{
			reader_error(reader, "text belongs in an attribute (text=\"...\")");
			return;
		}
	}
}

static int read_file(struct reader *reader, const struct menu_file *file)
{
	reader->file = file->path;
	reader->depth = 0;
	reader->skipping = 0;
	reader->parser = XML_ParserCreate("UTF-8");
	if (!reader->parser)
	{
		platform_log("menus: %s: no XML parser (out of memory)", file->path);
		reader->failed = 1;
		return 0;
	}
	XML_SetUserData(reader->parser, reader);
	XML_SetElementHandler(reader->parser, element_start, element_end);
	XML_SetCharacterDataHandler(reader->parser, text);
	if (XML_Parse(reader->parser, (const char *)file->data, (int)file->size, XML_TRUE) == XML_STATUS_ERROR &&
		!reader->failed)
	{
		platform_log("menus: %s:%lu:%lu: %s", file->path, (unsigned long)XML_GetCurrentLineNumber(reader->parser),
			(unsigned long)XML_GetCurrentColumnNumber(reader->parser),
			XML_ErrorString(XML_GetErrorCode(reader->parser)));
		reader->failed = 1;
	}
	XML_ParserFree(reader->parser);
	return !reader->failed;
}

/* ---------- public code */

static void menus_free_cached(void)
{
	long i;

	free(s_menus_cached.bitmaps);
	free(s_menus_cached.frames);
	free(s_menus_cached.string_lists);
	free(s_menus_cached.strings);
	free(s_menus_cached.string_maps);
	free(s_menus_cached.widgets);
	free(s_menus_cached.children);
	free(s_menus_cached.handlers);
	free(s_menus_cached.inputs);
	free(s_menus_cached.conditionals);
	free(s_menus_cached.replaces);
	memset(&s_menus_cached, 0, sizeof(s_menus_cached));
	free(s_overrides);
	s_overrides = NULL;
	s_override_count = 0;
	for (i = 0; i < tracked_string_count; i++)
		free(tracked_strings[i]);
	free(tracked_strings);
	tracked_strings = NULL;
	tracked_string_count = 0;
	tracked_string_cap = 0;
}

struct halo_menus const *halo_menus_load_safe_fallback(int drop_overrides)
{
	halo_menus_art_forget();
	files_clear();
	menus_free_cached();
	s_menus_read = 0;
	s_menus_succeeded = 0;
	if (drop_overrides)
	{
		struct halo_menus const *fb;
		s_force_embedded = 1;
		s_skip_full_theme_xml = 0;
		fb = halo_menus_load();
		s_force_embedded = 0;
		return fb;
	}
	{
		struct halo_menus const *fb;
		s_skip_full_theme_xml = 1;
		fb = halo_menus_load();
		s_skip_full_theme_xml = 0;
		return fb;
	}
}

int halo_menus_used_external_xml(void)
{
	return s_used_external_xml;
}

void halo_menus_reload(void)
{
	halo_menus_art_forget();
	files_clear();
	menus_free_cached();
	s_menus_read = 0;
	s_menus_succeeded = 0;
	ui_theme_reload_all_configs();
}

struct halo_menus const *halo_menus_load(void)
{
	struct reader reader;
	long index;

	if (s_menus_read)
		return s_menus_succeeded ? &s_menus_cached : NULL;
	s_menus_read = 1;
	free(s_overrides);
	s_overrides = NULL;
	s_override_count = 0;
	files_gather();
	memset(&reader, 0, sizeof(reader));
	for (index = 0; index < file_count && !reader.failed; index++)
	{
		size_t length = strlen(files[index].path);

		if (length > 4 && !strcmp(files[index].path + length - 4, ".xml"))
			read_file(&reader, &files[index]);
	}
	if (!reader.failed)
		apply_overrides(&reader);
	free(reader.last_child);
	free(reader.last_handler);
	free(reader.last_input);
	free(reader.last_conditional);
	free(reader.last_replace);
	if ((reader.failed || !reader.menus.widget_count) && !s_force_embedded)
	{
		platform_log("menus: theme/loose XML had a problem; falling back to embedded PC menus");
		free(reader.menus.bitmaps);
		free(reader.menus.frames);
		free(reader.menus.string_lists);
		free(reader.menus.strings);
		free(reader.menus.string_maps);
		free(reader.menus.widgets);
		free(reader.menus.children);
		free(reader.menus.handlers);
		free(reader.menus.inputs);
		free(reader.menus.conditionals);
		free(reader.menus.replaces);
		free(s_overrides);
		s_overrides = NULL;
		s_override_count = 0;
		s_force_embedded = 1;
		s_menus_read = 0;
		{
			struct halo_menus const *fb = halo_menus_load();
			s_force_embedded = 0;
			return fb;
		}
	}
	if (reader.failed || !reader.menus.widget_count)
	{
		if (reader.failed)
			platform_log("menus: the files have a problem; using the game's own menus");
		return NULL;
	}
	if (!reader.menus.root)
		reader.menus.root = "main_menu";
	s_menus_cached = reader.menus;
	s_menus_succeeded = 1;
	return &s_menus_cached;
}

long halo_menus_utf16(char const *utf8, unsigned short *out, long capacity)
{
	const unsigned char *in = (const unsigned char *)utf8;
	long count = 0;

	while (*in && count < capacity - 1)
	{
		unsigned long code = *in++;

		if (code == '\\' && *in == 'n')
		{
			in++;
			if (count + 2 >= capacity)
				break;
			out[count++] = '\r';
			out[count++] = '\n';
			continue;
		}
		if (code >= 0xC0)
		{
			int more = code >= 0xF0 ? 3 : code >= 0xE0 ? 2 : 1;

			code &= 0x3F >> more;
			while (more-- && (*in & 0xC0) == 0x80)
				code = (code << 6) | (*in++ & 0x3F);
		}
		/* (beyond the 16-bit characters: the game's fonts have none) */
		out[count++] = code < 0x10000 ? (unsigned short)code : '?';
	}
	out[count++] = 0;
	return count;
}

void halo_menus_log(char const *file, long line, char const *message, char const *detail)
{
	platform_log("menus: %s:%ld: %s%s%s", file ? file : "?", line, message, detail ? " " : "", detail ? detail : "");
}

/* ---------- art */

static struct
{
	unsigned long data;
	char *png;
	unsigned char *rgba;
	unsigned long rgba_w;
	unsigned long rgba_h;
	unsigned int texture;
	unsigned long levels;
	int failed;
} art[MAXIMUM_ART];
static long art_count;
static unsigned long art_forget_generation = 0;
#if defined(HALO_SWITCH) || defined(HALO_ANDROID) || defined(HALO_PS5)
/* changed whenever the art registered changes (menu_art_serial) */
static unsigned long art_serial = 1;
#endif
/* a bit of 4096 for each bitmap's Data (art_filter_bit): a texture whose
bit is clear is no menu's, found without searching the bitmaps, as the
renderer asks for each texture it binds */
static unsigned char art_filter[512];

static unsigned long art_filter_bit(unsigned long data)
{
	return (unsigned long)((data * 2654435761UL) & 0xFFFFFFFFUL) >> 20;
}

void halo_menus_art_register(void const *texture, char const *png)
{
	unsigned long data = ((const unsigned long *)texture)[1];
	long index;

	for (index = 0; index < art_count; index++)
	{
		if (art[index].data == data)
			break;
	}
	if (index == art_count)
	{
		if (art_count == MAXIMUM_ART)
		{
			platform_log("menus: more than %d bitmaps; %s is not drawn", MAXIMUM_ART, png);
			return;
		}
		art_count++;
	}
	else if (art[index].png && !strcmp(art[index].png, png))
	{
		return;
	}
	else
	{
		free(art[index].png);
		free(art[index].rgba);
		if (art[index].texture)
		{
			xgpu_gl_texture_deleted(art[index].texture);
			glDeleteTextures(1, &art[index].texture);
		}
	}
	memset(&art[index], 0, sizeof(art[index]));
	art[index].data = data;
	art[index].png = strdup(png);
#if defined(HALO_SWITCH) || defined(HALO_ANDROID) || defined(HALO_PS5)
	art_serial++;
#endif
	art_filter[art_filter_bit(data) >> 3] |= (unsigned char)(1 << (art_filter_bit(data) & 7));
}

void halo_menus_art_register_bytes(void const *texture, char const *png_key,
	unsigned char const *png_data, unsigned long png_size)
{
	unsigned long data;
	unsigned char *copy_buf;
	long index;

	if (!texture || !png_key || !png_key[0] || !png_data || !png_size || !path_inside_folder(png_key))
		return;
	copy_buf = malloc(png_size);
	if (!copy_buf)
		return;
	memcpy(copy_buf, png_data, png_size);
	if (file_add(png_key, copy_buf, png_size, 1) < 0)
		return;

	data = ((const unsigned long *)texture)[1];
	for (index = 0; index < art_count; index++)
	{
		if (art[index].data == data)
			break;
	}
	if (index == art_count)
	{
		if (art_count == MAXIMUM_ART)
			return;
		art_count++;
	}
	else
	{
		free(art[index].png);
		free(art[index].rgba);
		if (art[index].texture)
		{
			xgpu_gl_texture_deleted(art[index].texture);
			glDeleteTextures(1, &art[index].texture);
		}
	}
	memset(&art[index], 0, sizeof(art[index]));
	art[index].data = data;
	art[index].png = strdup(png_key);
#if defined(HALO_SWITCH) || defined(HALO_ANDROID) || defined(HALO_PS5)
	art_serial++;
#endif
	art_filter[art_filter_bit(data) >> 3] |= (unsigned char)(1 << (art_filter_bit(data) & 7));
}

void halo_menus_art_register_rgba(void const *texture, const unsigned char *rgba,
	unsigned long width, unsigned long height)
{
	unsigned long data;
	long index;
	size_t bytes;

	if (!texture || !rgba || width == 0 || height == 0)
		return;
	data = ((const unsigned long *)texture)[1];
	for (index = 0; index < art_count; index++)
	{
		if (art[index].data == data)
			break;
	}
	if (index == art_count)
	{
		if (art_count == MAXIMUM_ART)
		{
			platform_log("menus: more than %d bitmaps; rgba art not registered", MAXIMUM_ART);
			return;
		}
		art_count++;
	}
	else
	{
		free(art[index].png);
		free(art[index].rgba);
		if (art[index].texture)
		{
			xgpu_gl_texture_deleted(art[index].texture);
			glDeleteTextures(1, &art[index].texture);
		}
	}
	memset(&art[index], 0, sizeof(art[index]));
	bytes = (size_t)width * (size_t)height * 4;
	art[index].rgba = (unsigned char *)malloc(bytes);
	if (!art[index].rgba)
	{
		art[index].failed = 1;
		return;
	}
	memcpy(art[index].rgba, rgba, bytes);
	art[index].data = data;
	art[index].rgba_w = width;
	art[index].rgba_h = height;
#if defined(HALO_SWITCH) || defined(HALO_ANDROID) || defined(HALO_PS5)
	art_serial++;
#endif
	art_filter[art_filter_bit(data) >> 3] |= (unsigned char)(1 << (art_filter_bit(data) & 7));
}

unsigned long halo_menus_art_forget_generation(void)
{
	return art_forget_generation;
}

void halo_menus_art_unregister(void const *texture)
{
	unsigned long data;
	long index;

	if (!texture)
		return;
	data = ((const unsigned long *)texture)[1];
	for (index = 0; index < art_count; index++)
	{
		if (art[index].data == data)
			break;
	}
	if (index == art_count)
		return;
	free(art[index].png);
	free(art[index].rgba);
	if (art[index].texture)
	{
		xgpu_gl_texture_deleted(art[index].texture);
		glDeleteTextures(1, &art[index].texture);
	}
	art[index] = art[--art_count];
	memset(art_filter, 0, sizeof(art_filter));
	for (index = 0; index < art_count; index++)
		art_filter[art_filter_bit(art[index].data) >> 3] |=
			(unsigned char)(1 << (art_filter_bit(art[index].data) & 7));
#if defined(HALO_SWITCH) || defined(HALO_ANDROID) || defined(HALO_PS5)
	art_serial++;
#endif
}

unsigned char *halo_menus_art_copy_png_bytes(void const *texture,
	unsigned long *out_size, char *out_name, unsigned long out_name_cap)
{
	unsigned long data;
	long index;
	unsigned long sz = 0;
	const unsigned char *bytes;
	unsigned char *out;

	if (out_size) *out_size = 0;
	if (out_name && out_name_cap) out_name[0] = 0;
	if (!texture)
		return NULL;
	data = ((const unsigned long *)texture)[1];
	for (index = 0; index < art_count; index++)
	{
		if (art[index].data == data)
			break;
	}
	if (index == art_count || !art[index].png || strncmp(art[index].png, "launchpad:", 10) == 0)
		return NULL;
	bytes = file_data(art[index].png, &sz);
	if (!bytes || !sz)
		return NULL;
	out = malloc(sz);
	if (!out)
		return NULL;
	memcpy(out, bytes, sz);
	if (out_size)
		*out_size = sz;
	if (out_name && out_name_cap)
	{
		char const *base = strrchr(art[index].png, '/');
		char const *bs = strrchr(art[index].png, '\\');
		if (bs && (!base || bs > base)) base = bs;
		snprintf(out_name, (size_t)out_name_cap, "%s", base ? (base + 1) : art[index].png);
	}
	return out;
}

int halo_menus_art_is_disk_override(char const *png)
{
	long index;
	char full[1200];
	FILE *f;

	if (!png || !png[0] || !path_inside_folder(png))
		return 0;
	index = file_find(png);
	if (index >= 0)
		return files[index].loaded ? 1 : 0;
	{
		char rel_theme[1100];
		char resolved[1200];

		if (ui_theme_asset_map_lookup(UI_THEME_SECTION_BITMAPS, png, rel_theme, sizeof(rel_theme)) &&
			ui_theme_resolve_file(rel_theme, resolved, sizeof(resolved)))
			return 1;
		if (ui_theme_resolve_file(png, resolved, sizeof(resolved)))
			return 1;
		snprintf(rel_theme, sizeof(rel_theme), "menus/%s", png);
		if (ui_theme_resolve_file(rel_theme, resolved, sizeof(resolved)))
			return 1;
		if (strncmp(png, "ui/", 3) == 0)
		{
			snprintf(rel_theme, sizeof(rel_theme), "forge/%s", png + 3);
			if (ui_theme_resolve_file(rel_theme, resolved, sizeof(resolved)))
				return 1;
			if (ui_theme_resolve_file(png, resolved, sizeof(resolved)))
				return 1;
		}
	}
	if (!folder[0])
	{
		config_folder(folder, sizeof(folder));
		snprintf(folder + strlen(folder), sizeof(folder) - strlen(folder), "menus");
	}
	snprintf(full, sizeof(full), "%s/%s", folder, png);
	f = fopen(full, "rb");
	if (f)
	{
		fclose(f);
		return 1;
	}
	return 0;
}

void halo_menus_art_forget(void)
{
	long index;

	for (index = 0; index < art_count; index++)
	{
		free(art[index].png);
		free(art[index].rgba);
		if (art[index].texture)
		{
			xgpu_gl_texture_deleted(art[index].texture);
			glDeleteTextures(1, &art[index].texture);
		}
	}
	art_count = 0;
#if defined(HALO_SWITCH) || defined(HALO_ANDROID) || defined(HALO_PS5)
	art_serial++;
#endif
	memset(art_filter, 0, sizeof(art_filter));
	art_forget_generation++;
}

static int menu_art_is_color_preserved(const char *png)
{
	if (!png)
		return 1;
	if (strncmp(png, "launchpad:", 10) == 0)
		return 1;
	if (strstr(png, "sp_levels") || strstr(png, "mp_map_grafix") ||
		strstr(png, "color_picker") || strstr(png, "red_blue") ||
		strstr(png, "difficulty"))
	{
		return 1;
	}
	return 0;
}

static void menu_art_apply_spv3_theme(unsigned char *pixels, unsigned long width, unsigned long height)
{
	unsigned long count = width * height;
	unsigned long i;

	if (!pixels)
		return;
	for (i = 0; i < count; i++)
	{
		unsigned char *p = pixels + i * 4;
		unsigned int r = p[0], g = p[1], b = p[2], a = p[3];
		float luma;
		float tr, tg, tb;

		if (a == 0)
			continue;
		/* Keep near-white typography/icons crisp; transform Halo blue chrome fills & outlines. */
		if (b <= r + 12 && b <= g + 12 && r > 175 && g > 175 && b > 175)
			continue;
		luma = (0.2126f * (float)r + 0.7152f * (float)g + 0.0722f * (float)b) / 255.0f;
		/* SPV3 smoked frosted slate-glass -> pale silver-ice border -> bright frost-white sheen */
		if (luma < 0.25f)
		{
			float t = luma / 0.25f;
			tr = 24.0f + t * 28.0f;
			tg = 32.0f + t * 34.0f;
			tb = 40.0f + t * 42.0f;
		}
		else if (luma < 0.65f)
		{
			float t = (luma - 0.25f) / 0.40f;
			tr = 52.0f + t * 124.0f;
			tg = 66.0f + t * 142.0f;
			tb = 82.0f + t * 144.0f;
		}
		else
		{
			float t = (luma - 0.65f) / 0.35f;
			tr = 176.0f + t * 72.0f;
			tg = 208.0f + t * 44.0f;
			tb = 226.0f + t * 29.0f;
		}
		p[0] = (unsigned char)(tr > 255.0f ? 255 : (tr < 0.0f ? 0 : tr));
		p[1] = (unsigned char)(tg > 255.0f ? 255 : (tg < 0.0f ? 0 : tg));
		p[2] = (unsigned char)(tb > 255.0f ? 255 : (tb < 0.0f ? 0 : tb));
	}
}

void halo_menus_art_invalidate_themed(void)
{
	long index;

	for (index = 0; index < art_count; index++)
	{
		if (art[index].png && strncmp(art[index].png, "launchpad:", 10) != 0)
		{
			if (art[index].texture)
			{
				xgpu_gl_texture_deleted(art[index].texture);
				glDeleteTextures(1, &art[index].texture);
				art[index].texture = 0;
			}
			art[index].failed = 0;
			art[index].levels = 0;
		}
	}
}

void halo_menus_art_invalidate_launchpad(void)
{
	long index;

	launchpad_art_clear_cached_sources();
	for (index = 0; index < art_count; index++)
	{
		if (art[index].png && strncmp(art[index].png, "launchpad:", 10) == 0)
		{
			if (art[index].texture)
			{
				xgpu_gl_texture_deleted(art[index].texture);
				glDeleteTextures(1, &art[index].texture);
				art[index].texture = 0;
			}
			art[index].failed = 0;
			art[index].levels = 0;
		}
	}
}

unsigned int menu_art_texture(unsigned long data, unsigned long *levels)
{
	unsigned long bit = art_filter_bit(data);
	long index;

	if (!(art_filter[bit >> 3] & 1 << (bit & 7)))
		return 0;
	for (index = 0; index < art_count; index++)
	{
		if (art[index].data == data)
			break;
	}
	/* (no png or rgba: out of memory registering it) */
	if (index == art_count || art[index].failed || (!art[index].texture && !art[index].png && !art[index].rgba))
		return 0;
	if (!art[index].texture)
	{
		if (art[index].rgba)
		{
			if (!xgpu_gl_ready())
				return 0;
			/* hud_hires_rgba_texture frees the pixel buffer internally on success or failure */
			art[index].texture = hud_hires_rgba_texture(art[index].rgba, art[index].rgba_w,
				art[index].rgba_h, &art[index].levels);
			art[index].rgba = NULL;
			if (!art[index].texture)
			{
				art[index].failed = 1;
				return 0;
			}
		}
		else if (strncmp(art[index].png, "launchpad:", 10) == 0)
		{
			art[index].texture = launchpad_art_texture(art[index].png + 10, &art[index].levels);
		}
		else
		{
			unsigned long size = 0;
			const unsigned char *png = file_data(art[index].png, &size);
			int spv3_theme = launchpad_is_spv3_theme_active();

			if (png && spv3_theme && !menu_art_is_color_preserved(art[index].png))
			{
				unsigned long w = 0, h = 0;
				unsigned char *rgba = hud_hires_png_decode(png, size, &w, &h);

				if (rgba)
				{
					menu_art_apply_spv3_theme(rgba, w, h);
					art[index].texture = hud_hires_rgba_texture(rgba, w, h, &art[index].levels);
				}
			}
			if (!art[index].texture)
				art[index].texture = png ? hud_hires_png_texture(png, size, &art[index].levels) : 0;
		}
		if (!art[index].texture)
		{
			platform_log("menus: could not draw %s", art[index].png);
			art[index].failed = 1;
			return 0;
		}
	}
	*levels = art[index].levels;
	return art[index].texture;
}

#if defined(HALO_SWITCH) || defined(HALO_ANDROID) || defined(HALO_PS5)
unsigned long menu_art_serial(void)
{
	return art_serial;
}

const char *menu_art_name(unsigned long data)
{
	long index;

	for (index = 0; index < art_count; index++)
	{
		if (art[index].data == data)
			return art[index].png;
	}
	return NULL;
}

const unsigned char *menu_art_png(const char *name, unsigned long *size)
{
	*size = 0;
	return file_data(name, size);
}
#endif
