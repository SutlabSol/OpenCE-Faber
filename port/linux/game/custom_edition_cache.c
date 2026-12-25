/*
CUSTOM_EDITION_CACHE.C

Halo Custom Edition caches in the native builds' cache file loader
(custom_edition_cache.h). The loader runs only Xbox caches of this build;
without this unit it rejects a Custom Edition cache as "an old version".
OpenSauce caches are refused (cache_file_formats.c), and ".yelo" files are
never looked for.

With the game.custom_edition setting on (the platform then reserves the
Custom Edition tag cache, port/linux/src/xbox_memory.c), a Custom Edition
map is loaded instead: it is read in place rather than copied to the cache
partition, and its tags go to 0x40440000 through cache_file_formats.c, which
also converts what only needs their bytes changed. custom_edition_bitmaps.c
and custom_edition_geometry.c convert the rest with the game's own
functions.
Every read the game makes of the map (structure BSPs, bitmap pixels, sound
samples) is served from the map, bitmaps.map or sounds.map according to
where its offset falls in their combined offset space.
*/

/* ---------- headers */

#include "cseries.h"
#include "errors.h"
#include "tag_files/files.h"
#include "tag_files/tag_files.h"
#include "cache/cache_files.h"
#include "bitmaps/bitmap_group.h"
#include "bitmaps/bitmaps.h"
#include "sound/sound_definitions.h"
#include "scenario/scenario_definitions.h"
#include "cache_file_formats.h"
#include "custom_edition_cache.h"
#include "tag_schema.h"
#include "tag_bundle.h"
#include "map_share.h"
#include "opensauce_hs.h"
#include "mcc_loading.h"
#include "ocem_format.h"
#include "ocem_codecs.h"
#include "ocem_cache.h"
#include "ocem_pbr.h"
#include "ocem_profile.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <xtl.h>

#ifdef HALO_SWITCH
int host_texture_cache_get(uint64_t key, uint32_t buffer, uint32_t size);
void host_texture_cache_put(uint64_t key, uint32_t buffer, uint32_t size);
void memory_watch_prepare_write(void *address, unsigned long size);
#define CUSTOM_EDITION_TEXTURE_KEY(offset) ((1ull << 63) | (uint64_t)(unsigned long)(offset))
#endif
extern unsigned long halo_custom_edition_tag_cache_capacity(void);
extern void platform_translate_data_path(const char *xbox_path, char *host_path, unsigned long host_path_size);
extern int platform_enum_host_files(const char *host_dir,
	void (*callback)(const char *name, void *context), void *context);

/* ---------- constants */

#define MAP_FILE_EXTENSION ".map"
#define OCEM_FILE_EXTENSION ".ocem"
#define OCEMU_FILE_EXTENSION ".ocemu"
#define YELO_FILE_EXTENSION ".yelo"
/* as the cache file loader's own map paths */
#define MAP_PATH_SIZE 256
/* where a cache header keeps the file's length (cache_files.c) */
#define CACHE_FILE_HEADER_FILE_LENGTH_OFFSET 0x08

/* (the validator has room for the tag cache's tags) */
typedef char verify_custom_edition_tag_cache_bytes[
	CUSTOM_EDITION_TAG_CACHE_BYTES <= TAG_VALIDATE_MAXIMUM_TAG_CACHE_SIZE ? 1 : -1];

/* the combined offset space: the map (CUSTOM_EDITION_CACHE_FILE_MAXIMUM_BYTES
at most), the Ogg Vorbis sounds decoded at load (custom_edition_sounds.c)
after the largest map it takes, resource map extent tokens, OTEX, and BSP_META */
#define COMBINED_DECODED_OFFSET 0x40000000UL
#define COMBINED_TOKEN_BASE 0x50000000UL
#define COMBINED_OCEM_TEX_BASE 0x70000000UL
#define COMBINED_OCEM_BSP_BASE 0x78000000UL
#define COMBINED_OFFSET_LIMIT 0x80000000UL

/* The renderer write-protects the memory it has made textures of and learns
of changes to it from the faults writes take (port/linux/src/memory_watch.c);
the kernel fails a read into such memory instead of faulting. Reads for the
game therefore land here first and are copied, as the platform's own file
layer does (port/linux/src/xbox_files.c, read_at). */
#define READ_STAGING_BYTES 0x10000

/* ---------- structures */

struct custom_edition_file
{
	FILE *stream;
	uint8_t *memory_buffer;
	uint32_t memory_size;
	uint8_t *ocem_tag_meta;
	uint32_t ocem_tag_meta_offset;
	uint32_t ocem_tag_meta_size;
	struct cache_file_source source;
};

struct custom_edition_virtual_extent
{
	uint64_t file_offset;
	uint32_t size;
	uint8_t resource_type;
};

struct ocem_texture_binding
{
	uint32_t page_id;
	uint16_t target_width;
	uint16_t target_height;
	uint16_t mipmap_count;
	uint16_t reserved;
	uint32_t pixels_size;
};

struct custom_edition_file_set
{
	struct custom_edition_file map;
	struct custom_edition_file resource_files[NUMBER_OF_RESOURCE_MAP_TYPES];
	struct resource_map resource_map_storage[NUMBER_OF_RESOURCE_MAP_TYPES];
	struct resource_map *resource_maps[NUMBER_OF_RESOURCE_MAP_TYPES];
	struct custom_edition_virtual_extent *extents;
	uint32_t extent_count;
	uint32_t extent_capacity;
	uint32_t extent_virtual_next;
};

struct custom_edition_bundle_state
{
	boolean open;
	boolean uses_heap;
	uint8_t *tag_cache;
	uint32_t loaded_bytes;
	struct custom_edition_load_report report;
	struct custom_edition_file_set files;
	struct custom_edition_sounds_state sounds;
};

struct custom_edition_cache_globals
{
	boolean tags_loaded;
	boolean is_spv3;
	/* a map's tags loaded to be taken out as bundles (custom_edition_cache_bundle_open),
	isolated from an active Custom Edition main-menu ui.map */
	struct custom_edition_bundle_state bundle;
	boolean bundle_sound_decode;
	/* the loaded map's file (custom_edition_cache_loaded_path), while it
	is open */
	char map_path[MAP_PATH_SIZE];
	/* the Halo PC behaviours the loaded map relies on (enum
	custom_edition_behaviour, flags) */
	uint32_t behaviours;
	enum cache_file_format loaded_format;
	/* the tag cache and the bytes of it the loaded tags use */
	uint8_t *tag_cache;
	uint32_t loaded_bytes;
	/* the tag cache the map's structure BSPs load to the top of, and the
	length of its cache data */
	uint32_t tag_cache_bytes;
	uint32_t file_length;
	struct custom_edition_file_set files;
	struct ocem_texture_binding *ocem_tex_bindings;
	uint32_t ocem_tex_count;
	uint32_t ocem_tex_capacity;
	byte read_staging[READ_STAGING_BYTES];
};

/* ---------- globals */

static struct custom_edition_cache_globals custom_edition_cache_globals;

/* ---------- private code */

/* (port_config.c) */
int config_boolean(char const *name);

/* why Custom Edition maps cannot run at all, when a cache's own checks
found nothing wrong: no tag cache to load them into */
static char const *custom_edition_unavailable_reason(
	void)
{
#ifdef HALO_64BIT
	return "Custom Edition maps are not supported on the 64-bit builds yet";
#else
	return config_boolean("game.custom_edition") ?
		"the Custom Edition tag cache could not be reserved at startup (the log's first lines say why)" :
		"Custom Edition maps are turned off (game.custom_edition)";
#endif
}

static int custom_edition_stream_read64(
	FILE *stream,
	uint64_t offset,
	uint32_t size,
	void *buffer)
{
	if (!stream || !buffer)
		return 0;
	if (size == 0)
		return 1;
#ifdef _WIN32
	if (_fseeki64(stream, (__int64)offset, SEEK_SET) != 0)
		return 0;
#else
	if (fseeko(stream, (off_t)offset, SEEK_SET) != 0)
		return 0;
#endif
	return fread(buffer, 1, size, stream) == size;
}

static int custom_edition_memory_read(
	void *context,
	uint64_t offset,
	uint32_t size,
	void *buffer)
{
	struct custom_edition_file const *file = (struct custom_edition_file const *)context;

	if (!file || !file->memory_buffer || offset > file->memory_size || size > file->memory_size - offset)
		return 0;
	memcpy(buffer, file->memory_buffer + (size_t)offset, size);
	return 1;
}

static int custom_edition_file_read(
	void *context,
	uint64_t offset,
	uint32_t size,
	void *buffer)
{
	return custom_edition_stream_read64((FILE *)context, offset, size, buffer);
}

static int custom_edition_ocem_read(
	void *context,
	uint64_t offset,
	uint32_t size,
	void *buffer)
{
	struct custom_edition_file const *file = (struct custom_edition_file const *)context;

	if (!file)
		return 0;
	if (file->ocem_tag_meta && file->ocem_tag_meta_size > 0 &&
		offset >= file->ocem_tag_meta_offset &&
		size <= file->ocem_tag_meta_size &&
		offset - file->ocem_tag_meta_offset <= file->ocem_tag_meta_size - size)
	{
		memcpy(buffer, file->ocem_tag_meta + (size_t)(offset - file->ocem_tag_meta_offset), size);
		return 1;
	}
	if (offset >= (uint64_t)COMBINED_OCEM_BSP_BASE &&
		offset < (uint64_t)COMBINED_OFFSET_LIMIT &&
		ocem_active_bsp_meta_read((uint32_t)offset, size, buffer))
	{
		return 1;
	}
	return custom_edition_stream_read64(file->stream, offset, size, buffer);
}

static boolean custom_edition_file_open_mode(
	struct custom_edition_file *file,
	char const *path,
	boolean decompress_chimera)
{
	uint64_t size = 0;
	uint8_t header[CACHE_FILE_HEADER_BYTES];
	int is_chimera = 0;
	int is_ocem = 0;

	memset(file, 0, sizeof(*file));
	file->stream = fopen(path, "rb");
	if (!file->stream)
	{
		return FALSE;
	}
	{
#ifdef _WIN32
		__int64 end_pos;
		if (_fseeki64(file->stream, 0, SEEK_END) != 0 || (end_pos = _ftelli64(file->stream)) < 0 ||
			_fseeki64(file->stream, 0, SEEK_SET) != 0)
#else
		off_t end_pos;
		if (fseeko(file->stream, 0, SEEK_END) != 0 || (end_pos = ftello(file->stream)) < 0 ||
			fseeko(file->stream, 0, SEEK_SET) != 0)
#endif
		{
			fclose(file->stream);
			file->stream = NULL;
			return FALSE;
		}
		size = (uint64_t)end_pos;
	}
	if (size >= CACHE_FILE_HEADER_BYTES &&
		custom_edition_stream_read64(file->stream, 0ULL, CACHE_FILE_HEADER_BYTES, header))
	{
		is_ocem = ocem_probe_header(header, size, NULL, &is_chimera) > 0;
	}
	if (is_chimera)
	{
		if (decompress_chimera)
		{
			fclose(file->stream);
			file->stream = NULL;
			if (!ocem_chimera_decompress_file(path, &file->memory_buffer, &file->memory_size))
				return FALSE;
			file->source.context = file;
			file->source.read = custom_edition_memory_read;
			file->source.size = file->memory_size;
			return TRUE;
		}
		else
		{
			/* Fast header-only identification for map browser listings */
			uint8_t *hdr_copy = (uint8_t *)malloc(CACHE_FILE_HEADER_BYTES);
			if (!hdr_copy)
			{
				fclose(file->stream);
				file->stream = NULL;
				return FALSE;
			}
			memcpy(hdr_copy, header, CACHE_FILE_HEADER_BYTES);
			hdr_copy[0x04] = 0x61; hdr_copy[0x05] = 0x02; hdr_copy[0x06] = 0x00; hdr_copy[0x07] = 0x00; /* 609 */
			hdr_copy[0x0C] = 0; hdr_copy[0x0D] = 0; hdr_copy[0x0E] = 0; hdr_copy[0x0F] = 0;
			fclose(file->stream);
			file->stream = NULL;
			file->memory_buffer = hdr_copy;
			file->memory_size = CACHE_FILE_HEADER_BYTES;
			file->source.context = file;
			file->source.read = custom_edition_memory_read;
			file->source.size = CACHE_FILE_HEADER_BYTES;
			return TRUE;
		}
	}
	if (is_ocem && decompress_chimera)
	{
		struct ocem_container container;
		uint32_t header_tag_off = ocem_le32(header + 0x10U);
		uint32_t header_file_len = ocem_le32(header + 0x08U);
		uint32_t virtual_size = (uint32_t)(size <= CUSTOM_EDITION_CACHE_FILE_MAXIMUM_BYTES ? size : CUSTOM_EDITION_CACHE_FILE_MAXIMUM_BYTES);

		if (header_file_len > virtual_size && header_file_len <= CUSTOM_EDITION_CACHE_FILE_MAXIMUM_BYTES)
			virtual_size = header_file_len;

		if (ocem_container_open(path, &container))
		{
			struct ocem_chunk_descriptor const *tag_desc = ocem_container_find_chunk(
				&container, OCEM_CHUNK_TAG_META, 0);
			if (tag_desc && (tag_desc->codec != _ocem_codec_raw ||
				(uint64_t)header_tag_off != tag_desc->file_offset ||
				(uint64_t)header_file_len > size))
			{
				uint8_t *tag_buf = NULL;
				uint32_t tag_bytes = 0;

				if (ocem_container_read_chunk(&container, tag_desc, &tag_buf, &tag_bytes))
				{
					file->ocem_tag_meta = tag_buf;
					file->ocem_tag_meta_offset = header_tag_off;
					file->ocem_tag_meta_size = tag_bytes;
					file->source.context = file;
					file->source.read = custom_edition_ocem_read;
					file->source.size = virtual_size;
					ocem_container_close(&container);
					return TRUE;
				}
			}
			ocem_container_close(&container);
		}
		file->source.context = file;
		file->source.read = custom_edition_ocem_read;
		file->source.size = virtual_size;
		return TRUE;
	}
	file->source.context = file->stream;
	file->source.read = custom_edition_file_read;
	file->source.size = size;

	return TRUE;
}

static boolean custom_edition_file_open(
	struct custom_edition_file *file,
	char const *path)
{
	return custom_edition_file_open_mode(file, path, FALSE);
}

static void custom_edition_file_close(
	struct custom_edition_file *file)
{
	if (file->stream)
	{
		fclose(file->stream);
		file->stream = NULL;
	}
	if (file->memory_buffer)
	{
		free(file->memory_buffer);
		file->memory_buffer = NULL;
	}
	file->memory_size = 0;
	if (file->ocem_tag_meta)
	{
		free(file->ocem_tag_meta);
		file->ocem_tag_meta = NULL;
	}
	file->ocem_tag_meta_offset = 0;
	file->ocem_tag_meta_size = 0;

	return;
}

static boolean file_path_exists(
	char const *path)
{
	struct file_reference reference;

	return file_exists(file_reference_create_from_path(&reference, path, FALSE));
}

/* whether a Halo Custom Edition install is set (paths.custom_edition), the
platform's h:\ (port/linux/src/xbox_files.c) */
boolean custom_edition_install_present(
	void)
{
	extern char const *platform_custom_edition_root(void);

	return platform_custom_edition_root()[0] != 0;
}

/* the maps folders looked in, in order: custom_maps, yelo_maps, SPV3, then a Halo CE install's */
static char const *maps_folder(
	short index)
{
	switch (index)
	{
	case 0: return CUSTOM_EDITION_MAP_DIRECTORY;
	case 1: return YELO_MAP_DIRECTORY;
	case 2: return SPV3_MAP_DIRECTORY;
	case 3: return CUSTOM_EDITION_INSTALL_MAP_DIRECTORY;
	default: return CUSTOM_EDITION_MAP_DIRECTORY;
	}
}
#define NUMBER_OF_MAPS_FOLDERS 4

static struct
{
	char const *prefix;
	char const *directory;
} const custom_edition_folder_prefixes[] =
{
	{ CUSTOM_EDITION_LEVEL_NAME_PREFIX, CUSTOM_EDITION_MAP_DIRECTORY },
	{ YELO_LEVEL_NAME_PREFIX, YELO_MAP_DIRECTORY },
	{ SPV3_LEVEL_NAME_PREFIX, SPV3_MAP_DIRECTORY },
};

static char const *custom_edition_level_split(
	char const *level_name,
	char const **out_bare_name)
{
	size_t i;

	if (!level_name)
	{
		if (out_bare_name) *out_bare_name = "";
		return NULL;
	}
	for (i = 0; i < sizeof(custom_edition_folder_prefixes) / sizeof(custom_edition_folder_prefixes[0]); i++)
	{
		char const *prefix = custom_edition_folder_prefixes[i].prefix;
		size_t plen = strlen(prefix);
		if (strlen(level_name) >= plen &&
			_strnicmp(level_name, prefix, plen - 1) == 0 &&
			(level_name[plen - 1] == '\\' || level_name[plen - 1] == '/'))
		{
			if (out_bare_name)
				*out_bare_name = level_name + plen;
			return custom_edition_folder_prefixes[i].directory;
		}
	}
	if (out_bare_name)
		*out_bare_name = tag_name_strip_path(level_name);
	return NULL;
}

static boolean name_has_explicit_map_ext(
	char const *name)
{
	size_t len;

	if (!name)
		return FALSE;
	len = strlen(name);
	if (len > 6 && !_stricmp(name + len - 6, OCEMU_FILE_EXTENSION))
		return TRUE;
	if (len > 5 && (!_stricmp(name + len - 5, OCEM_FILE_EXTENSION) || !_stricmp(name + len - 5, YELO_FILE_EXTENSION)))
		return TRUE;
	if (len > 4 && !_stricmp(name + len - 4, MAP_FILE_EXTENSION))
		return TRUE;
	return FALSE;
}

/* whether <folder><name><extension> (or .ocemu / .ocem / .map / .yelo for maps), made in path, exists */
static boolean maps_folder_has(
	char const *folder,
	char const *name,
	char const *extension,
	char *path)
{
	/* (the install's only when there is one: an Xbox drive of the save
	folder is made when first looked in, port/linux/src/xbox_files.c) */
	if (!strcmp(folder, CUSTOM_EDITION_INSTALL_MAP_DIRECTORY) && !custom_edition_install_present())
	{
		return FALSE;
	}
	if (!strcmp(extension, MAP_FILE_EXTENSION))
	{
		if (name_has_explicit_map_ext(name))
		{
			size_t nlen = strlen(name);

			if (OCEM_BUILD_PROFILE < OCEM_PROFILE_PC_UNLIMITED &&
				nlen > 6 && !_stricmp(name + nlen - 6, OCEMU_FILE_EXTENSION))
			{
				return FALSE;
			}
			if (strlen(folder) + nlen >= MAP_PATH_SIZE)
				return FALSE;
			sprintf(path, "%s%s", folder, name);
			return file_path_exists(path);
		}
		if (OCEM_BUILD_PROFILE >= OCEM_PROFILE_PC_UNLIMITED &&
			strlen(folder) + strlen(name) + strlen(OCEMU_FILE_EXTENSION) < MAP_PATH_SIZE)
		{
			sprintf(path, "%s%s%s", folder, name, OCEMU_FILE_EXTENSION);
			if (file_path_exists(path))
				return TRUE;
		}
		if (strlen(folder) + strlen(name) + strlen(OCEM_FILE_EXTENSION) < MAP_PATH_SIZE)
		{
			sprintf(path, "%s%s%s", folder, name, OCEM_FILE_EXTENSION);
			if (file_path_exists(path))
				return TRUE;
		}
		if (strlen(folder) + strlen(name) + strlen(MAP_FILE_EXTENSION) < MAP_PATH_SIZE)
		{
			sprintf(path, "%s%s%s", folder, name, MAP_FILE_EXTENSION);
			if (file_path_exists(path))
				return TRUE;
		}
		if (strlen(folder) + strlen(name) + strlen(YELO_FILE_EXTENSION) < MAP_PATH_SIZE)
		{
			sprintf(path, "%s%s%s", folder, name, YELO_FILE_EXTENSION);
			return file_path_exists(path);
		}
		return FALSE;
	}
	if (strlen(folder) + strlen(name) + strlen(extension) >= MAP_PATH_SIZE)
	{
		return FALSE;
	}
	sprintf(path, "%s%s%s", folder, name, extension);

	return file_path_exists(path);
}

/* <folder>\<subfolder>\<name><extension>, the first subfolder that has it.
One level only, the same order the menus scan (custom_edition_maps.c). */
static boolean maps_subfolder_has(
	char const *folder,
	char const *name,
	char const *extension,
	char *path)
{
	char pattern[MAP_PATH_SIZE];
	WIN32_FIND_DATAA data;
	HANDLE find;

	if (folder == maps_folder(1) && !custom_edition_install_present())
		return FALSE;
	if (strlen(folder) + 3 >= MAP_PATH_SIZE)
		return FALSE;
	sprintf(pattern, "%s*.*", folder);
	find = FindFirstFileA(pattern, &data);
	if (find == INVALID_HANDLE_VALUE)
		return FALSE;
	do
	{
		char nested[MAP_PATH_SIZE];
		size_t max_ext_len = strlen(extension) > 6 ? strlen(extension) : 6;

		if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			continue;
		if (!strcmp(data.cFileName, ".") || !strcmp(data.cFileName, ".."))
			continue;
		if (strlen(folder) + strlen(data.cFileName) + 1 + strlen(name) + max_ext_len >= MAP_PATH_SIZE)
			continue;
		sprintf(nested, "%s%s\\", folder, data.cFileName);
		if (maps_folder_has(nested, name, extension, path))
		{
			CloseHandle(find);
			return TRUE;
		}
	} while (FindNextFileA(find, &data));
	CloseHandle(find);

	return FALSE;
}

/* The custom_maps folder's one map named <name>_<hash>.(ocemu|ocem|map), for a name
without the hash its file has: its file name (without the extension) in
`hashed` (MAP_PATH_SIZE characters). A download beside another version of
its name is named so (map_share.c), and a build of before named every map so
(map_share_map_found gives the names back); FALSE if there are more. */
static boolean maps_folder_hashed_name(
	char const *name,
	char *hashed)
{
	static char const * const hashed_exts[] = { OCEMU_FILE_EXTENSION, OCEM_FILE_EXTENSION, MAP_FILE_EXTENSION };
	char pattern[MAP_PATH_SIZE];
	WIN32_FIND_DATAA data;
	HANDLE find;
	short count = 0;
	short ei;

	if (map_share_name_hashed(name) ||
		strlen(CUSTOM_EDITION_MAP_DIRECTORY) + strlen(name) + 1 + MAP_SHARE_NAME_DIGITS + 6 >= MAP_PATH_SIZE)
	{
		return FALSE;
	}
	for (ei = 0; ei < (short)(sizeof(hashed_exts) / sizeof(hashed_exts[0])); ei++)
	{
		size_t ext_len = strlen(hashed_exts[ei]);

		if (OCEM_BUILD_PROFILE < OCEM_PROFILE_PC_UNLIMITED && !strcmp(hashed_exts[ei], OCEMU_FILE_EXTENSION))
			continue;
		sprintf(pattern, "%s%s_*%s", CUSTOM_EDITION_MAP_DIRECTORY, name, hashed_exts[ei]);
		find = FindFirstFileA(pattern, &data);
		if (find == INVALID_HANDLE_VALUE)
			continue;
		do
		{
			char found[sizeof(data.cFileName) + 1];
			size_t length;

			memcpy(found, data.cFileName, sizeof(data.cFileName));
			found[sizeof(data.cFileName)] = 0;
			length = strlen(found);
			if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || length <= ext_len)
				continue;
			found[length - ext_len] = 0;
			/* (the name and a hash: not a longer name that starts the same) */
			if (!map_share_name_hashed(found) || (size_t)map_share_name_base_length(found) != strlen(name) ||
				_strnicmp(found, name, strlen(name)))
			{
				continue;
			}
			if (count++)
				break;
			strcpy(hashed, found);
		} while (FindNextFileA(find, &data));
		CloseHandle(find);
		if (count > 1)
			break;
	}

	return count == 1;
}

/* the file a map's script went on to with map_name
(custom_edition_map_beside_loaded): that map's level name finds it before a
map of its name in another folder */
static char custom_edition_script_map_path[MAP_PATH_SIZE];

/* the file the map `map_name` names (a level name or a file name), in a
maps folder or one subfolder of it, whatever version a network game is on
(custom_edition_map_file_named) */
static boolean custom_edition_map_named(
	char const *map_name,
	char *path)
{
	char const *name = NULL;
	char const *preferred_dir = custom_edition_level_split(map_name, &name);
	char hashed[MAP_PATH_SIZE];
	short folder;

	if (custom_edition_script_map_path[0])
	{
		char const *script_name = tag_name_strip_path(custom_edition_script_map_path);
		size_t length = strlen(name);

		if (!_strnicmp(script_name, name, length) &&
			(!csstrcasecmp(script_name + length, OCEMU_FILE_EXTENSION) ||
			 !csstrcasecmp(script_name + length, OCEM_FILE_EXTENSION) ||
			 !csstrcasecmp(script_name + length, MAP_FILE_EXTENSION) ||
			 !csstrcasecmp(script_name + length, YELO_FILE_EXTENSION)) &&
			file_path_exists(custom_edition_script_map_path))
		{
			strcpy(path, custom_edition_script_map_path);
			return TRUE;
		}
	}
	if (preferred_dir)
	{
		if (maps_folder_has(preferred_dir, name, MAP_FILE_EXTENSION, path) ||
			maps_subfolder_has(preferred_dir, name, MAP_FILE_EXTENSION, path))
			return TRUE;
		if (!strcmp(preferred_dir, CUSTOM_EDITION_MAP_DIRECTORY) &&
			(maps_folder_has(CUSTOM_EDITION_INSTALL_MAP_DIRECTORY, name, MAP_FILE_EXTENSION, path) ||
			 maps_subfolder_has(CUSTOM_EDITION_INSTALL_MAP_DIRECTORY, name, MAP_FILE_EXTENSION, path)))
			return TRUE;
	}
	else
	{
		for (folder = 0; folder < NUMBER_OF_MAPS_FOLDERS; folder++)
		{
			if (maps_folder_has(maps_folder(folder), name, MAP_FILE_EXTENSION, path) ||
				maps_subfolder_has(maps_folder(folder), name, MAP_FILE_EXTENSION, path))
			{
				return TRUE;
			}
		}
	}
	if (maps_folder_hashed_name(name, hashed) && maps_folder_has(maps_folder(0), hashed, MAP_FILE_EXTENSION, path))
	{
		return TRUE;
	}
	/* (a level name of a build of before, the map named for its hash: the
	map given its name back, if the hash is still its) */
	if (map_share_name_hashed(name) && strlen(name) < MAP_PATH_SIZE)
	{
		char base[MAP_PATH_SIZE];
		char digits[MAP_SHARE_NAME_DIGITS + 1];
		byte hash[MAP_SHARE_HASH_BYTES];
		short length = map_share_name_base_length(name);

		memcpy(base, name, (size_t)length);
		base[length] = 0;
		if (maps_folder_has(maps_folder(0), base, MAP_FILE_EXTENSION, path) && map_share_map_hash(path, hash))
		{
			map_share_hash_digits(hash, digits);
			if (!strcmp(name + length + 1, digits))
				return TRUE;
		}
	}

	return FALSE;
}

/* the file of a network game's map of its version, as last looked for: the
game asks for the map's file many times a frame, so it is looked for again
a second later, or once the maps have changed (custom_edition_map_paths_forget) */
static struct
{
	char name[MAP_PATH_SIZE];
	unsigned long version;
	boolean found;
	char path[MAP_PATH_SIZE];
	unsigned long looked_at;
} custom_edition_version_lookup;

#define CUSTOM_EDITION_FLG1_CACHE_SIZE 256

static struct
{
	char level_name[MAP_PATH_SIZE];
	boolean is_flg1;
	unsigned long looked_at;
} custom_edition_flg1_cache[CUSTOM_EDITION_FLG1_CACHE_SIZE];

static unsigned int flg1_cache_slot(
	char const *level_name)
{
	unsigned int hash = 2166136261u;
	unsigned char const *p = (unsigned char const *)level_name;

	while (*p)
	{
		unsigned char c = *p++;

		if (c >= 'A' && c <= 'Z')
			c = (unsigned char)(c + ('a' - 'A'));
		hash ^= (unsigned int)c;
		hash *= 16777619u;
	}
	return hash & (CUSTOM_EDITION_FLG1_CACHE_SIZE - 1);
}

void custom_edition_map_paths_forget(
	void)
{
	custom_edition_version_lookup.looked_at = 0;
	csmemset(custom_edition_flg1_cache, 0, sizeof(custom_edition_flg1_cache));
}

/* the file that holds the map `map_name` names (a level name or a file
name): in a network game on that map, the file of its version, and none
if this machine has none (a download's, or another version's, is not
loaded in its place); else custom_edition_map_named's */
static boolean custom_edition_map_path(
	char const *map_name,
	char *path)
{
	unsigned long version;

	if (map_share_game_map_version(map_name, &version) && version)
	{
		unsigned long now = GetTickCount() | 1;

		if (custom_edition_version_lookup.looked_at && now - custom_edition_version_lookup.looked_at < 1000 &&
			custom_edition_version_lookup.version == version && !csstrcasecmp(custom_edition_version_lookup.name, map_name))
		{
			if (custom_edition_version_lookup.found)
				strcpy(path, custom_edition_version_lookup.path);
			return custom_edition_version_lookup.found;
		}
		if (strlen(map_name) >= MAP_PATH_SIZE)
			return FALSE;
		custom_edition_version_lookup.found = custom_edition_map_find_version(map_name, version, path);
		strcpy(custom_edition_version_lookup.name, map_name);
		strcpy(custom_edition_version_lookup.path, custom_edition_version_lookup.found ? path : "");
		custom_edition_version_lookup.version = version;
		custom_edition_version_lookup.looked_at = now;
		return custom_edition_version_lookup.found;
	}

	return custom_edition_map_named(map_name, path);
}

static boolean custom_edition_parent_dir(
	char const *file_path,
	char *out_dir)
{
	char const *b;
	char const *f;
	char const *sep;
	size_t len;

	if (!file_path || !file_path[0])
		return FALSE;
	b = strrchr(file_path, '\\');
	f = strrchr(file_path, '/');
	sep = b && f ? (b > f ? b : f) : (b ? b : f);
	if (!sep)
		return FALSE;
	len = (size_t)(sep - file_path) + 1;
	if (len >= MAP_PATH_SIZE)
		return FALSE;
	memcpy(out_dir, file_path, len);
	out_dir[len] = 0;
	return TRUE;
}

static boolean custom_edition_resource_map_path_for_map_mod(
	char const *map_path,
	char const *mod_name,
	enum resource_map_type type,
	char *path)
{
	char const *name = resource_map_type_describe(type);
	char map_dir[MAP_PATH_SIZE];
	char prefixed[128];
	short folder;

	if (mod_name && mod_name[0])
	{
		snprintf(prefixed, sizeof(prefixed), "%s_%s", mod_name, name);
		if (custom_edition_parent_dir(map_path, map_dir) &&
			maps_folder_has(map_dir, prefixed, MAP_FILE_EXTENSION, path))
			return TRUE;
		if (map_path && _strnicmp(map_path, YELO_MAP_DIRECTORY, strlen(YELO_MAP_DIRECTORY)) == 0 &&
			maps_folder_has(YELO_MAP_DIRECTORY, prefixed, MAP_FILE_EXTENSION, path))
			return TRUE;
	}
	if (custom_edition_parent_dir(map_path, map_dir) &&
		maps_folder_has(map_dir, name, MAP_FILE_EXTENSION, path))
		return TRUE;
	if (map_path && _strnicmp(map_path, YELO_MAP_DIRECTORY, strlen(YELO_MAP_DIRECTORY)) == 0 &&
		maps_folder_has(YELO_MAP_DIRECTORY, name, MAP_FILE_EXTENSION, path))
		return TRUE;
	if (maps_folder_has(CUSTOM_EDITION_MAP_DIRECTORY, name, MAP_FILE_EXTENSION, path))
		return TRUE;
	if (maps_folder_has(CUSTOM_EDITION_INSTALL_MAP_DIRECTORY, name, MAP_FILE_EXTENSION, path))
		return TRUE;
	for (folder = 0; folder < NUMBER_OF_MAPS_FOLDERS; folder++)
	{
		if (maps_folder_has(maps_folder(folder), name, MAP_FILE_EXTENSION, path))
			return TRUE;
	}
	if (custom_edition_parent_dir(map_path, map_dir))
		sprintf(path, "%s%s%s", map_dir, name, MAP_FILE_EXTENSION);
	else
		sprintf(path, "%s%s%s", maps_folder(0), name, MAP_FILE_EXTENSION);

	return FALSE;
}

static boolean custom_edition_resource_map_path_for_map(
	char const *map_path,
	enum resource_map_type type,
	char *path)
{
	return custom_edition_resource_map_path_for_map_mod(map_path, NULL, type, path);
}

/* A cache's resource map of `type`, bitmaps.map and so on, in the first maps
folder that has it; the game's when none does, for the message. */
static boolean custom_edition_resource_map_path(
	enum resource_map_type type,
	char *path)
{
	custom_edition_resource_map_path_for_map(custom_edition_cache_globals.map_path, type, path);
	return TRUE;
}

/* the locale resource map custom_edition_locale_open opened */
static struct
{
	boolean open;
	struct custom_edition_file file;
	struct resource_map map;
} custom_edition_locale;

/* a unicode string list tag: its strings' block (count, address and
definition), each element a tag_data of the string's UTF-16 characters
(size, then the address 12 bytes in) */
#define STRING_LIST_HEADER_BYTES 12
#define STRING_LIST_ELEMENT_BYTES 20
#define STRING_LIST_ELEMENT_ADDRESS_OFFSET 12
#define STRING_LIST_MAXIMUM_COUNT 32767

boolean custom_edition_locale_open(
	void)
{
	char path[MAP_PATH_SIZE];
	short folder;

	custom_edition_locale_close();
	for (folder = 0; folder < NUMBER_OF_MAPS_FOLDERS; folder++)
	{
		if (maps_folder_has(maps_folder(folder), resource_map_type_describe(_resource_map_locale), MAP_FILE_EXTENSION, path))
		{
			break;
		}
	}
	if (folder == NUMBER_OF_MAPS_FOLDERS || !custom_edition_file_open(&custom_edition_locale.file, path))
	{
		return FALSE;
	}
	if (resource_map_open(&custom_edition_locale.file.source, _resource_map_locale, &custom_edition_locale.map) !=
		_cache_file_status_ok)
	{
		error(_error_silent, "custom edition: '%s' is not a locale resource map", path);
		custom_edition_file_close(&custom_edition_locale.file);
		return FALSE;
	}
	custom_edition_locale.open = TRUE;

	return TRUE;
}

void custom_edition_locale_close(
	void)
{
	if (custom_edition_locale.open)
	{
		resource_map_close(&custom_edition_locale.map);
		custom_edition_file_close(&custom_edition_locale.file);
		custom_edition_locale.open = FALSE;
	}

	return;
}

struct custom_edition_string_list *custom_edition_locale_strings(
	char const *name)
{
	struct resource_map const *map = &custom_edition_locale.map;
	struct resource_map_item const *item = NULL;
	struct custom_edition_string_list *list = NULL;
	byte *tag;
	int32_t count, index;
	uint32_t address, text_bytes = 0;
	unsigned short *characters;

	for (index = 0; custom_edition_locale.open && index < map->item_count && !item; index++)
	{
		if (!csstrcasecmp(map->items[index].name, name))
		{
			item = &map->items[index];
		}
	}
	if (!item || item->size < STRING_LIST_HEADER_BYTES || !(tag = malloc(item->size)))
	{
		return NULL;
	}
	if (!custom_edition_locale.file.source.read(custom_edition_locale.file.source.context, item->data_offset, item->size, tag))
	{
		goto done;
	}
	/* (the tag's addresses count from its start; every string lies within
	it, so together they are no longer than it) */
	memcpy(&count, tag, sizeof(count));
	memcpy(&address, tag + sizeof(count), sizeof(address));
	if (count <= 0 || count > STRING_LIST_MAXIMUM_COUNT || address > item->size ||
		(uint32_t)count > (item->size - address) / STRING_LIST_ELEMENT_BYTES)
	{
		goto done;
	}
	for (index = 0; index < count; index++)
	{
		byte const *element = tag + address + (uint32_t)index * STRING_LIST_ELEMENT_BYTES;
		int32_t size;
		uint32_t data;

		memcpy(&size, element, sizeof(size));
		memcpy(&data, element + STRING_LIST_ELEMENT_ADDRESS_OFFSET, sizeof(data));
		if (size < 0 || (size & 1) || data > item->size || (uint32_t)size > item->size - data ||
			(uint32_t)size > item->size - text_bytes)
		{
			goto done;
		}
		text_bytes += (uint32_t)size;
	}
	/* one block: the list, its strings' addresses and lengths, then their
	characters, each terminated */
	list = malloc(sizeof(*list) + (size_t)count * (sizeof(*list->strings) + sizeof(*list->lengths)) +
		(size_t)text_bytes + (size_t)count * sizeof(unsigned short));
	if (!list)
	{
		goto done;
	}
	list->count = count;
	list->strings = (unsigned short const **)(list + 1);
	list->lengths = (long *)(list->strings + count);
	characters = (unsigned short *)(list->lengths + count);
	for (index = 0; index < count; index++)
	{
		byte const *element = tag + address + (uint32_t)index * STRING_LIST_ELEMENT_BYTES;
		int32_t size;
		uint32_t data;
		long length;

		memcpy(&size, element, sizeof(size));
		memcpy(&data, element + STRING_LIST_ELEMENT_ADDRESS_OFFSET, sizeof(data));
		memcpy(characters, tag + data, (size_t)size);
		length = size / 2;
		if (!length || characters[length - 1])
		{
			characters[length++] = 0;
		}
		list->strings[index] = characters;
		list->lengths[index] = length;
		characters += length;
	}

done:
	free(tag);

	return list;
}

static void custom_edition_file_set_close(
	struct custom_edition_file_set *files)
{
	short type;

	for (type = _resource_map_bitmaps; type < NUMBER_OF_RESOURCE_MAP_TYPES; type++)
	{
		if (files->resource_maps[type])
		{
			resource_map_close(files->resource_maps[type]);
			files->resource_maps[type] = NULL;
		}
		custom_edition_file_close(&files->resource_files[type]);
	}
	custom_edition_file_close(&files->map);
	if (files->extents)
		free(files->extents);
	files->extents = NULL;
	files->extent_count = 0;
	files->extent_capacity = 0;
	files->extent_virtual_next = COMBINED_TOKEN_BASE;
}

static void custom_edition_cache_files_close(
	void)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;

	custom_edition_file_set_close(&globals->files);
	globals->map_path[0] = 0;

	return;
}

/* Opens the resource maps (bitmaps.map, sounds.map, loc.map) beside `map_path`
or from the maps folders, those there are; resource payloads are addressed by
virtual extent tokens (COMBINED_TOKEN_BASE..COMBINED_OFFSET_LIMIT). */
static boolean custom_edition_file_set_resource_maps_open(
	struct custom_edition_file_set *files,
	char const *map_path,
	char const *mod_name)
{
	short type;

	for (type = _resource_map_bitmaps; type < NUMBER_OF_RESOURCE_MAP_TYPES; type++)
	{
		char resource_path[MAP_PATH_SIZE];
		enum cache_file_status status;

		if (!custom_edition_resource_map_path_for_map_mod(map_path, mod_name, (enum resource_map_type)type, resource_path) ||
			!custom_edition_file_open(&files->resource_files[type], resource_path))
		{
			error(_error_silent, "custom edition: no resource map '%s'", resource_path);
			continue;
		}
		status = resource_map_open(
			&files->resource_files[type].source,
			(enum resource_map_type)type,
			&files->resource_map_storage[type]);
		if (status != _cache_file_status_ok)
		{
			error(_error_silent, "custom edition: resource map '%s': %s", resource_path, cache_file_status_describe(status));
			continue;
		}
		files->resource_maps[type] = &files->resource_map_storage[type];
	}

	return TRUE;
}

static boolean custom_edition_cache_resource_maps_open(
	void)
{
	return custom_edition_file_set_resource_maps_open(
		&custom_edition_cache_globals.files,
		custom_edition_cache_globals.map_path,
		NULL);
}

/* Converts the loaded map's models for this build from its model data,
which is read for the purpose and let go. */
static boolean custom_edition_cache_models_convert(
	uint8_t *tag_cache,
	struct custom_edition_load_report const *report)
{
	struct custom_edition_file const *map = &custom_edition_cache_globals.files.map;
	byte *model_data = malloc(report->model_data_bytes + 1);
	boolean success = FALSE;

	if (!model_data)
	{
		error(_error_silent, "custom edition: out of memory for 0x%lX bytes of model data", (unsigned long)report->model_data_bytes);
	}
	else if (!map->source.read(map->source.context, report->model_data_offset, report->model_data_bytes, model_data))
	{
		error(_error_silent, "custom edition: cannot read the model data");
	}
	else
	{
		success = custom_edition_models_convert(
			tag_cache,
			report->tag_data_bytes + report->resource_tag_bytes,
			report,
			model_data);
	}
	/* (the game's free, debug_free, does not take NULL) */
	if (model_data)
		free(model_data);

	return success;
}

/* the Halo PC behaviours this build follows (cache_file_formats.c and
hud_draw.c) */
#define FOLLOWED_BEHAVIOURS ( \
	1U << _custom_edition_behaviour_gearbox_multitexture_blend_modes | \
	1U << _custom_edition_behaviour_invert_detail_after_reflection | \
	1U << _custom_edition_behaviour_hud_number_scale | \
	1U << _custom_edition_behaviour_disable_bitmap_hud_scale_flags | \
	1U << _custom_edition_behaviour_block_multitexture_overlays)

/* logs each Halo PC behaviour the map relies on, and whether this build
follows it */
static void custom_edition_behaviours_log(
	uint32_t behaviours)
{
	short behaviour;

	for (behaviour = 0; behaviour < NUMBER_OF_CUSTOM_EDITION_BEHAVIOURS; behaviour++)
	{
		if (!((behaviours >> behaviour) & 1))
			continue;
		if (behaviour == _custom_edition_behaviour_gearbox_meters ||
			behaviour == _custom_edition_behaviour_old_widescreen_fix)
		{
			error(_error_silent,
				"custom edition: relies on Halo PC's %s (Chimera's map list), partially supported (HUD tint/warning placement)",
				custom_edition_behaviour_name(behaviour));
			continue;
		}
		error(
			_error_silent,
			(FOLLOWED_BEHAVIOURS >> behaviour) & 1 ?
				"custom edition: relies on Halo PC's %s (Chimera's map list), which this build follows" :
				"custom edition: relies on Halo PC's %s (Chimera's map list), which this build does not do yet",
			custom_edition_behaviour_name(behaviour));
	}

	return;
}

static int custom_edition_extent_allocate(
	void *context,
	enum resource_map_type type,
	int is_fallback,
	uint64_t file_offset,
	uint32_t size,
	uint32_t *out_virtual_offset)
{
	struct custom_edition_file_set *files = (struct custom_edition_file_set *)context;
	uint32_t idx;

	(void)is_fallback;
	if (!files || !out_virtual_offset || type <= _resource_map_none || type >= NUMBER_OF_RESOURCE_MAP_TYPES)
		return 0;
	if (files->extent_count >= (COMBINED_OCEM_TEX_BASE - COMBINED_TOKEN_BASE))
		return 0;

	if (files->extent_count == files->extent_capacity)
	{
		uint32_t new_cap = files->extent_capacity ? files->extent_capacity * 2U : 2048U;
		struct custom_edition_virtual_extent *grown = (struct custom_edition_virtual_extent *)realloc(
			files->extents, (size_t)new_cap * sizeof(*grown));
		if (!grown)
			return 0;
		files->extents = grown;
		files->extent_capacity = new_cap;
	}
	idx = files->extent_count++;
	files->extents[idx].file_offset = file_offset;
	files->extents[idx].size = size;
	files->extents[idx].resource_type = (uint8_t)type;
	*out_virtual_offset = COMBINED_TOKEN_BASE + idx;
	return 1;
}

struct custom_edition_room_context
{
	uint8_t *tag_cache;
	struct custom_edition_load_report *report;
};

static void *custom_edition_tag_validate_room(
	unsigned long size,
	void *context)
{
	struct custom_edition_room_context *ctx = (struct custom_edition_room_context *)context;
	uint32_t used;
	uint32_t aligned;
	uint32_t limit;

	if (!ctx || !ctx->tag_cache || !ctx->report || size == 0)
		return NULL;
	used = ctx->report->tag_data_bytes + ctx->report->resource_tag_bytes;
	aligned = (used + 3U) & ~3U;
	limit = ctx->report->lowest_structure_bsp_address > CUSTOM_EDITION_TAG_CACHE_ADDRESS ?
		(ctx->report->lowest_structure_bsp_address - CUSTOM_EDITION_TAG_CACHE_ADDRESS) :
		ctx->report->tag_cache_bytes;
	if (limit > ctx->report->tag_cache_bytes)
		limit = ctx->report->tag_cache_bytes;
	if (aligned < used || aligned > limit || size > (unsigned long)(limit - aligned))
		return NULL;

	ctx->report->resource_tag_bytes = aligned + (uint32_t)size - ctx->report->tag_data_bytes;
	return ctx->tag_cache + aligned;
}

/* The tags custom_edition_cache_load loaded and custom_edition_cache_convert
converted, checked as an Xbox map's are before the game reads them
(port/linux/game/tag_validate.c): their pixels and samples in the files of
the combined offset space, and the sounds decoded at load. */
static boolean custom_edition_file_set_tags_validate(
	struct custom_edition_file_set const *files,
	uint8_t *tag_cache,
	struct custom_edition_load_report *report,
	boolean isolated)
{
	struct tag_validate_file_range ranges[MAXIMUM_TAG_VALIDATE_FILE_RANGES];
	struct custom_edition_room_context room_ctx;
	short range_count = 0;
	long corrections = 0;
	boolean ok;

	ranges[range_count].offset = 0;
	ranges[range_count++].size = report->identity.file_length;
	ranges[range_count].offset = COMBINED_DECODED_OFFSET;
	ranges[range_count++].size = custom_edition_sounds_decoded_bytes();
	if (files->extent_count > 0)
	{
		ranges[range_count].offset = COMBINED_TOKEN_BASE;
		ranges[range_count++].size = COMBINED_OCEM_TEX_BASE - COMBINED_TOKEN_BASE;
	}
	if (!isolated && custom_edition_cache_globals.ocem_tex_count > 0)
	{
		ranges[range_count].offset = COMBINED_OCEM_TEX_BASE;
		ranges[range_count++].size = COMBINED_OCEM_BSP_BASE - COMBINED_OCEM_TEX_BASE;
	}
	if (isolated)
	{
		ok = tag_validate_custom_edition_bundle_tags(
			tag_cache,
			(long)(report->tag_data_bytes + report->resource_tag_bytes),
			report->tag_cache_bytes,
			ranges,
			range_count,
			report->identity.name,
			&corrections);
	}
	else
	{
		room_ctx.tag_cache = tag_cache;
		room_ctx.report = report;
		tag_validate_set_room_proc(custom_edition_tag_validate_room, &room_ctx);
		ok = tag_validate_custom_edition_tags(
			tag_cache,
			(long)(report->tag_data_bytes + report->resource_tag_bytes),
			report->tag_cache_bytes,
			ranges,
			range_count,
			report->identity.name);
		tag_validate_set_room_proc(NULL, NULL);
	}
	if (!ok)
	{
		return FALSE;
	}
	if (!isolated)
		corrections = tag_validate_corrections();
	if (corrections)
	{
		error(_error_silent, "custom edition: the map's tags needed %ld corrections (above)",
			corrections);
	}

	return TRUE;
}

static boolean custom_edition_cache_tags_validate(
	uint8_t *tag_cache,
	struct custom_edition_load_report *report)
{
	return custom_edition_file_set_tags_validate(&custom_edition_cache_globals.files, tag_cache, report, FALSE);
}

static uint32_t ocem_floor_log2_u32(uint32_t v)
{
	uint32_t r = 0;

	while (v > 1U)
	{
		v >>= 1;
		r++;
	}
	return r;
}

static int ocem_is_power_of_two_u32(uint32_t v)
{
	return v > 0U && (v & (v - 1U)) == 0U;
}

static uint32_t ocem_bgra_mip_chain_bytes(uint32_t w, uint32_t h, uint16_t mipmap_count)
{
	uint64_t total = 0;
	uint16_t m;

	for (m = 0; m <= mipmap_count; m++)
	{
		uint32_t mw = w >> m;
		uint32_t mh = h >> m;
		if (mw == 0U) mw = 1U;
		if (mh == 0U) mh = 1U;
		total += (uint64_t)mw * (uint64_t)mh * 4ULL;
	}
	return total <= 0x7FFFFFFFULL ? (uint32_t)total : 0U;
}

static int custom_edition_ocem_alloc_texture_binding(
	struct custom_edition_cache_globals *globals,
	uint32_t page_id,
	uint16_t target_width,
	uint16_t target_height,
	uint16_t mipmap_count,
	uint32_t pixels_size,
	uint32_t *out_virtual_offset)
{
	uint32_t idx;

	if (!globals || !out_virtual_offset)
		return 0;
	if (globals->ocem_tex_count >= (COMBINED_OCEM_BSP_BASE - COMBINED_OCEM_TEX_BASE))
		return 0;
	if (globals->ocem_tex_count == globals->ocem_tex_capacity)
	{
		uint32_t new_cap = globals->ocem_tex_capacity ? globals->ocem_tex_capacity * 2U : 256U;
		struct ocem_texture_binding *grown = (struct ocem_texture_binding *)realloc(
			globals->ocem_tex_bindings, (size_t)new_cap * sizeof(*grown));
		if (!grown)
			return 0;
		globals->ocem_tex_bindings = grown;
		globals->ocem_tex_capacity = new_cap;
	}
	idx = globals->ocem_tex_count++;
	globals->ocem_tex_bindings[idx].page_id = page_id;
	globals->ocem_tex_bindings[idx].target_width = target_width;
	globals->ocem_tex_bindings[idx].target_height = target_height;
	globals->ocem_tex_bindings[idx].mipmap_count = mipmap_count;
	globals->ocem_tex_bindings[idx].reserved = 0;
	globals->ocem_tex_bindings[idx].pixels_size = pixels_size;
	*out_virtual_offset = COMBINED_OCEM_TEX_BASE + idx;
	return 1;
}

static int custom_edition_ocem_verify_dedup_hash(
	struct custom_edition_file const *res_file,
	struct ocem_stock_dedup_entry const *entry)
{
	int has_hash = 0;
	uint32_t i;
	uint8_t *buf;
	uint8_t digest[32];

	for (i = 0; i < 24U; i++)
	{
		if (entry->blake2b_24[i] != 0U)
		{
			has_hash = 1;
			break;
		}
	}
	if (!has_hash)
		return 1;
	if (entry->stock_size == 0U || entry->stock_size > 0x10000000U)
		return 0;
	buf = (uint8_t *)malloc((size_t)entry->stock_size);
	if (!buf)
		return 0;
	if (!res_file->source.read(res_file->source.context, (uint64_t)entry->stock_offset, entry->stock_size, buf))
	{
		free(buf);
		return 0;
	}
	ocem_blake2b_256(buf, (size_t)entry->stock_size, digest);
	free(buf);
	return memcmp(digest, entry->blake2b_24, 24) == 0 ? 1 : 0;
}

static boolean custom_edition_ocem_prepare_resources(
	uint8_t *tag_cache,
	uint32_t loaded_bytes)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;
	struct bitmap_group *group;
	struct sound_definition *sound;
	int32_t tag_index;
	int max_tex;
	uint32_t otex_count = 0;
	uint32_t dedup_bmp_count = 0;
	uint32_t dedup_snd_count = 0;

	if (!ocem_active_is_open())
		return TRUE;

	max_tex = ocem_config_max_texture_size();
	globals->ocem_tex_count = 0;

	tag_index = NONE;
	while ((group = (struct bitmap_group *)custom_edition_cache_tag_next(
		tag_cache, loaded_bytes, BITMAP_GROUP_TAG, sizeof(*group), &tag_index)) != NULL)
	{
		long bitmap_index;

		for (bitmap_index = 0; bitmap_index < group->bitmaps.count; bitmap_index++)
		{
			struct bitmap_data *bitmap = (struct bitmap_data *)custom_edition_cache_block_element(
				tag_cache, loaded_bytes, &group->bitmaps, bitmap_index, sizeof(*bitmap));

			if (!bitmap)
				continue;

			if ((bitmap->flags & (1U << OCEM_BITMAP_FLAG_TEXTURE_PAGE_BIT)) != 0U)
			{
				uint32_t page_id = (uint32_t)bitmap->pixels_offset;
				uint32_t w;
				uint32_t h;
				uint32_t max_dim;
				uint16_t mips;
				uint32_t px_bytes;
				uint32_t virt_off = 0;

				if (!ocem_active_has_texture_page(page_id))
				{
					error(_error_silent, "ocem: missing texture page %lu for '%s'[%ld]",
						(unsigned long)page_id,
						custom_edition_cache_tag_name(tag_cache, loaded_bytes, tag_index),
						bitmap_index);
					return FALSE;
				}
				if (bitmap->width <= 0 || bitmap->height <= 0)
				{
					error(_error_silent, "ocem: invalid OTEX dimensions %dx%d for '%s'[%ld]",
						bitmap->width, bitmap->height,
						custom_edition_cache_tag_name(tag_cache, loaded_bytes, tag_index),
						bitmap_index);
					return FALSE;
				}

				w = (uint32_t)bitmap->width;
				h = (uint32_t)bitmap->height;
				mips = (uint16_t)(bitmap->mipmap_count > 0 ? bitmap->mipmap_count : 0);
				if (max_tex > 0)
				{
					while ((w > (uint32_t)max_tex || h > (uint32_t)max_tex) && w >= 8U && h >= 8U)
					{
						w >>= 1;
						h >>= 1;
						if (mips > 0U)
							mips--;
					}
				}
				max_dim = w > h ? w : h;
				if (!ocem_is_power_of_two_u32(w) || !ocem_is_power_of_two_u32(h))
				{
					mips = 0U;
				}
				else
				{
					uint16_t max_mips = (uint16_t)ocem_floor_log2_u32(max_dim);
					if (mips > max_mips)
						mips = max_mips;
				}

				px_bytes = ocem_bgra_mip_chain_bytes(w, h, mips);
				if (px_bytes == 0U ||
					!custom_edition_ocem_alloc_texture_binding(
						globals, page_id, (uint16_t)w, (uint16_t)h, mips, px_bytes, &virt_off))
				{
					error(_error_silent, "ocem: failed to bind OTEX page %lu for '%s'",
						(unsigned long)page_id,
						custom_edition_cache_tag_name(tag_cache, loaded_bytes, tag_index));
					return FALSE;
				}

				if (bitmap->signature == 0UL)
					bitmap->signature = BITMAP_GROUP_TAG;
				bitmap->width = (short)w;
				bitmap->height = (short)h;
				bitmap->depth = 1;
				bitmap->type = 0; /* _bitmap_type_2d */
				bitmap->format = 11; /* _bitmap_format_a8r8g8b8 */
				bitmap->mipmap_count = (short)mips;
				bitmap->flags &= (unsigned short)~((1U << 1) | (1U << 2) | (1U << 3) |
					(1U << 8) | (1U << OCEM_BITMAP_FLAG_TEXTURE_PAGE_BIT) |
					(1U << OCEM_BITMAP_FLAG_STOCK_DEDUP_BIT) | (1U << 15));
				if (ocem_is_power_of_two_u32(w) && ocem_is_power_of_two_u32(h))
				{
					bitmap->flags |= (1U << 0);
					bitmap->flags &= (unsigned short)~(1U << 4);
				}
				else
				{
					bitmap->flags |= (1U << 4);
					bitmap->flags &= (unsigned short)~(1U << 0);
				}
				bitmap->pixels_offset = (long)virt_off;
				bitmap->pixels_size = (long)px_bytes;
				otex_count++;
			}
			else if ((bitmap->flags & (1U << OCEM_BITMAP_FLAG_STOCK_DEDUP_BIT)) != 0U)
			{
				struct ocem_stock_dedup_entry dedup;
				struct custom_edition_file const *res_file = NULL;

				if (!ocem_active_lookup_dedup_sub(
						(uint32_t)tag_index, (uint16_t)_resource_map_bitmaps, (uint16_t)bitmap_index, &dedup))
				{
					error(_error_silent, "ocem: missing stock_dedup bitmap record for '%s'[%ld] (tag %ld)",
						custom_edition_cache_tag_name(tag_cache, loaded_bytes, tag_index),
						bitmap_index, (long)tag_index);
					return FALSE;
				}
				if (globals->files.resource_files[_resource_map_bitmaps].stream)
				{
					res_file = &globals->files.resource_files[_resource_map_bitmaps];
				}
				if (!res_file ||
					(uint64_t)dedup.stock_offset > res_file->source.size ||
					(uint64_t)dedup.stock_size > res_file->source.size - (uint64_t)dedup.stock_offset ||
					bitmap->pixels_size < 0 ||
					(bitmap->pixels_size > 0 && dedup.stock_size < (uint32_t)bitmap->pixels_size) ||
					!custom_edition_ocem_verify_dedup_hash(res_file, &dedup))
				{
					error(_error_silent, "ocem: stock_dedup bitmap verification failed for '%s'[%ld]",
						custom_edition_cache_tag_name(tag_cache, loaded_bytes, tag_index),
						bitmap_index);
					return FALSE;
				}
				bitmap->pixels_offset = (long)dedup.stock_offset;
				bitmap->pixels_size = (long)dedup.stock_size;
				bitmap->flags &= (unsigned short)~((1U << OCEM_BITMAP_FLAG_STOCK_DEDUP_BIT) | (1U << 15));
				bitmap->flags |= (1U << 8); /* BITMAP_DATA_IN_RESOURCE_MAP_BIT */
				dedup_bmp_count++;
			}
		}
	}

	tag_index = NONE;
	while ((sound = (struct sound_definition *)custom_edition_cache_tag_next(
		tag_cache, loaded_bytes, SOUND_DEFINITION_TAG, sizeof(*sound), &tag_index)) != NULL)
	{
		long range_index;
		uint16_t flat_perm_index = 0;

		for (range_index = 0; range_index < sound->pitch_ranges.count; range_index++)
		{
			struct sound_pitch_range *range = (struct sound_pitch_range *)custom_edition_cache_block_element(
				tag_cache, loaded_bytes, &sound->pitch_ranges, range_index, sizeof(*range));
			long perm_index;

			if (!range)
				continue;
			for (perm_index = 0; perm_index < range->permutations.count; perm_index++)
			{
				struct sound_permutation *perm = (struct sound_permutation *)custom_edition_cache_block_element(
					tag_cache, loaded_bytes, &range->permutations, perm_index, sizeof(*perm));

				if (perm && (perm->samples.pad & (1UL << OCEM_SOUND_FLAG_STOCK_DEDUP_BIT)) != 0UL)
				{
					struct ocem_stock_dedup_entry dedup;
					struct custom_edition_file const *res_file = NULL;

					if (!ocem_active_lookup_dedup_sub(
							(uint32_t)tag_index, (uint16_t)_resource_map_sounds, flat_perm_index, &dedup))
					{
						error(_error_silent, "ocem: missing stock_dedup sound record for '%s'[%u] (tag %ld)",
							custom_edition_cache_tag_name(tag_cache, loaded_bytes, tag_index),
							(unsigned)flat_perm_index, (long)tag_index);
						return FALSE;
					}
					if (globals->files.resource_files[_resource_map_sounds].stream)
					{
						res_file = &globals->files.resource_files[_resource_map_sounds];
					}
					if (!res_file ||
						(uint64_t)dedup.stock_offset > res_file->source.size ||
						(uint64_t)dedup.stock_size > res_file->source.size - (uint64_t)dedup.stock_offset ||
						!custom_edition_ocem_verify_dedup_hash(res_file, &dedup))
					{
						error(_error_silent, "ocem: stock_dedup sound verification failed for '%s'[%u]",
							custom_edition_cache_tag_name(tag_cache, loaded_bytes, tag_index),
							(unsigned)flat_perm_index);
						return FALSE;
					}
					perm->samples.file_offset = (long)dedup.stock_offset;
					perm->samples.size = (long)dedup.stock_size;
					perm->samples.pad &= ~((1UL << OCEM_SOUND_FLAG_STOCK_DEDUP_BIT) | (1UL << 31));
					perm->samples.pad |= (1UL << 0); /* SOUND_SAMPLES_IN_RESOURCE_MAP_BIT */
					dedup_snd_count++;
				}
				flat_perm_index++;
			}
		}
	}

	if (otex_count || dedup_bmp_count || dedup_snd_count)
	{
		error(_error_silent, "ocem: prepared %lu OTEX texture pages and %lu/%lu stock_dedup bitmaps/sounds",
			(unsigned long)otex_count,
			(unsigned long)dedup_bmp_count,
			(unsigned long)dedup_snd_count);
	}
	return TRUE;
}

static void custom_edition_ocem_bind_pbr_shaders(
	uint8_t *tag_cache,
	uint32_t loaded_bytes)
{
	struct ocem_tag_ext_table const *tbl;
	void const **shader_ptrs;
	struct ocem_ext_shader_pbr *pbrs;
	uint32_t pbr_count = 0U;
	uint32_t i;

	ocem_pbr_dispose();
	if (!ocem_active_is_open())
	{
		return;
	}
	tbl = ocem_active_tag_ext_table();
	if (!tbl || tbl->record_count == 0U)
	{
		return;
	}

	shader_ptrs = (void const **)calloc((size_t)tbl->record_count, sizeof(void const *));
	pbrs = (struct ocem_ext_shader_pbr *)calloc((size_t)tbl->record_count, sizeof(*pbrs));
	if (!shader_ptrs || !pbrs)
	{
		free(shader_ptrs);
		free(pbrs);
		return;
	}

	for (i = 0U; i < tbl->record_count; i++)
	{
		struct ocem_tag_ext_record_view const *rec = &tbl->records[i];
		void *shader_ptr;
		if (rec->ext_type != OCEM_EXT_TYPE_SHADER_PBR)
		{
			continue;
		}
		if (!ocem_tag_ext_read_shader_pbr(tbl, rec, &pbrs[pbr_count]))
		{
			continue;
		}
		shader_ptr = custom_edition_cache_shader_at_index(tag_cache, loaded_bytes, rec->tag_index);
		if (!shader_ptr)
		{
			continue;
		}
		shader_ptrs[pbr_count] = shader_ptr;
		pbr_count++;
	}

	if (pbr_count > 0U)
	{
		ocem_pbr_bind_table(shader_ptrs, pbrs, pbr_count);
		error(_error_silent, "ocem: bound %lu SHADER_PBR extensions", (unsigned long)pbr_count);
	}
	free(shader_ptrs);
	free(pbrs);
}

/* Makes the tags custom_edition_cache_load loaded into `tag_cache` this
build's: their resource offsets mapped, their bytes converted, then
checked as an Xbox map's tags are; then their bitmaps checked, their
scripts given this build's functions and their models converted, all from
tags the checks passed. */
static boolean custom_edition_cache_tags_convert(
	uint8_t *tag_cache,
	struct custom_edition_load_report *report)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;
	uint32_t loaded_bytes = report->tag_data_bytes + report->resource_tag_bytes;
	struct custom_edition_conversion_report conversion;
	enum cache_file_status status;
	long regrouped;

	/* (first: what follows selects tags by group, and a protected map's tag
	table has them scrambled; the references to them keep the real ones) */
	regrouped = tag_validate_custom_edition_infer_groups(
		tag_cache,
		(long)loaded_bytes,
		report->tag_cache_bytes,
		report->identity.name);
	if (regrouped)
	{
		error(
			_error_silent,
			"custom edition: %ld tags had their group (scrambled by map protection) taken from the references to them",
			regrouped);
	}

	if (!custom_edition_ocem_prepare_resources(tag_cache, loaded_bytes))
	{
		return FALSE;
	}
	globals->files.extent_count = 0;
	globals->files.extent_virtual_next = COMBINED_TOKEN_BASE;
	mcc_loading_update(MCC_LOADING_TAGS, 1, 2);
	if (!custom_edition_cache_remap_resource_offsets_ex(
		tag_cache,
		loaded_bytes,
		custom_edition_extent_allocate,
		&globals->files))
	{
		error(_error_silent, "custom edition: resource token table exhausted");
		return FALSE;
	}
	/* (before the conversion, which silences sounds this build cannot play) */
	mcc_loading_stage(MCC_LOADING_AUDIO);
	custom_edition_sounds_decode(tag_cache, loaded_bytes, (long)COMBINED_DECODED_OFFSET,
		COMBINED_TOKEN_BASE - COMBINED_DECODED_OFFSET);
	mcc_loading_stage(MCC_LOADING_BITMAPS);
	status = custom_edition_cache_convert(tag_cache, loaded_bytes, report->identity.name, &conversion);
	if (status != _cache_file_status_ok)
	{
		error(
			_error_silent,
			"custom edition: cannot convert '%s': %s",
			custom_edition_cache_tag_name(tag_cache, loaded_bytes, conversion.problem_tag_index),
			cache_file_status_describe(status));
		return FALSE;
	}
	error(
		_error_silent,
		"custom edition: %ld shaders renumbered, %ld transparent chicago extended shaders made transparent chicago shaders, %ld bitmaps prepared",
		(long)conversion.shaders_retyped,
		(long)conversion.chicago_extended_shaders,
		(long)conversion.bitmaps_prepared);
	custom_edition_cache_globals.behaviours = conversion.behaviours;
	custom_edition_behaviours_log(conversion.behaviours);
	if (conversion.shaders_mistyped)
	{
		error(_error_silent, "custom edition: %ld shaders whose type was not their group's were given their group's",
			(long)conversion.shaders_mistyped);
	}
	if (conversion.bitmaps_made_linear)
	{
		error(_error_silent, "custom edition: %ld bitmaps of sides only Halo PC draws are drawn linear (their first level)",
			(long)conversion.bitmaps_made_linear);
	}
	if (conversion.node_links_cut)
	{
		error(_error_silent, "custom edition: %ld model and animation node links that looped or pointed past the nodes were cut",
			(long)conversion.node_links_cut);
	}
	if (conversion.animation_overlays_disabled)
	{
		error(
			_error_silent,
			"custom edition: %ld animation overlays named animations their graphs do not have and were disabled",
			(long)conversion.animation_overlays_disabled);
	}
	if (conversion.sounds_undecodable)
	{
		error(
			_error_silent,
			"custom edition: %ld sounds use a compression this build cannot decode (Custom Edition's Ogg Vorbis) and will not play",
			(long)conversion.sounds_undecodable);
	}
	if (conversion.hud_placements_rescaled)
	{
		error(
			_error_silent,
			"custom edition: %ld HUD elements drawn from Halo PC's double resolution bitmaps were given half their scale",
			(long)conversion.hud_placements_rescaled);
	}
	if (conversion.effects_made_deterministic)
	{
		error(_error_silent, "custom edition: %ld effects Halo PC marks deterministic were marked so for this build",
			(long)conversion.effects_made_deterministic);
	}
	if (conversion.score_hint_converted)
	{
		error(_error_silent, "custom edition: the multiplayer score hint names the BACK button where Halo PC names a key");
	}

	mcc_loading_stage(MCC_LOADING_VALIDATION);
	if (!custom_edition_cache_tags_validate(tag_cache, report))
		return FALSE;
	loaded_bytes = report->tag_data_bytes + report->resource_tag_bytes;
	if (!(custom_edition_bitmaps_verify(tag_cache, loaded_bytes) &&
		custom_edition_reordered_bitmaps_find(tag_cache, loaded_bytes, custom_edition_cache_globals.behaviours) &&
		custom_edition_scripts_convert(tag_cache, loaded_bytes) &&
		custom_edition_cache_models_convert(tag_cache, report)))
	{
		return FALSE;
	}
	custom_edition_ocem_bind_pbr_shaders(tag_cache, loaded_bytes);
	return TRUE;
}

/* Whether Custom Edition maps may run (game.custom_edition) and the map
`map_name` names is a Custom Edition cache, whose header is then described
in `identity`. */
static boolean custom_edition_cache_identify(
	char const *map_name,
	struct cache_file_identity *identity)
{
	char path[MAP_PATH_SIZE];
	struct custom_edition_file file;
	boolean identified = FALSE;

	if (!halo_custom_edition_tag_cache() ||
		!custom_edition_map_path(map_name, path) ||
		!custom_edition_file_open(&file, path))
	{
		return FALSE;
	}
	if (cache_file_identify(&file.source, identity) == _cache_file_status_ok &&
		cache_file_format_uses_ce_loader(identity->format))
	{
		identified = TRUE;
	}
	custom_edition_file_close(&file);

	return identified;
}

static void custom_edition_cache_report_log(
	struct custom_edition_load_report const *report)
{
	error(
		_error_silent,
		"custom edition: %ld tags, 0x%lX bytes of tag data and 0x%lX of tags from resource maps (bitmaps %ld, sounds %ld, loc %ld)",
		(long)report->tag_count,
		(unsigned long)report->tag_data_bytes,
		(unsigned long)report->resource_tag_bytes,
		(long)report->resource_tag_counts[_resource_map_bitmaps],
		(long)report->resource_tag_counts[_resource_map_sounds],
		(long)report->resource_tag_counts[_resource_map_locale]);
	error(
		_error_silent,
		"custom edition: %ld structure BSPs (%ld materials), %ld bitmap and %ld sound ranges checked, %ld pointers relocated, checksum %s",
		(long)report->structure_bsp_count,
		(long)report->structure_bsp_materials_checked,
		(long)report->bitmap_data_ranges_checked,
		(long)report->sound_sample_ranges_checked,
		(long)report->relocated_pointer_count,
		TEST_FLAG(report->warnings, _custom_edition_warning_checksum_mismatch_bit) ? "mismatched" : "matched");
	if (report->scenario_regrouped)
		error(_error_silent, "custom edition: the scenario tag had another group (map protection) and was given the scenario's");
	if (report->groupless_tags)
	{
		error(_error_silent, "custom edition: %ld tags had no group (map protection): %ld were given the one the "
			"references naming them say", (long)report->groupless_tags, (long)report->tags_regrouped);
	}

	return;
}

/* ---------- public code */

boolean custom_edition_cache_refuse(
	void const *header,
	char const *build,
	char const *path)
{
	struct custom_edition_file file;
	struct cache_file_identity identity;
	enum cache_file_status status = _cache_file_status_read_failed;
	char map_path[MAP_PATH_SIZE];

	if (!cache_file_format_uses_ce_loader(cache_file_header_format(header)))
	{
		return FALSE;
	}
	/* (why the Custom Edition loader passed it by: what its checks found, or
	why it cannot run any when they found nothing. It reaches the Xbox loader
	from the game's own maps folder, by `path`, a file's or a scenario's) */
	snprintf(map_path, sizeof(map_path), "%s%s%s", cache_files_map_directory(), tag_name_strip_path(path),
		MAP_FILE_EXTENSION);
	if (custom_edition_file_open(&file, path) || custom_edition_file_open(&file, map_path))
	{
		status = cache_file_identify(&file.source, &identity);
		custom_edition_file_close(&file);
	}
	error(
		_error_silent,
		"'%.96s' is a Halo Custom Edition cache (build %.31s) this build cannot run: %s (docs/custom_edition_caches.md)",
		path,
		build,
		status != _cache_file_status_ok ? cache_file_status_describe(status) :
		halo_custom_edition_tag_cache() ? "Custom Edition maps are played from the custom_maps folder" :
		custom_edition_unavailable_reason());

	return TRUE;
}

static boolean is_xbox_flg1_forge_map(
	char const *path)
{
	struct custom_edition_file file;
	struct cache_file_identity identity;
	unsigned char magic1fc[4] = { 0 };
	unsigned char magic3a0[4] = { 0 };
	boolean is_flg1 = FALSE;

	if (!custom_edition_file_open(&file, path))
	{
		return FALSE;
	}
	if (cache_file_identify(&file.source, &identity) == _cache_file_status_ok &&
		identity.format == _cache_file_format_xbox_cache)
	{
		if (file.source.read(file.source.context, 0x1FC, 4, magic1fc) &&
			(*(uint32_t const *)magic1fc == 0x464C4731u || memcmp(magic1fc, "FLG1", 4) == 0))
		{
			is_flg1 = TRUE;
		}
		else if (file.source.read(file.source.context, 0x3A0, 4, magic3a0) &&
			(*(uint32_t const *)magic3a0 == 0x464C4731u || memcmp(magic3a0, "FLG1", 4) == 0))
		{
			is_flg1 = TRUE;
		}
	}
	custom_edition_file_close(&file);

	return is_flg1;
}

boolean custom_edition_level_name(
	char const *level_name)
{
	static boolean s_in_flg1_check = FALSE;
	char path[MAP_PATH_SIZE];
	unsigned long now;
	unsigned int slot;
	boolean is_flg1;

	if (!level_name || !custom_edition_level_split(level_name, NULL))
	{
		return FALSE;
	}
	if (s_in_flg1_check || strlen(level_name) >= MAP_PATH_SIZE)
	{
		return TRUE;
	}
	now = GetTickCount() | 1;
	slot = flg1_cache_slot(level_name);
	if (custom_edition_flg1_cache[slot].looked_at &&
		now - custom_edition_flg1_cache[slot].looked_at < 30000 &&
		!csstrcasecmp(custom_edition_flg1_cache[slot].level_name, level_name))
	{
		return !custom_edition_flg1_cache[slot].is_flg1;
	}
	s_in_flg1_check = TRUE;
	is_flg1 = (custom_edition_map_named(level_name, path) && is_xbox_flg1_forge_map(path)) ? TRUE : FALSE;
	custom_edition_flg1_cache[slot].is_flg1 = is_flg1;
	strcpy(custom_edition_flg1_cache[slot].level_name, level_name);
	custom_edition_flg1_cache[slot].looked_at = now;
	s_in_flg1_check = FALSE;

	return !is_flg1;
}

boolean custom_edition_map_file_path(
	char const *map_name,
	char *path)
{
	return custom_edition_map_path(map_name, path);
}

boolean custom_edition_map_file_named(
	char const *map_name,
	char *path)
{
	return custom_edition_map_named(map_name, path);
}

boolean custom_edition_map_find_version(
	char const *level_name,
	unsigned long version,
	char *path)
{
	char const *name = NULL;
	char const *preferred_dir = custom_edition_level_split(level_name, &name);
	char pattern[MAP_PATH_SIZE];
	char digits[MAP_SHARE_NAME_DIGITS + 1];
	WIN32_FIND_DATAA data;
	HANDLE find;
	unsigned long found_version;
	boolean found = FALSE;
	short folder;

	if (preferred_dir &&
		maps_folder_has(preferred_dir, name, MAP_FILE_EXTENSION, path) &&
		map_share_map_version(path, &found_version) && found_version == version)
	{
		return TRUE;
	}

	for (folder = 0; folder < NUMBER_OF_MAPS_FOLDERS; folder++)
	{
		if (maps_folder_has(maps_folder(folder), name, MAP_FILE_EXTENSION, path) &&
			map_share_map_version(path, &found_version) && found_version == version)
		{
			return TRUE;
		}
		if (maps_subfolder_has(maps_folder(folder), name, MAP_FILE_EXTENSION, path) &&
			map_share_map_version(path, &found_version) && found_version == version)
		{
			return TRUE;
		}
	}
	/* (custom_maps / yelo_maps other versions of the name: the one whose name ends in
	the version's digits, if its hash is that) */
	{
		static char const * const ver_exts[] = { OCEMU_FILE_EXTENSION, OCEM_FILE_EXTENSION, MAP_FILE_EXTENSION };
		char const *hash_dir = (preferred_dir && !_stricmp(preferred_dir, YELO_MAP_DIRECTORY)) ?
			YELO_MAP_DIRECTORY : maps_folder(0);
		char const *leaf = tag_name_strip_path(name);
		short ext_idx;
		short ext_count = (!strcmp(hash_dir, YELO_MAP_DIRECTORY)) ? 1 : (short)(sizeof(ver_exts) / sizeof(ver_exts[0]));

		sprintf(digits, "%08lx", version);
		for (ext_idx = 0; !found && ext_idx < ext_count; ext_idx++)
		{
			char const *hash_ext = (!strcmp(hash_dir, YELO_MAP_DIRECTORY)) ? YELO_FILE_EXTENSION : ver_exts[ext_idx];
			size_t ext_len = strlen(hash_ext);

			if (OCEM_BUILD_PROFILE < OCEM_PROFILE_PC_UNLIMITED && !strcmp(hash_ext, OCEMU_FILE_EXTENSION))
				continue;
			if (strlen(hash_dir) + strlen(leaf) + 1 + MAP_SHARE_NAME_DIGITS + ext_len >= MAP_PATH_SIZE)
				continue;
			sprintf(pattern, "%s%s_*%s", hash_dir, leaf, hash_ext);
			find = FindFirstFileA(pattern, &data);
			if (find == INVALID_HANDLE_VALUE)
				continue;
			do
			{
				char file_name[sizeof(data.cFileName) + 1];
				size_t length;

				memcpy(file_name, data.cFileName, sizeof(data.cFileName));
				file_name[sizeof(data.cFileName)] = 0;
				length = strlen(file_name);
				if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || length <= ext_len)
					continue;
				file_name[length - ext_len] = 0;
				/* (version 1 is also a hash's of digits 00000000: map_share_hash_version) */
				if (!map_share_name_hashed(file_name) || (size_t)map_share_name_base_length(file_name) != strlen(leaf) ||
					_strnicmp(file_name, leaf, strlen(leaf)) || (version != 1 && strcmp(file_name + strlen(leaf) + 1, digits)))
				{
					continue;
				}
				sprintf(path, "%s%s%s", hash_dir, file_name, hash_ext);
				found = map_share_map_version(path, &found_version) && found_version == version;
			} while (!found && FindNextFileA(find, &data));
			CloseHandle(find);
		}
	}

	return found;
}

boolean custom_edition_resource_map_file_path(
	short type,
	char *path)
{
	short folder;

	if (type <= _resource_map_none || type >= NUMBER_OF_RESOURCE_MAP_TYPES)
		return FALSE;
	for (folder = 0; folder < NUMBER_OF_MAPS_FOLDERS; folder++)
	{
		if (maps_folder_has(maps_folder(folder), resource_map_type_describe((enum resource_map_type)type),
			MAP_FILE_EXTENSION, path))
		{
			return TRUE;
		}
	}
	return FALSE;
}

unsigned long custom_edition_map_resource_maps_needed(
	char const *level_name)
{
	char path[MAP_PATH_SIZE];
	struct custom_edition_file file;
	uint32_t types = 0;

	if (custom_edition_map_path(level_name, path) && custom_edition_file_open(&file, path))
	{
		if (cache_file_resource_maps_needed(&file.source, &types) != _cache_file_status_ok)
			types = 0;
		custom_edition_file_close(&file);
	}
	return types;
}

boolean custom_edition_cache_identify_info(
	char const *level_name,
	struct cache_file_identity *identity,
	unsigned long *out_file_bytes)
{
	char path[MAP_PATH_SIZE];
	struct custom_edition_file file;
	boolean identified = FALSE;

	if (out_file_bytes)
		*out_file_bytes = 0;
	if (!halo_custom_edition_tag_cache() ||
		!custom_edition_map_path(level_name, path) ||
		!custom_edition_file_open(&file, path))
	{
		return FALSE;
	}
	if (out_file_bytes)
		*out_file_bytes = (unsigned long)MIN(file.source.size, 0xFFFFFFFFULL);
	if (cache_file_identify(&file.source, identity) == _cache_file_status_ok &&
		cache_file_format_uses_ce_loader(identity->format))
	{
		identified = TRUE;
	}
	custom_edition_file_close(&file);
	return identified;
}

boolean custom_edition_folder_has_resource(
	char const *folder,
	short resource_type)
{
	char path[MAP_PATH_SIZE];
	char const *name = resource_map_type_describe((enum resource_map_type)resource_type);

	if (!folder || !folder[0] || !name)
		return FALSE;
	return maps_folder_has(folder, name, MAP_FILE_EXTENSION, path);
}

static void count_folder_maps_cb(const char *name, void *context)
{
	long *count = (long *)context;
	size_t len;

	if (!name || !count)
		return;
	if (!_stricmp(name, "ui.map") || !_stricmp(name, "ui.yelo") ||
		!_stricmp(name, "bitmaps.map") || !_stricmp(name, "sounds.map") || !_stricmp(name, "loc.map"))
	{
		return;
	}
	len = strlen(name);
	if ((len > 4 && !_stricmp(name + len - 4, ".map")) ||
		(len > 5 && !_stricmp(name + len - 5, ".yelo")) ||
		(len > 5 && !_stricmp(name + len - 5, ".ocem")) ||
		(OCEM_BUILD_PROFILE >= OCEM_PROFILE_PC_UNLIMITED && len > 6 && !_stricmp(name + len - 6, ".ocemu")))
	{
		(*count)++;
	}
}

static long count_folder_maps(char const *xbox_dir)
{
	char host_dir[512];
	long count = 0;

	platform_translate_data_path(xbox_dir, host_dir, sizeof(host_dir));
	if (host_dir[0])
		platform_enum_host_files(host_dir, count_folder_maps_cb, &count);
	return count;
}

boolean custom_edition_spv3_ui_present(
	void)
{
	char path[MAP_PATH_SIZE];

	return maps_folder_has(SPV3_MAP_DIRECTORY, "ui", MAP_FILE_EXTENSION, path);
}

boolean custom_edition_spv3_map_present(
	char const *map_name)
{
	char path[MAP_PATH_SIZE];
	char const *bare;

	if (!map_name || !map_name[0])
		return FALSE;
	bare = tag_name_strip_path(map_name);
	return maps_folder_has(SPV3_MAP_DIRECTORY, bare, MAP_FILE_EXTENSION, path);
}

long custom_edition_spv3_map_count(
	void)
{
	return count_folder_maps("d:\\spv3_maps");
}

char const *custom_edition_cache_loaded_path(
	void)
{
	return (custom_edition_cache_globals.files.map.stream ||
		custom_edition_cache_globals.files.map.memory_buffer) ? custom_edition_cache_globals.map_path : NULL;
}

boolean custom_edition_map_beside_loaded(
	char const *map_name,
	char *level_name,
	short level_name_size)
{
	char const *loaded = custom_edition_cache_loaded_path();
	char const *name = tag_name_strip_path(map_name);
	char folder[MAP_PATH_SIZE];
	char path[MAP_PATH_SIZE];
	char const *separator;

	if (!custom_edition_cache_globals.tags_loaded || !loaded || !*name ||
		strchr(name, ':') || strchr(name, '/') || strstr(name, "..") ||
		csstrlen(CUSTOM_EDITION_LEVEL_NAME_PREFIX) + strlen(name) >= (size_t)level_name_size)
	{
		return FALSE;
	}
	separator = strrchr(loaded, '\\');
	if (!separator || separator - loaded + 1 >= (long)sizeof(folder))
		return FALSE;
	memcpy(folder, loaded, (size_t)(separator - loaded + 1));
	folder[separator - loaded + 1] = 0;
	if (!maps_folder_has(folder, name, MAP_FILE_EXTENSION, path))
		return FALSE;
	strcpy(custom_edition_script_map_path, path);
	sprintf(level_name, "%s%s", CUSTOM_EDITION_LEVEL_NAME_PREFIX, name);

	return TRUE;
}

boolean custom_edition_map_file_present(
	char const *map_name)
{
	char path[MAP_PATH_SIZE];

	return custom_edition_map_path(map_name, path);
}

unsigned long custom_edition_map_version(
	char const *level_name)
{
	char path[MAP_PATH_SIZE];
	unsigned long version = 0;

	if (map_share_level_name_version(level_name, &version))
		return version;
	if (!custom_edition_map_path(level_name, path) || !map_share_map_version(path, &version))
		return 0;

	return version;
}

boolean custom_edition_cache_present(
	char const *level_name,
	unsigned long version,
	char *message,
	long message_size)
{
	char const *name = tag_name_strip_path(level_name);
	boolean is_yelo_level;
	char const *folder_label;
	char const *ext_label;

	{
		char const *dir = custom_edition_level_split(level_name, NULL);
		is_yelo_level = (dir != NULL && !strcmp(dir, YELO_MAP_DIRECTORY));
		folder_label = is_yelo_level ? "yelo_maps" : "custom_maps";
		ext_label = is_yelo_level ? ".yelo" : ".map";
	}
	char path[MAP_PATH_SIZE];
	struct custom_edition_file file;
	struct cache_file_identity identity;
	enum cache_file_status status = _cache_file_status_read_failed;
	uint32_t needed = 0;
	short folder;
	short type;

	/* (another version's tags are not the host's: the objects the host sends
	would be other things here) */
	if (version ? !custom_edition_map_find_version(level_name, version, path) :
		!custom_edition_map_path(level_name, path))
	{
		if (version && custom_edition_map_named(level_name, path))
		{
			error(_error_silent, "custom edition: '%s' is another version of the host's map (the host's %08lx)", path,
				version);
			snprintf(message, message_size,
				"Your %.64s%s is a different version from the host's. Copy the host's into %s.",
				name, ext_label, folder_label);
			return FALSE;
		}
		snprintf(message, message_size, "You don't have the map %.*s%s. If you have it, copy it into %s.",
			(int)MIN(64, map_share_name_base_length(name)), name, ext_label, folder_label);
		return FALSE;
	}
	if (is_xbox_flg1_forge_map(path))
	{
		return TRUE;
	}
	if (!halo_custom_edition_tag_cache())
	{
		error(_error_silent, "custom edition: the map '%s' cannot be played: %s", level_name,
			custom_edition_unavailable_reason());
		snprintf(message, message_size, "The map %.64s can't be played: Custom Edition maps can't run (see debug.txt).",
			name);
		return FALSE;
	}
	if (custom_edition_file_open(&file, path))
	{
		status = cache_file_identify(&file.source, &identity);
		/* (the resource maps the map's tags are read from: those its tag
		index says it holds tags in) */
		if (status == _cache_file_status_ok && cache_file_format_uses_ce_loader(identity.format) &&
			cache_file_resource_maps_needed(&file.source, &needed) != _cache_file_status_ok)
		{
			needed = (1u << _resource_map_bitmaps) | (1u << _resource_map_sounds) | (1u << _resource_map_locale);
		}
		custom_edition_file_close(&file);
	}
	if (status != _cache_file_status_ok || !cache_file_format_uses_ce_loader(identity.format))
	{
		error(_error_silent, "custom edition: '%s' cannot be played: %s", path,
			status != _cache_file_status_ok ? cache_file_status_describe(status) :
			"it is not a Halo Custom Edition cache");
		snprintf(message, message_size, "Your %.64s%s can't be played (debug.txt says why).", name, ext_label);
		return FALSE;
	}
	for (type = _resource_map_bitmaps; type < NUMBER_OF_RESOURCE_MAP_TYPES; type++)
	{
		char const *resource_name = resource_map_type_describe((enum resource_map_type)type);
		char resource_path[MAP_PATH_SIZE];

		if (!(needed & (1u << type)))
			continue;
		if (!custom_edition_resource_map_path_for_map_mod(path, identity.mod_name, (enum resource_map_type)type, resource_path))
		{
			error(_error_silent, "custom edition: the map '%s' needs %s.map, which no maps folder has", level_name,
				resource_name);
			snprintf(message, message_size,
				"The map %.64s needs Custom Edition's %s.map in %s (or custom_maps).",
				name, resource_name, folder_label);
			return FALSE;
		}
	}

	return TRUE;
}

boolean custom_edition_cache_playable(
	char const *level_name)
{
	struct cache_file_identity identity;

	return custom_edition_level_name(level_name) && custom_edition_cache_identify(level_name, &identity);
}

short custom_edition_cache_file_scenario_type(
	char const *path)
{
	struct custom_edition_file file;
	struct cache_file_identity identity;
	short type = NONE;

	if (is_xbox_flg1_forge_map(path))
	{
		return 1;
	}
	if (!halo_custom_edition_tag_cache() || !custom_edition_file_open(&file, path))
	{
		return NONE;
	}
	if (cache_file_identify(&file.source, &identity) == _cache_file_status_ok &&
		cache_file_format_uses_ce_loader(identity.format))
	{
		type = (short)identity.scenario_type;
	}
	custom_edition_file_close(&file);

	return type;
}

struct cache_file_tag_header *custom_edition_cache_tags_load(
	char const *map_name,
	void *header)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;
	uint8_t *tag_cache = halo_custom_edition_tag_cache();
	struct custom_edition_load_report report;
	struct cache_file_identity identity;
	char path[MAP_PATH_SIZE];
	enum cache_file_status status;

	if (globals->bundle.open)
		custom_edition_cache_bundle_close();
	assert(!globals->tags_loaded);
	if (!tag_cache)
	{
		error(_error_silent, "custom edition: cannot load the map '%s': %s", map_name,
			custom_edition_unavailable_reason());
		return NULL;
	}
	if (!custom_edition_map_path(map_name, path) || !custom_edition_file_open_mode(&globals->files.map, path, TRUE))
	{
		error(_error_silent, "custom edition: cannot open the map '%s' (it is looked for in the custom_maps folder)",
			map_name);
		return NULL;
	}
	strcpy(globals->map_path, path);
	status = cache_file_identify(&globals->files.map.source, &identity);
	if (status != _cache_file_status_ok ||
		!cache_file_format_uses_ce_loader(identity.format) ||
		identity.file_size > (identity.format == _cache_file_format_ocem_cache
			? CUSTOM_EDITION_CACHE_FILE_MAXIMUM_BYTES
			: COMBINED_DECODED_OFFSET) ||
		!globals->files.map.source.read(globals->files.map.source.context, 0, CACHE_FILE_HEADER_BYTES, header))
	{
		error(_error_silent, "custom edition: '%s' is not a loadable cache (%s)", path, cache_file_status_describe(status));
		custom_edition_cache_files_close();
		return NULL;
	}
	globals->loaded_format = identity.format;
	{
		size_t plen = strlen(path);
		boolean is_yelo_ext = (plen > 5 && !_stricmp(path + plen - 5, YELO_FILE_EXTENSION));
		boolean is_spv3_dir = (_strnicmp(path, SPV3_MAP_DIRECTORY, strlen(SPV3_MAP_DIRECTORY)) == 0);
		unsigned long cap = halo_custom_edition_tag_cache_capacity();
		unsigned long commit_bytes =
			((identity.opensauce_flags & 1U) || is_yelo_ext || identity.format == _cache_file_format_ocem_cache)
				? cap : STOCK_CUSTOM_EDITION_TAG_CACHE_BYTES;

		globals->is_spv3 = (identity.opensauce_flags != 0U) || is_yelo_ext || is_spv3_dir;
		if (!commit_bytes || commit_bytes > cap || commit_bytes > CUSTOM_EDITION_TAG_CACHE_BYTES ||
			!halo_custom_edition_tag_cache_commit(commit_bytes))
		{
			error(_error_silent, "custom edition: cannot commit %lu bytes for '%s' tag cache (cap %lu)",
				(unsigned long)commit_bytes, path, (unsigned long)cap);
			globals->is_spv3 = FALSE;
			globals->loaded_format = 0;
			custom_edition_cache_files_close();
			return NULL;
		}
		globals->tag_cache_bytes = (uint32_t)commit_bytes;
	}
	if (identity.format == _cache_file_format_ocem_cache && !ocem_active_open_for_map(path))
	{
		error(_error_silent, "ocem: container rejected or incompatible with this profile: '%s'", path);
		globals->is_spv3 = FALSE;
		globals->loaded_format = 0;
		halo_custom_edition_tag_cache_decommit();
		custom_edition_cache_files_close();
		return NULL;
	}
	/* (the length the loader went by: the whole file's where Invader left 0) */
	{
		uint32_t file_length = identity.file_length;

		memcpy((byte *)header + CACHE_FILE_HEADER_FILE_LENGTH_OFFSET, &file_length, sizeof(file_length));
	}
	error(_error_silent, "custom edition: loading '%s' (%s, build %s)", path,
		cache_file_format_describe(identity.format), identity.build);
	mcc_loading_update(MCC_LOADING_RESOURCES, 1, 2);
	if ((unsigned long)tag_cache != CUSTOM_EDITION_TAG_CACHE_ADDRESS)
	{
		error(_error_silent, "custom edition: its tags go to %08lx, %08lx being taken; their addresses are moved there",
			(unsigned long)tag_cache, (unsigned long)CUSTOM_EDITION_TAG_CACHE_ADDRESS);
	}

	if (!custom_edition_file_set_resource_maps_open(&globals->files, path, identity.mod_name))
	{
		globals->is_spv3 = FALSE;
		globals->loaded_format = 0;
		ocem_active_close();
		halo_custom_edition_tag_cache_decommit();
		custom_edition_cache_files_close();
		return NULL;
	}

	mcc_loading_stage(MCC_LOADING_TAGS);
	status = custom_edition_cache_load_ex(
		&globals->files.map.source,
		globals->files.resource_maps,
		NULL,
		tag_cache,
		globals->tag_cache_bytes,
		&report);
	if (status != _cache_file_status_ok)
	{
		error(
			_error_silent,
			"custom edition: cannot load '%s': %s (tag %ld, 0x%08lX)",
			path,
			cache_file_status_describe(status),
			(long)report.problem_tag_index,
			(unsigned long)report.problem_location);
		globals->is_spv3 = FALSE;
		globals->loaded_format = 0;
		ocem_active_close();
		halo_custom_edition_tag_cache_decommit();
		custom_edition_cache_files_close();
		return NULL;
	}
	custom_edition_cache_report_log(&report);
	opensauce_map_on_load(tag_cache, report.tag_data_bytes + report.resource_tag_bytes);
	if (!custom_edition_cache_tags_convert(tag_cache, &report))
	{
		error(_error_silent, "custom edition: cannot run '%s'", path);
		globals->is_spv3 = FALSE;
		globals->loaded_format = 0;
		opensauce_map_on_load(NULL, 0);
		ocem_active_close();
		custom_edition_sounds_dispose();
		custom_edition_models_dispose();
		custom_edition_bitmaps_dispose();
		halo_custom_edition_tag_cache_decommit();
		custom_edition_cache_files_close();
		return NULL;
	}
	globals->tag_cache = tag_cache;
	globals->loaded_bytes = report.tag_data_bytes + report.resource_tag_bytes;
	globals->tag_cache_bytes = report.tag_cache_bytes;
	globals->file_length = report.identity.file_length;
	globals->tags_loaded = TRUE;

	return (struct cache_file_tag_header *)tag_cache;
}

boolean custom_edition_cache_stock_tag(
	long tag_index)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;

	return globals->tags_loaded && tag_index != NONE &&
		custom_edition_cache_tag_in_resource_map(globals->tag_cache, globals->loaded_bytes,
			(int32_t)DATUM_INDEX_TO_ABSOLUTE_INDEX(tag_index));
}

boolean custom_edition_structure_bsp_reference_valid(
	struct scenario_structure_bsp_reference const *reference)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;
	unsigned long address = (unsigned long)reference->base_address;
	/* (where the tag cache is: the address cache_files.c has already moved
	there where it is not where the map was linked, PORT_WINDOW_REBASE) */
	unsigned long base = (unsigned long)globals->tag_cache;
	unsigned long top = base + globals->tag_cache_bytes;
	boolean ocem_virtual_bsp =
		globals->loaded_format == _cache_file_format_ocem_cache &&
		(unsigned long)reference->file_offset >= COMBINED_OCEM_BSP_BASE &&
		(unsigned long)reference->file_offset < COMBINED_OFFSET_LIMIT;

	/* (in the map's cache data, read to the top of its tag cache, above its
	tags, as its loader found them) */
	if (!globals->tags_loaded ||
		reference->file_size < 0x18 ||
		(ocem_virtual_bsp
			? ((unsigned long)reference->file_size > COMBINED_OFFSET_LIMIT - (unsigned long)reference->file_offset)
			: (reference->file_offset < CACHE_FILE_HEADER_BYTES ||
				(unsigned long)reference->file_offset > globals->file_length ||
				(unsigned long)reference->file_size > globals->file_length - (unsigned long)reference->file_offset)) ||
		address < base + globals->loaded_bytes ||
		address > top ||
		(unsigned long)reference->file_size > top - address)
	{
		error(_error_silent, "custom edition: a structure bsp's %08lx bytes at %08lx would load to %08lx, outside its tag cache",
			(unsigned long)reference->file_size, (unsigned long)reference->file_offset, address);
		return FALSE;
	}

	return TRUE;
}

boolean custom_edition_cache_tags_loaded(
	void)
{
	return custom_edition_cache_globals.tags_loaded;
}

boolean custom_edition_cache_tag_window(
	byte **base_out,
	unsigned long *used_out,
	unsigned long *max_out)
{
	if (!custom_edition_cache_globals.tags_loaded || !custom_edition_cache_globals.tag_cache)
		return FALSE;
	if (base_out)
		*base_out = (byte *)custom_edition_cache_globals.tag_cache;
	if (used_out)
		*used_out = (unsigned long)(custom_edition_cache_globals.loaded_bytes ?
			custom_edition_cache_globals.loaded_bytes : custom_edition_cache_globals.tag_cache_bytes);
	if (max_out)
		*max_out = (unsigned long)(custom_edition_cache_globals.tag_cache_bytes ?
			custom_edition_cache_globals.tag_cache_bytes : STOCK_CUSTOM_EDITION_TAG_CACHE_BYTES);
	return TRUE;
}

boolean custom_edition_cache_spv3_loaded(
	void)
{
	return custom_edition_cache_globals.tags_loaded &&
		custom_edition_cache_globals.is_spv3;
}

boolean custom_edition_cache_relies_on(
	short behaviour)
{
	return custom_edition_cache_globals.tags_loaded &&
		behaviour >= 0 && behaviour < NUMBER_OF_CUSTOM_EDITION_BEHAVIOURS &&
		((custom_edition_cache_globals.behaviours >> behaviour) & 1);
}

void custom_edition_cache_tags_unload(
	void)
{
	extern void xgpu_spv3_texture_reset(void);

	/* the structure BSP goes first, as scenario_structure_bsp_unload would
	have released it */
	custom_edition_structure_bsp_unload();
	ocem_active_close();
	xgpu_spv3_texture_reset();
	opensauce_map_dispose();
	custom_edition_sounds_dispose();
	custom_edition_models_dispose();
	custom_edition_bitmaps_dispose();
	custom_edition_cache_files_close();
	if (custom_edition_cache_globals.ocem_tex_bindings)
	{
		free(custom_edition_cache_globals.ocem_tex_bindings);
		custom_edition_cache_globals.ocem_tex_bindings = NULL;
	}
	custom_edition_cache_globals.ocem_tex_count = 0;
	custom_edition_cache_globals.ocem_tex_capacity = 0;
	halo_custom_edition_tag_cache_decommit();
	custom_edition_cache_globals.tags_loaded = FALSE;
	custom_edition_cache_globals.is_spv3 = FALSE;
	custom_edition_cache_globals.behaviours = 0;
	custom_edition_cache_globals.loaded_format = 0;
	custom_edition_cache_globals.tag_cache = NULL;
	custom_edition_cache_globals.loaded_bytes = 0;

	return;
}

struct resource_map const *custom_edition_cache_bitmap_resources(void)
{
	return custom_edition_cache_tags_loaded() ?
		custom_edition_cache_globals.files.resource_maps[_resource_map_bitmaps] : NULL;
}

static struct custom_edition_virtual_extent const *custom_edition_extent_find(
	struct custom_edition_file_set const *files,
	uint32_t virtual_offset)
{
	uint32_t idx;

	if (virtual_offset < COMBINED_TOKEN_BASE)
		return NULL;
	idx = virtual_offset - COMBINED_TOKEN_BASE;
	return idx < files->extent_count ? &files->extents[idx] : NULL;
}

/* Reads `size` bytes at `offset` in the combined offset space into
`buffer`: FALSE unless every one was read. */
static boolean custom_edition_file_set_read_bytes(
	struct custom_edition_file_set *files,
	unsigned long offset,
	long size,
	void *buffer)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;
	struct custom_edition_file *file;
	uint64_t file_offset;
	long read_bytes;
	boolean read;

	if (offset >= COMBINED_OCEM_BSP_BASE && offset < COMBINED_OFFSET_LIMIT)
	{
		if (size < 0 || !ocem_active_bsp_meta_read((uint32_t)offset, (uint32_t)size, buffer))
		{
			error(_error_silent, "ocem: bsp_meta miss at 0x%08lX (0x%lX bytes)",
				(unsigned long)offset, (unsigned long)size);
			return FALSE;
		}
		return TRUE;
	}
	if (offset >= COMBINED_TOKEN_BASE)
	{
		struct custom_edition_virtual_extent const *ext =
			custom_edition_extent_find(files, (uint32_t)offset);

		if (!ext || size < 0 || (uint32_t)size > ext->size)
		{
			error(_error_silent, "custom edition: resource token miss at 0x%08lX (0x%lX bytes)",
				(unsigned long)offset, (unsigned long)size);
			return FALSE;
		}
		file = &files->resource_files[ext->resource_type];
		file_offset = ext->file_offset;
	}
	else if (offset >= COMBINED_DECODED_OFFSET)
	{
		return custom_edition_sounds_read((long)(offset - COMBINED_DECODED_OFFSET), size, buffer);
	}
	else
	{
		file = &files->map;
		file_offset = (uint64_t)offset;
	}

	/* the game reads its map from its main thread only (scenario and
	structure BSP loading, the texture and sound caches, the bundles taken
	out at the main menu), so the streams and the staging buffer need no
	lock */
	read = (file->stream || file->memory_buffer) && size >= 0;
	for (read_bytes = 0; read && read_bytes < size; read_bytes += READ_STAGING_BYTES)
	{
		long chunk_bytes = MIN(size - read_bytes, READ_STAGING_BYTES);

		read = file->source.read(file->source.context, file_offset + (uint64_t)read_bytes, (uint32_t)chunk_bytes, globals->read_staging);
		if (read)
		{
			csmemcpy((byte *)buffer + read_bytes, globals->read_staging, chunk_bytes);
		}
	}

	return read;
}

static uint8_t *ocem_downsample_bgra_2x(
	uint8_t const *src,
	uint32_t sw,
	uint32_t sh,
	uint32_t *out_dw,
	uint32_t *out_dh)
{
	uint32_t dw = sw > 1U ? (sw >> 1) : 1U;
	uint32_t dh = sh > 1U ? (sh >> 1) : 1U;
	uint8_t *dst = (uint8_t *)malloc((size_t)dw * (size_t)dh * 4U);
	uint32_t y;

	if (!dst)
		return NULL;
	for (y = 0; y < dh; y++)
	{
		uint32_t y0 = (y * 2U < sh) ? (y * 2U) : (sh - 1U);
		uint32_t y1 = (y0 + 1U < sh) ? (y0 + 1U) : y0;
		uint32_t x;

		for (x = 0; x < dw; x++)
		{
			uint32_t x0 = (x * 2U < sw) ? (x * 2U) : (sw - 1U);
			uint32_t x1 = (x0 + 1U < sw) ? (x0 + 1U) : x0;
			uint8_t const *p00 = src + ((size_t)y0 * sw + x0) * 4U;
			uint8_t const *p10 = src + ((size_t)y0 * sw + x1) * 4U;
			uint8_t const *p01 = src + ((size_t)y1 * sw + x0) * 4U;
			uint8_t const *p11 = src + ((size_t)y1 * sw + x1) * 4U;
			uint8_t *dp = dst + ((size_t)y * dw + x) * 4U;
			int c;

			for (c = 0; c < 4; c++)
				dp[c] = (uint8_t)(((uint32_t)p00[c] + p10[c] + p01[c] + p11[c] + 2U) >> 2);
		}
	}
	*out_dw = dw;
	*out_dh = dh;
	return dst;
}

static uint8_t *ocem_resample_bgra_nearest(
	uint8_t const *src,
	uint32_t sw,
	uint32_t sh,
	uint32_t dw,
	uint32_t dh)
{
	uint8_t *dst = (uint8_t *)malloc((size_t)dw * (size_t)dh * 4U);
	uint32_t y;

	if (!dst)
		return NULL;
	for (y = 0; y < dh; y++)
	{
		uint32_t sy = (uint32_t)(((uint64_t)y * sh) / dh);
		uint32_t x;

		if (sy >= sh) sy = sh - 1U;
		for (x = 0; x < dw; x++)
		{
			uint32_t sx = (uint32_t)(((uint64_t)x * sw) / dw);
			uint8_t const *sp;
			uint8_t *dp;

			if (sx >= sw) sx = sw - 1U;
			sp = src + ((size_t)sy * sw + sx) * 4U;
			dp = dst + ((size_t)y * dw + x) * 4U;
			dp[0] = sp[0];
			dp[1] = sp[1];
			dp[2] = sp[2];
			dp[3] = sp[3];
		}
	}
	return dst;
}

static void custom_edition_ocem_read_texture_page(
	struct custom_edition_cache_globals *globals,
	long tag_index,
	uint32_t virtual_offset,
	long size,
	void *buffer)
{
	uint32_t idx = virtual_offset - COMBINED_OCEM_TEX_BASE;
	struct ocem_texture_binding const *b;
	uint8_t *src_bgra = NULL;
	uint32_t src_w = 0;
	uint32_t src_h = 0;
	uint8_t *cur = NULL;
	uint32_t cw = 0;
	uint32_t ch = 0;
	long write_pos = 0;
	uint16_t m;

	if (size <= 0 || !buffer)
		return;
	if (!globals || idx >= globals->ocem_tex_count)
	{
		csmemset(buffer, 0, size);
		return;
	}
	b = &globals->ocem_tex_bindings[idx];
	if (!ocem_active_decode_texture_page_bgra(b->page_id, &src_bgra, &src_w, &src_h) || !src_bgra)
	{
		error(_error_silent, "ocem: failed to decode OTEX page %lu", (unsigned long)b->page_id);
		csmemset(buffer, 0, size);
		return;
	}

	cur = (uint8_t *)malloc((size_t)src_w * (size_t)src_h * 4U);
	if (!cur)
	{
		ocem_free(src_bgra);
		csmemset(buffer, 0, size);
		return;
	}
	memcpy(cur, src_bgra, (size_t)src_w * (size_t)src_h * 4U);
	ocem_free(src_bgra);
	cw = src_w;
	ch = src_h;

	while (cw >= (uint32_t)b->target_width * 2U && ch >= (uint32_t)b->target_height * 2U)
	{
		uint32_t nw = 0;
		uint32_t nh = 0;
		uint8_t *next = ocem_downsample_bgra_2x(cur, cw, ch, &nw, &nh);
		free(cur);
		if (!next)
		{
			csmemset(buffer, 0, size);
			return;
		}
		cur = next;
		cw = nw;
		ch = nh;
	}
	if (cw != (uint32_t)b->target_width || ch != (uint32_t)b->target_height)
	{
		uint8_t *res = ocem_resample_bgra_nearest(cur, cw, ch, b->target_width, b->target_height);
		free(cur);
		if (!res)
		{
			csmemset(buffer, 0, size);
			return;
		}
		cur = res;
		cw = b->target_width;
		ch = b->target_height;
	}

	for (m = 0; m <= b->mipmap_count && write_pos < size; m++)
	{
		long mip_bytes = (long)((size_t)cw * (size_t)ch * 4U);
		long copy_bytes = MIN(mip_bytes, size - write_pos);
		csmemcpy((byte *)buffer + write_pos, cur, copy_bytes);
		write_pos += copy_bytes;
		if (m < b->mipmap_count && write_pos < size)
		{
			uint32_t nw = 0;
			uint32_t nh = 0;
			uint8_t *next = ocem_downsample_bgra_2x(cur, cw, ch, &nw, &nh);
			free(cur);
			cur = next;
			if (!cur)
				break;
			cw = nw;
			ch = nh;
		}
	}
	if (cur)
		free(cur);
	if (write_pos < size)
		csmemset((byte *)buffer + write_pos, 0, size - write_pos);

	if (tag_index != NONE)
	{
		custom_edition_bitmap_pixels_arrived(
			globals->tag_cache, globals->loaded_bytes, tag_index, (long)virtual_offset, buffer);
	}
}

unsigned long custom_edition_ocem_tex_base(void)
{
	return COMBINED_OCEM_TEX_BASE;
}

boolean custom_edition_cache_advance_extent(
	unsigned long virtual_offset,
	unsigned long skip_bytes)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;
	uint32_t idx;

	if (virtual_offset < COMBINED_TOKEN_BASE || virtual_offset >= COMBINED_OCEM_TEX_BASE)
		return FALSE;
	idx = (uint32_t)(virtual_offset - COMBINED_TOKEN_BASE);
	if (idx >= globals->files.extent_count || skip_bytes >= globals->files.extents[idx].size)
		return FALSE;
	globals->files.extents[idx].file_offset += (uint64_t)skip_bytes;
	globals->files.extents[idx].size -= (uint32_t)skip_bytes;
	return TRUE;
}

boolean custom_edition_map_is_ocem(
	char const *level_name)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;
	char path[MAP_PATH_SIZE];
	struct custom_edition_file file;
	struct cache_file_identity identity;
	boolean is_ocem = FALSE;

	if (!level_name || !level_name[0])
		return FALSE;
	if (!custom_edition_map_path(level_name, path))
		return FALSE;
	if (globals->tags_loaded && globals->map_path[0] && !_stricmp(globals->map_path, path))
		return globals->loaded_format == _cache_file_format_ocem_cache;
	if (!custom_edition_file_open(&file, path))
		return FALSE;
	if (cache_file_identify(&file.source, &identity) == _cache_file_status_ok &&
		identity.format == _cache_file_format_ocem_cache)
	{
		is_ocem = TRUE;
	}
	custom_edition_file_close(&file);
	return is_ocem;
}

boolean custom_edition_active_map_is_ocem(
	void)
{
	return custom_edition_cache_globals.tags_loaded &&
		custom_edition_cache_globals.loaded_format == _cache_file_format_ocem_cache;
}

void custom_edition_cache_read(
	long tag_index,
	long offset,
	long size,
	void *buffer)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;
	struct custom_edition_file_set *files = globals->bundle_sound_decode ? &globals->bundle.files : &globals->files;

	if (!globals->bundle_sound_decode &&
		(unsigned long)offset >= COMBINED_OCEM_TEX_BASE &&
		(unsigned long)offset < COMBINED_OCEM_BSP_BASE)
	{
		custom_edition_ocem_read_texture_page(globals, tag_index, (uint32_t)offset, size, buffer);
		return;
	}

#ifdef HALO_SWITCH
	/* (a bitmap's pixels kept by the host: as read, and converted as
	they would be) */
	if (tag_index != NONE && size > 0)
	{
		memory_watch_prepare_write(buffer, (unsigned long)size);
		if (host_texture_cache_get(CUSTOM_EDITION_TEXTURE_KEY(offset), (uint32_t)(uintptr_t)buffer, (uint32_t)size))
		{
			custom_edition_bitmap_pixels_arrived(globals->tag_cache, globals->loaded_bytes, tag_index, offset, buffer);
			return;
		}
	}
#endif
	if (!custom_edition_file_set_read_bytes(files, (unsigned long)offset, size, buffer))
	{
		/* the loader checked every range the tags give, so this is an I/O
		failure: the reader gets zeros rather than whatever was there */
		error(_error_silent, "custom edition: cannot read 0x%lX bytes at 0x%08lX", (unsigned long)size, (unsigned long)offset);
		if (size > 0)
		{
			csmemset(buffer, 0, size);
		}
	}
	else if (tag_index != NONE)
	{
#ifdef HALO_SWITCH
		if (size > 0)
			host_texture_cache_put(CUSTOM_EDITION_TEXTURE_KEY(offset), (uint32_t)(uintptr_t)buffer, (uint32_t)size);
#endif
		custom_edition_bitmap_pixels_arrived(globals->tag_cache, globals->loaded_bytes, tag_index, offset, buffer);
	}

	return;
}

/* ---------- tag bundles */

static boolean custom_edition_cache_bundle_read(
	void *context,
	unsigned long offset,
	unsigned long size,
	void *buffer)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;
	boolean ok;

	(void)context;
	if (!globals->bundle.open)
		return FALSE;
	if (offset >= COMBINED_DECODED_OFFSET && offset < COMBINED_TOKEN_BASE)
	{
		custom_edition_sounds_swap(&globals->bundle.sounds);
		ok = custom_edition_file_set_read_bytes(&globals->bundle.files, offset, (long)size, buffer);
		custom_edition_sounds_swap(&globals->bundle.sounds);
	}
	else
	{
		ok = custom_edition_file_set_read_bytes(&globals->bundle.files, offset, (long)size, buffer);
	}
	if (!ok)
	{
		error(_error_silent, "custom edition: cannot read 0x%lX bytes at 0x%08lX for a tag bundle", size, offset);
		return FALSE;
	}

	return TRUE;
}

void *custom_edition_cache_bundle_open(
	char const *path,
	byte const *sound_tags,
	long sound_tag_count)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;
	struct custom_edition_bundle_state *bundle = &globals->bundle;
	unsigned long bundle_cap = MIN(CUSTOM_EDITION_TAG_CACHE_BYTES, 0x04000000UL);
	uint8_t *tag_cache;
	boolean uses_heap = FALSE;
	struct custom_edition_load_report *report = &bundle->report;
	struct custom_edition_conversion_report conversion;
	struct cache_file_identity identity;
	enum cache_file_status status;
	uint32_t loaded_bytes;

	if (bundle->open)
	{
		custom_edition_cache_bundle_close();
	}
	if (globals->tags_loaded && cache_files_loaded_scenario_type() != _scenario_type_main_menu)
	{
		error(_error_silent, "custom edition: cannot take tags out of '%s' while a Custom Edition map is played", path);
		return NULL;
	}
	if (globals->tags_loaded)
	{
		tag_cache = malloc(bundle_cap);
		if (!tag_cache)
		{
			error(_error_silent, "custom edition: out of memory taking tags out of '%s'", path);
			return NULL;
		}
		uses_heap = TRUE;
	}
	else
	{
		unsigned long cap = halo_custom_edition_tag_cache_capacity();

		tag_cache = halo_custom_edition_tag_cache();
		if (cap && bundle_cap > cap)
			bundle_cap = cap;
		if (!tag_cache || !halo_custom_edition_tag_cache_commit(bundle_cap))
		{
			error(_error_silent, "custom edition: cannot take tags out of '%s': %s", path, custom_edition_unavailable_reason());
			return NULL;
		}
	}
	memset(bundle, 0, sizeof(*bundle));
	bundle->uses_heap = uses_heap;
	bundle->tag_cache = tag_cache;
	if (!custom_edition_file_open_mode(&bundle->files.map, path, TRUE))
	{
		error(_error_silent, "custom edition: cannot open '%s'", path);
		if (uses_heap)
			free(tag_cache);
		else
			halo_custom_edition_tag_cache_decommit();
		memset(bundle, 0, sizeof(*bundle));
		return NULL;
	}
	status = cache_file_identify(&bundle->files.map.source, &identity);
	if (status != _cache_file_status_ok ||
		!cache_file_format_uses_ce_loader(identity.format) ||
		identity.file_size > (identity.format == _cache_file_format_ocem_cache
			? CUSTOM_EDITION_CACHE_FILE_MAXIMUM_BYTES
			: COMBINED_DECODED_OFFSET))
	{
		error(_error_silent, "custom edition: '%s' is not a loadable cache (%s)", path, cache_file_status_describe(status));
		custom_edition_file_set_close(&bundle->files);
		if (uses_heap)
			free(tag_cache);
		else
			halo_custom_edition_tag_cache_decommit();
		memset(bundle, 0, sizeof(*bundle));
		return NULL;
	}
	if (!custom_edition_file_set_resource_maps_open(&bundle->files, path, identity.mod_name))
	{
		custom_edition_file_set_close(&bundle->files);
		if (uses_heap)
			free(tag_cache);
		else
			halo_custom_edition_tag_cache_decommit();
		memset(bundle, 0, sizeof(*bundle));
		return NULL;
	}
	status = custom_edition_cache_load_ex(
		&bundle->files.map.source,
		bundle->files.resource_maps,
		NULL,
		tag_cache,
		bundle_cap,
		report);
	if (status != _cache_file_status_ok)
	{
		error(_error_silent, "custom edition: cannot load '%s': %s (tag %ld, 0x%08lX)", path,
			cache_file_status_describe(status), (long)report->problem_tag_index, (unsigned long)report->problem_location);
		custom_edition_file_set_close(&bundle->files);
		if (uses_heap)
			free(tag_cache);
		else
			halo_custom_edition_tag_cache_decommit();
		memset(bundle, 0, sizeof(*bundle));
		return NULL;
	}
	/* (as custom_edition_cache_tags_convert, but for the models, which a
	bundle keeps as Halo PC's, and what only play needs: the scripts, and
	the bitmaps whose channels are elsewhere, found again where the bundle's
	tags are played) */
	loaded_bytes = report->tag_data_bytes + report->resource_tag_bytes;
	bundle->files.extent_count = 0;
	bundle->files.extent_virtual_next = COMBINED_TOKEN_BASE;
	if (!custom_edition_cache_remap_resource_offsets_ex(
		tag_cache,
		loaded_bytes,
		custom_edition_extent_allocate,
		&bundle->files))
	{
		error(_error_silent, "custom edition: resource token table exhausted taking tags out of '%s'", path);
		custom_edition_file_set_close(&bundle->files);
		if (uses_heap)
			free(tag_cache);
		else
			halo_custom_edition_tag_cache_decommit();
		memset(bundle, 0, sizeof(*bundle));
		return NULL;
	}
	custom_edition_sounds_swap(&bundle->sounds);
	/* (none for the tags to be listed alone: decoding a map's every sound
	takes seconds) */
	if (sound_tags)
	{
		globals->bundle_sound_decode = TRUE;
		custom_edition_sounds_decode_tags(tag_cache, loaded_bytes, (long)COMBINED_DECODED_OFFSET,
			COMBINED_TOKEN_BASE - COMBINED_DECODED_OFFSET, sound_tags, sound_tag_count);
		globals->bundle_sound_decode = FALSE;
	}
	status = custom_edition_cache_convert(tag_cache, loaded_bytes, report->identity.name, &conversion);
	if (status != _cache_file_status_ok || !custom_edition_file_set_tags_validate(&bundle->files, tag_cache, report, TRUE))
	{
		error(_error_silent, "custom edition: cannot take tags out of '%s': %s", path,
			status != _cache_file_status_ok ? cache_file_status_describe(status) : "its tags are not valid (above)");
		custom_edition_sounds_dispose();
		custom_edition_sounds_swap(&bundle->sounds);
		custom_edition_file_set_close(&bundle->files);
		if (uses_heap)
			free(tag_cache);
		else
			halo_custom_edition_tag_cache_decommit();
		memset(bundle, 0, sizeof(*bundle));
		return NULL;
	}
	custom_edition_sounds_swap(&bundle->sounds);
	bundle->loaded_bytes = loaded_bytes;
	bundle->open = TRUE;

	return tag_cache;
}

void custom_edition_cache_bundle_source(
	struct tag_bundle_source *source)
{
	struct custom_edition_bundle_state const *bundle = &custom_edition_cache_globals.bundle;

	csmemset(source, 0, sizeof(*source));
	if (!bundle->open)
	{
		return;
	}
	source->tag_header = bundle->tag_cache;
	source->loaded_size = (long)bundle->loaded_bytes;
	source->read = custom_edition_cache_bundle_read;
	source->context = NULL;
	source->map_name = bundle->report.identity.name;
	source->map_build = bundle->report.identity.build;

	return;
}

void custom_edition_cache_bundle_close(
	void)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;
	struct custom_edition_bundle_state *bundle = &globals->bundle;

	if (!bundle->open)
	{
		return;
	}
	custom_edition_sounds_swap(&bundle->sounds);
	custom_edition_sounds_dispose();
	custom_edition_sounds_swap(&bundle->sounds);
	custom_edition_file_set_close(&bundle->files);
	if (bundle->uses_heap && bundle->tag_cache)
		free(bundle->tag_cache);
	else if (!bundle->uses_heap && !globals->tags_loaded)
		halo_custom_edition_tag_cache_decommit();
	memset(bundle, 0, sizeof(*bundle));

	return;
}

boolean custom_edition_cache_read_raw(
	long offset,
	long size,
	void *buffer)
{
	struct custom_edition_cache_globals *globals = &custom_edition_cache_globals;
	struct custom_edition_file *file;
	uint64_t file_offset;

	if (!globals->tags_loaded || !buffer || size < 0)
		return FALSE;

	if ((unsigned long)offset >= COMBINED_OCEM_BSP_BASE && (unsigned long)offset < COMBINED_OFFSET_LIMIT)
	{
		return ocem_active_bsp_meta_read((uint32_t)offset, (uint32_t)size, buffer) != 0;
	}
	if ((unsigned long)offset >= COMBINED_TOKEN_BASE)
	{
		struct custom_edition_virtual_extent const *ext =
			custom_edition_extent_find(&globals->files, (uint32_t)offset);

		if (!ext || (uint32_t)size > ext->size)
			return FALSE;
		file = &globals->files.resource_files[ext->resource_type];
		file_offset = ext->file_offset;
	}
	else if ((unsigned long)offset >= COMBINED_DECODED_OFFSET)
	{
		return FALSE;
	}
	else
	{
		file = &globals->files.map;
		file_offset = (uint64_t)(unsigned long)offset;
	}

	if (!file->stream && !file->memory_buffer)
		return FALSE;
	if (size == 0)
		return TRUE;

	return file->source.read(file->source.context, file_offset, (uint32_t)size, buffer) != 0;
}
