/*
UPDATER.C

The desktop ports' self-updater (Linux and Windows; the Android app updates
itself in Java, port/android).

A build of the main branch made by GitHub Actions knows its build number
(HALO_BUILD_NUMBER, the workflow's run number, which names its release:
build-<number>); other builds have none and never look for updates. When
update.auto in config.toml is true (the default), the game asks GitHub for
the latest release when it starts, on a thread of its own: the game starts
meanwhile, and nothing happens if the release is not newer or cannot be
reached. If it is newer, the game asks whether to update:

- Yes: the release's build for this platform and configuration
  (halo-<platform>-<release|debug>.zip) is downloaded next to the executable
  (into update.partial/) and unpacked, its files put in place of the running
  game's (which become <name>.old, deleted at the next start), and the new
  game started; this one quits.
- No: nothing, until the next start.
- Do not ask again: after the player confirms it, update.auto = false is
  written to config.toml.

The system side (the HTTPS download, the files, starting the new game) is
update.h's: posix_update.c on Linux, win32_update.c on Windows.
*/

#include "platform.h"
#include "port_config.h"
#include "update.h"
#include "../../forge/include/forge_engine.h"

/* the release's build that this one updates to (halo-<platform>-<release|
debug>.zip); a build without one never looks for updates */
#ifndef ENABLE_AUTO_UPDATE
#define ENABLE_AUTO_UPDATE 1
#endif

#if !ENABLE_AUTO_UPDATE || defined(HALO_ANDROID) || defined(HALO_WEB)
/* (none: the Android app updates itself, the site through its service
worker) */
#elif defined(_WIN32)
#define UPDATE_PLATFORM "windows"
#elif defined(__aarch64__)
/* the 64-bit ARM build (port/linux/host) */
#define UPDATE_PLATFORM "linux-arm64"
#elif defined(__x86_64__)
/* the 64-bit x86 build (port/linux/host, as the 64-bit ARM one) */
#define UPDATE_PLATFORM "linux-x86_64"
#else
#define UPDATE_PLATFORM "linux"
#endif

#ifdef UPDATE_PLATFORM

#include "zlib_prefixed.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (given for this file by the build: tools/linux_build.py, windows_build.py) */
#ifndef HALO_BUILD_NUMBER
#define HALO_BUILD_NUMBER 1
#endif
#ifndef HALO_BUILD_FLAVOR
#define HALO_BUILD_FLAVOR "release"
#endif
#ifndef HALO_UPDATE_CHANNEL
#define HALO_UPDATE_CHANNEL "stable"
#endif

#define UPDATE_REPOSITORY "SutlabSol/OpenCE-Faber"
#define UPDATE_FALLBACK_REPOSITORY "SutlabSol/OpenCE-Faber"
#ifdef _WIN32
#define PATH_SEPARATOR "\\"
#else
#define PATH_SEPARATOR "/"
#endif
#define UPDATE_ASSET "FaberCE-" UPDATE_PLATFORM "-" HALO_BUILD_FLAVOR ".zip"
#define UPDATE_DIRECTORY "faber-update.partial"
#define UPDATE_CHECK_FILE "faber-update-check.json"
#define UPDATE_OLD_MANIFEST "faber-update-old.txt"
#define MAXIMUM_UPDATE_FILES 256
/* the most a download may be: GitHub's answer about the latest release, a
release's zip (about 30 MB) */
#define MAXIMUM_CHECK_SIZE (1024ULL * 1024)
#define MAXIMUM_UPDATE_SIZE (512ULL * 1024 * 1024)

enum
{
	_updater_idle,
	_updater_checking,
	_updater_available,
	_updater_handled,
};

static SDL_AtomicInt updater_state;
static long updater_latest_build;
static char updater_latest_tag[64];
static char updater_asset_url[512];
static char updater_active_repo[128];
/* the network version its release's notes give ("Network version: <n>",
which CI writes since it plays one other than the build before it can), 0
when they give none */
static long updater_latest_network_version;
static long updater_release_network_version;
static char updater_directory[1024];
static char updater_executable[1024];

static int updater_repo_allowed(const char *repo)
{
	const char *p;
	int slashes = 0;

	if (!repo || !repo[0])
		return 0;
	if (SDL_strncasecmp(repo, "OpenCommunityEdition/", 21) == 0)
		return 0;
	if (strstr(repo, "..") != NULL)
		return 0;
	for (p = repo; *p; p++)
	{
		if (*p == '/')
			slashes++;
		else if (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '\\')
			return 0;
	}
	return slashes == 1 && repo[0] != '/' && repo[strlen(repo) - 1] != '/';
}

static const char *get_configured_update_repo(void)
{
	const char *cfg = config_string("update.faber_repository");

	if (cfg && cfg[0])
	{
		if (updater_repo_allowed(cfg))
			return cfg;
		platform_log("update: ignoring disallowed update.faber_repository (%s); using " UPDATE_REPOSITORY, cfg);
	}
	return UPDATE_REPOSITORY;
}

static const char *get_configured_update_channel(void)
{
	const char *cfg = config_string("update.channel");
	const char *fallback = SDL_strcasecmp(HALO_UPDATE_CHANNEL, "testing") == 0 ? "testing" : "stable";

	if (cfg && cfg[0])
	{
		if (SDL_strcasecmp(cfg, "testing") == 0 ||
			SDL_strcasecmp(cfg, "prerelease") == 0 ||
			SDL_strcasecmp(cfg, "pre-release") == 0)
		{
			return "testing";
		}
		if (SDL_strcasecmp(cfg, "stable") == 0 ||
			SDL_strcasecmp(cfg, "main") == 0)
		{
			return "stable";
		}
		platform_log("update: ignoring unknown update.channel (%s); using %s", cfg, fallback);
	}
	return fallback;
}

static void ensure_parent_directories(const char *file_path)
{
	char tmp[1200];
	char *p;

	snprintf(tmp, sizeof(tmp), "%s", file_path);
	for (p = tmp + 1; *p; p++)
	{
		if (*p == '/' || *p == '\\')
		{
			char saved = *p;
			*p = '\0';
			update_make_directory(tmp);
			*p = saved;
		}
	}
}

/* ---------- paths */

static void updater_path(char *path, size_t size, const char *name)
{
	snprintf(path, size, "%s" PATH_SEPARATOR "%s", updater_directory, name);
}

static void updater_partial_path(char *path, size_t size, const char *name)
{
	snprintf(path, size, "%s" PATH_SEPARATOR UPDATE_DIRECTORY PATH_SEPARATOR "%s", updater_directory, name);
}

/* ---------- the zip file (the release's), stored or deflated entries */

static unsigned long zip_word(const unsigned char *bytes)
{
	return (unsigned long)bytes[0] | (unsigned long)bytes[1] << 8;
}

static unsigned long zip_long(const unsigned char *bytes)
{
	return zip_word(bytes) | zip_word(bytes + 2) << 16;
}

/* an entry's data, unpacked, to the file at path; why it could not be is
written to reason */
static int zip_extract_entry(SDL_IOStream *zip, unsigned long local_offset, int method,
	unsigned long packed_size, unsigned long size, unsigned long crc, const char *path,
	char *reason, size_t reason_size)
{
	unsigned char header[30];
	unsigned char input[16384], output[16384];
	SDL_IOStream *file;
	z_stream stream;
	unsigned long remaining = packed_size, written = 0, checksum = crc32(0L, Z_NULL, 0);
	int succeeded = 0, ended = 0;

	if (SDL_SeekIO(zip, (Sint64)local_offset, SDL_IO_SEEK_SET) < 0 ||
		SDL_ReadIO(zip, header, sizeof(header)) != sizeof(header) || zip_long(header) != 0x04034b50 ||
		SDL_SeekIO(zip, (Sint64)(zip_word(header + 26) + zip_word(header + 28)), SDL_IO_SEEK_CUR) < 0)
	{
		snprintf(reason, reason_size, "its header at %lu could not be read (%s)", local_offset, SDL_GetError());
		return 0;
	}
	ensure_parent_directories(path);
	file = SDL_IOFromFile(path, "wb");
	if (!file)
	{
		snprintf(reason, reason_size, "could not create %s (%s)", path, SDL_GetError());
		return 0;
	}
	memset(&stream, 0, sizeof(stream));
	if (method == 8 && inflateInit2(&stream, -MAX_WBITS) != Z_OK)
	{
		snprintf(reason, reason_size, "zlib would not start (%s)", stream.msg ? stream.msg : "no message");
		SDL_CloseIO(file);
		return 0;
	}
	for (;;)
	{
		size_t count = remaining < sizeof(input) ? remaining : sizeof(input);

		if (count && SDL_ReadIO(zip, input, count) != count)
		{
			snprintf(reason, reason_size, "the download ended %lu bytes early (%s)", remaining, SDL_GetError());
			break;
		}
		remaining -= (unsigned long)count;
		if (method == 0)
		{
			/* (no more than the entry says it holds) */
			if (count > size - written)
			{
				snprintf(reason, reason_size, "it unpacks to more than %lu bytes", size);
				break;
			}
			if (SDL_WriteIO(file, input, count) != count)
			{
				snprintf(reason, reason_size, "could not write %s after %lu bytes (%s)", path, written, SDL_GetError());
				break;
			}
			checksum = crc32(checksum, input, (uInt)count);
			written += (unsigned long)count;
		}
		else
		{
			int result = Z_OK;

			stream.next_in = input;
			stream.avail_in = (uInt)count;
			do
			{
				size_t produced;

				stream.next_out = output;
				stream.avail_out = sizeof(output);
				result = inflate(&stream, Z_NO_FLUSH);
				if (result != Z_OK && result != Z_STREAM_END)
					break;
				produced = sizeof(output) - stream.avail_out;
				/* (no more than the entry says, before it is on the disk) */
				if (written + (unsigned long)produced > size)
				{
					snprintf(reason, reason_size, "it unpacks to more than %lu bytes", size);
					result = Z_ERRNO;
					break;
				}
				if (SDL_WriteIO(file, output, produced) != produced)
				{
					snprintf(reason, reason_size, "could not write %s after %lu bytes (%s)", path, written, SDL_GetError());
					result = Z_ERRNO;
					break;
				}
				checksum = crc32(checksum, output, (uInt)produced);
				written += (unsigned long)produced;
			} while (stream.avail_out == 0 && result != Z_STREAM_END);
			if (result == Z_STREAM_END)
				ended = 1;
			else if (result != Z_OK && result != Z_BUF_ERROR)
			{
				if (result != Z_ERRNO)
				{
					snprintf(reason, reason_size, "zlib stopped with %d after %lu of %lu bytes (%s)", result, written, size,
						stream.msg ? stream.msg : "no message");
				}
				break;
			}
		}
		/* (all of the input unpacked is enough, as the size and the CRC are
		checked: the game's zlib 1.1, used here before, could want a byte past
		the end of a raw stream before it said the stream had ended) */
		if (ended || !remaining)
		{
			if (written != size)
				snprintf(reason, reason_size, "it unpacked to %lu bytes, not %lu", written, size);
			else if (checksum != crc)
				snprintf(reason, reason_size, "its CRC is %08lx, not %08lx", checksum, crc);
			else
				succeeded = 1;
			break;
		}
	}
	if (method == 8)
		inflateEnd(&stream);
	if (!SDL_CloseIO(file) && succeeded)
	{
		snprintf(reason, reason_size, "could not finish writing %s (%s)", path, SDL_GetError());
		succeeded = 0;
	}
	return succeeded;
}

static int updater_str_has_prefix_ci(const char *s, const char *prefix)
{
	size_t plen = strlen(prefix);

	return SDL_strncasecmp(s, prefix, plen) == 0;
}

static int updater_contains_ci(const char *haystack, const char *needle)
{
	size_t nlen = strlen(needle);
	size_t i;

	if (!nlen)
		return 1;
	for (i = 0; haystack[i]; i++)
	{
		if (SDL_strncasecmp(haystack + i, needle, nlen) == 0)
			return 1;
	}
	return 0;
}

/* whether an entry's name is one of a release's files, which are all at the
zip's top, named with letters, digits and . _ + - (a folder, or a name that
could leave faber-update.partial/ or mean something else to the system, is not) */
static int zip_name_allowed(const char *name)
{
	const char *c;
	size_t len;

	if (!name || !*name || *name == '.' || *name == '/' || *name == '\\')
		return 0;
	len = strlen(name);
	if (name[len - 1] == '/' || name[len - 1] == '\\')
		return 0;
	if (strstr(name, "..") != NULL || strchr(name, '\\') != NULL)
		return 0;
	/* Never overwrite stock OpenCE executables, user configs, or player data/caches */
	if (SDL_strcasecmp(name, "halo.exe") == 0 ||
		SDL_strcasecmp(name, "halo.pdb") == 0 ||
		SDL_strcasecmp(name, "OpenCE.exe") == 0 ||
		SDL_strcasecmp(name, "OpenCE.pdb") == 0 ||
		SDL_strcasecmp(name, "config.toml") == 0 ||
		SDL_strcasecmp(name, "init.txt") == 0 ||
		SDL_strcasecmp(name, "Faber_data/device_identity.txt") == 0 ||
		updater_str_has_prefix_ci(name, "maps/") ||
		updater_str_has_prefix_ci(name, "custom_maps/") ||
		updater_str_has_prefix_ci(name, "mcc_maps/") ||
		updater_str_has_prefix_ci(name, "saves/") ||
		updater_str_has_prefix_ci(name, "replays/") ||
		updater_str_has_prefix_ci(name, "mods/") ||
		updater_str_has_prefix_ci(name, "Faber_data/saves/") ||
		updater_str_has_prefix_ci(name, "Faber_data/cached_tags/xbox_cache/") ||
		updater_str_has_prefix_ci(name, "Faber_data/cached_tags/xbox_pack.") ||
		updater_str_has_prefix_ci(name, "Faber_data/custom_tags/") ||
		updater_str_has_prefix_ci(name, "Faber_data/custom_bmp/") ||
		updater_str_has_prefix_ci(name, "Faber_data/themes/") ||
		updater_str_has_prefix_ci(name, "Faber_data/cosmetics/") ||
		updater_str_has_prefix_ci(name, "Faber_data/webview_cache/") ||
		updater_str_has_prefix_ci(name, "Faber_data/hologram_cache/") ||
		updater_str_has_prefix_ci(name, "spv3/"))
	{
		return 0;
	}
	for (c = name; *c; c++)
	{
		if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '.' ||
			*c == '_' || *c == '+' || *c == '-' || *c == ' ' || *c == '/'))
		{
			return 0;
		}
	}
	return 1;
}

static int updater_zip_has_faber_exe(char names[][256], int name_count)
{
#ifdef _WIN32
	int i;

	for (i = 0; i < name_count; i++)
	{
		if (SDL_strcasecmp(names[i], "FaberCE.exe") == 0)
			return 1;
	}
	return 0;
#else
	(void)names;
	(void)name_count;
	return 1;
#endif
}

/* the zip's files (a flat folder) into update.partial/, their names in names */
static int zip_extract(SDL_IOStream *zip, char names[][256], int *name_count, char *error, size_t error_size)
{
	unsigned char tail[65536 + 22];
	Sint64 size;
	size_t tail_size, index;
	unsigned long entries = 0, directory_offset = 0, entry;
	int found = 0, succeeded = 0;

	*name_count = 0;
	/* the end of the central directory, in the last 64 KB */
	size = SDL_GetIOSize(zip);
	tail_size = size < (Sint64)sizeof(tail) ? (size_t)size : sizeof(tail);
	if (size < 22 || SDL_SeekIO(zip, size - (Sint64)tail_size, SDL_IO_SEEK_SET) < 0 ||
		SDL_ReadIO(zip, tail, tail_size) != tail_size)
	{
		goto done;
	}
	for (index = tail_size - 22 + 1; index-- > 0;)
	{
		if (zip_long(tail + index) == 0x06054b50)
		{
			entries = zip_word(tail + index + 10);
			directory_offset = zip_long(tail + index + 16);
			found = 1;
			break;
		}
	}
	if (!found || SDL_SeekIO(zip, (Sint64)directory_offset, SDL_IO_SEEK_SET) < 0)
		goto done;
	for (entry = 0; entry < entries; entry++)
	{
		unsigned char header[46];
		char name[256];
		unsigned long name_length, extra_length, comment_length;
		Sint64 next;
		char path[1200];
		char reason[512] = "";

		if (SDL_ReadIO(zip, header, sizeof(header)) != sizeof(header) || zip_long(header) != 0x02014b50)
			goto done;
		name_length = zip_word(header + 28);
		extra_length = zip_word(header + 30);
		comment_length = zip_word(header + 32);
		if (name_length >= sizeof(name) || SDL_ReadIO(zip, name, name_length) != name_length)
			goto done;
		name[name_length] = 0;
		next = SDL_TellIO(zip) + (Sint64)(extra_length + comment_length);
		/* (a folder, or a name that would leave the game's folder, is left
		out: the release's files are all at its top) */
		if (memchr(name, 0, name_length))
			goto done;
		if (!zip_name_allowed(name))
		{
			if (name_length && name[name_length - 1] != '/')
				platform_log("update: left out %s (not one of a release's names)", name);
		}
		/* port: a release with more files than this build can install is refused, not installed in part (the
		files past the limit were left out, and the update still counted as done) */
		else if (*name_count >= MAXIMUM_UPDATE_FILES)
		{
			snprintf(error, error_size, "the download has more files than this build can install (%d)",
				MAXIMUM_UPDATE_FILES);
			goto done;
		}
		else
		{
			int method = (int)zip_word(header + 10);

			if (method != 0 && method != 8)
			{
				snprintf(error, error_size, "the download packs %s in a way this build cannot read", name);
				goto done;
			}
			updater_partial_path(path, sizeof(path), name);
			if (!zip_extract_entry(zip, zip_long(header + 42), method, zip_long(header + 20), zip_long(header + 24),
				zip_long(header + 16), path, reason, sizeof(reason)))
			{
				snprintf(error, error_size, "could not unpack %s: %s", name, reason);
				goto done;
			}
			snprintf(names[*name_count], 256, "%s", name);
			(*name_count)++;
		}
		if (SDL_SeekIO(zip, next, SDL_IO_SEEK_SET) < 0)
			goto done;
	}
	succeeded = *name_count > 0;

done:
	if (!succeeded && !error[0])
		snprintf(error, error_size, "the download is not a zip file this build can read");
	return succeeded;
}

/* ---------- checking */

static long parse_release_version_number(const char *tag_str)
{
	const char *p = tag_str;
	char *endptr = NULL;
	long major = 0;
	long minor = 0;
	long patch = 0;

	if (!tag_str || !tag_str[0] || !strncmp(tag_str, "build-", 6))
		return 0;
	if (*p == 'v' || *p == 'V')
		p++;
	if (*p < '0' || *p > '9')
		return 0;
	major = strtol(p, &endptr, 10);
	if (endptr == p || major < 0 || major > 9999 || *endptr != '.')
		return 0;
	p = endptr + 1;
	if (*p < '0' || *p > '9')
		return 0;
	minor = strtol(p, &endptr, 10);
	if (endptr == p || minor < 0 || minor > 99)
		return 0;
	if (*endptr == '.')
	{
		p = endptr + 1;
		if (*p < '0' || *p > '9')
			return 0;
		patch = strtol(p, &endptr, 10);
		if (endptr == p || patch < 0 || patch > 99)
			return 0;
	}
	if (*endptr != '\0')
	{
		if (!((*endptr == '-' || *endptr == '+') && endptr[1] != '\0'))
			return 0;
	}
	return major * 10000L + minor * 100L + patch;
}

static const char *updater_find_bounded(const char *start, const char *end, const char *needle)
{
	size_t nlen;
	const char *p;

	if (!start || !end || !needle || end < start)
		return NULL;
	nlen = strlen(needle);
	if (nlen == 0)
		return start;
	if ((size_t)(end - start) < nlen)
		return NULL;
	for (p = start; p <= end - nlen; p++)
	{
		if (*p == *needle && memcmp(p, needle, nlen) == 0)
			return p;
	}
	return NULL;
}

static int updater_select_asset_url_n(const char *json, size_t json_len, char *out_url, size_t out_size)
{
	const char *dl;
	const char *end;
	int best_score = 0;

	if (!json || !out_url || !out_size)
		return 0;
	out_url[0] = '\0';
	dl = json;
	end = json + json_len;
	while ((dl = updater_find_bounded(dl, end, "\"browser_download_url\"")) != NULL)
	{
		const char *search = dl + 22;
		const char *q1 = search < end ? memchr(search, '"', (size_t)(end - search)) : NULL;
		const char *q2 = (q1 && q1 + 1 < end) ? memchr(q1 + 1, '"', (size_t)(end - (q1 + 1))) : NULL;

		if (!q1 || !q2)
			break;
		{
			size_t ulen = (size_t)(q2 - (q1 + 1));

			if (ulen > 4 && ulen < out_size && SDL_strncasecmp(q2 - 4, ".zip", 4) == 0)
			{
				char cand[512];
				const char *slash;
				const char *fname;
				int score = 0;

				memcpy(cand, q1 + 1, ulen);
				cand[ulen] = '\0';
				slash = strrchr(cand, '/');
				fname = slash ? slash + 1 : cand;
				if (!updater_contains_ci(fname, "-symbols") &&
					!updater_contains_ci(fname, "symbols.zip") &&
					!(strcmp(HALO_BUILD_FLAVOR, "release") == 0 && updater_contains_ci(fname, "-debug")))
				{
					if (SDL_strcasecmp(fname, UPDATE_ASSET) == 0)
						score = 3;
					else if (updater_contains_ci(fname, "FaberCE") && updater_contains_ci(fname, UPDATE_PLATFORM))
						score = 2;
					else if (updater_contains_ci(fname, "Faber") && updater_contains_ci(fname, UPDATE_PLATFORM))
						score = 1;
				}
				if (score > best_score)
				{
					snprintf(out_url, out_size, "%s", cand);
					best_score = score;
					if (best_score == 3)
						break;
				}
			}
		}
		dl = q2 + 1;
	}
	return best_score > 0;
}

#if defined(__GNUC__) || defined(__clang__)
__attribute__((unused))
#endif
static int updater_select_asset_url(const char *json, char *out_url, size_t out_size)
{
	if (!json)
		return 0;
	return updater_select_asset_url_n(json, strlen(json), out_url, out_size);
}

static const char *json_skip_ws(const char *p, const char *end)
{
	while (p && p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n'))
		p++;
	return p;
}

static const char *json_skip_string(const char *p, const char *end)
{
	if (!p || p >= end || *p != '"')
		return NULL;
	p++;
	while (p < end)
	{
		if (*p == '\\')
		{
			p += 2;
			continue;
		}
		if (*p == '"')
			return p + 1;
		p++;
	}
	return NULL;
}

static const char *json_skip_value(const char *p, const char *end)
{
	int depth = 0;

	p = json_skip_ws(p, end);
	if (!p || p >= end)
		return NULL;
	if (*p == '"')
		return json_skip_string(p, end);
	if (*p == '{' || *p == '[')
	{
		while (p < end)
		{
			if (*p == '"')
			{
				p = json_skip_string(p, end);
				if (!p)
					return NULL;
				continue;
			}
			if (*p == '{' || *p == '[')
				depth++;
			else if (*p == '}' || *p == ']')
			{
				depth--;
				if (depth == 0)
					return p + 1;
			}
			p++;
		}
		return NULL;
	}
	while (p < end && *p != ',' && *p != '}' && *p != ']' &&
		*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n')
	{
		p++;
	}
	return p;
}

static int updater_extract_release_fields(const char *obj_start, const char *obj_end,
	char *out_tag, size_t tag_size, int *out_draft, int *out_prerelease,
	char *out_asset_url, size_t asset_url_size, long *out_net_ver)
{
	const char *p;

	if (out_tag && tag_size)
		out_tag[0] = '\0';
	if (out_draft)
		*out_draft = 0;
	if (out_prerelease)
		*out_prerelease = 0;
	if (out_asset_url && asset_url_size)
		out_asset_url[0] = '\0';
	if (out_net_ver)
		*out_net_ver = 0;
	if (!obj_start || !obj_end || obj_start >= obj_end)
		return 0;

	p = json_skip_ws(obj_start, obj_end);
	if (!p || p >= obj_end || *p != '{')
		return 0;
	p++;
	while (p < obj_end)
	{
		const char *key_start;
		const char *key_end;
		size_t key_len;
		const char *val_start;
		const char *val_end;

		p = json_skip_ws(p, obj_end);
		if (!p || p >= obj_end)
			break;
		if (*p == '}')
			return 1;
		if (*p == ',')
		{
			p++;
			continue;
		}
		if (*p != '"')
			return 0;
		key_start = p + 1;
		p = json_skip_string(p, obj_end);
		if (!p)
			return 0;
		key_end = p - 1;
		key_len = (size_t)(key_end - key_start);

		p = json_skip_ws(p, obj_end);
		if (!p || p >= obj_end || *p != ':')
			return 0;
		p++;
		val_start = json_skip_ws(p, obj_end);
		val_end = json_skip_value(val_start, obj_end);
		if (!val_start || !val_end)
			return 0;

		if (key_len == 8 && memcmp(key_start, "tag_name", 8) == 0 &&
			val_end - val_start >= 2 && *val_start == '"' && out_tag && tag_size)
		{
			size_t tlen = (size_t)((val_end - 1) - (val_start + 1));

			if (tlen >= tag_size)
				tlen = tag_size - 1;
			memcpy(out_tag, val_start + 1, tlen);
			out_tag[tlen] = '\0';
		}
		else if (key_len == 5 && memcmp(key_start, "draft", 5) == 0 && out_draft)
		{
			if ((size_t)(val_end - val_start) == 4 && memcmp(val_start, "true", 4) == 0)
				*out_draft = 1;
		}
		else if (key_len == 10 && memcmp(key_start, "prerelease", 10) == 0 && out_prerelease)
		{
			if ((size_t)(val_end - val_start) == 4 && memcmp(val_start, "true", 4) == 0)
				*out_prerelease = 1;
		}
		else if (key_len == 6 && memcmp(key_start, "assets", 6) == 0 &&
			val_start < val_end && *val_start == '[' && out_asset_url && asset_url_size)
		{
			updater_select_asset_url_n(val_start, (size_t)(val_end - val_start), out_asset_url, asset_url_size);
		}
		else if (key_len == 4 && memcmp(key_start, "body", 4) == 0 && out_net_ver)
		{
			const char *network = updater_find_bounded(val_start, val_end, "Network version: ");

			if (network)
			{
				const char *np = network + 17;
				long nv = 0;

				while (np < val_end && *np >= '0' && *np <= '9')
				{
					nv = nv * 10L + (long)(*np - '0');
					np++;
				}
				*out_net_ver = nv;
			}
		}

		p = val_end;
	}
	return 0;
}

static long updater_parse_release_json(const char *json, int allow_prerelease,
	char *out_tag, size_t tag_size, char *out_asset_url, size_t asset_url_size, long *out_net_ver)
{
	/* Match ASCII open curly brace by hex code so naive brace-matching tools never drift. */
	const char lbrace = 0x7B;
	const char *p;
	const char *end;
	long best_build = 0;
	int best_prerelease = 1;

	if (out_tag && tag_size)
		out_tag[0] = '\0';
	if (out_asset_url && asset_url_size)
		out_asset_url[0] = '\0';
	if (out_net_ver)
		*out_net_ver = 0;
	if (!json)
		return 0;

	end = json + strlen(json);
	p = json_skip_ws(json, end);
	if (!p || p >= end)
		return 0;

	if (*p == lbrace)
	{
		const char *obj_end = json_skip_value(p, end);
		char tag[64];
		char asset[512];
		int draft = 0;
		int prerelease = 0;
		long net_ver = 0;
		long build;

		if (!obj_end)
			return 0;
		if (!updater_extract_release_fields(p, obj_end, tag, sizeof(tag), &draft, &prerelease,
			asset, sizeof(asset), &net_ver))
		{
			return 0;
		}
		if (draft || (prerelease && !allow_prerelease))
			return 0;
		build = parse_release_version_number(tag);
		if (build <= 0 || !asset[0])
		{
			if (build > 0 && !asset[0])
				platform_log("update: release %s has no matching FaberCE asset; ignoring", tag);
			return 0;
		}
		if (out_tag && tag_size)
			snprintf(out_tag, tag_size, "%s", tag);
		if (out_asset_url && asset_url_size)
			snprintf(out_asset_url, asset_url_size, "%s", asset);
		if (out_net_ver)
			*out_net_ver = net_ver;
		return build;
	}

	if (*p != '[')
		return 0;
	p++;
	while (p < end)
	{
		p = json_skip_ws(p, end);
		if (!p || p >= end || *p == ']')
			break;
		if (*p == ',')
		{
			p++;
			continue;
		}
		if (*p == lbrace)
		{
			const char *obj_end = json_skip_value(p, end);
			char tag[64];
			char asset[512];
			int draft = 0;
			int prerelease = 0;
			long net_ver = 0;
			long build;

			if (!obj_end)
				break;
			if (updater_extract_release_fields(p, obj_end, tag, sizeof(tag), &draft, &prerelease,
				asset, sizeof(asset), &net_ver))
			{
				build = (!draft && (!prerelease || allow_prerelease)) ? parse_release_version_number(tag) : 0;
				if (build > 0 && !asset[0])
				{
					platform_log("update: release %s has no matching FaberCE asset; ignoring", tag);
					build = 0;
				}
				if (build > 0 && (build > best_build || (build == best_build && best_prerelease && !prerelease)))
				{
					best_build = build;
					best_prerelease = prerelease;
					if (out_tag && tag_size)
						snprintf(out_tag, tag_size, "%s", tag);
					if (out_asset_url && asset_url_size)
						snprintf(out_asset_url, asset_url_size, "%s", asset);
					if (out_net_ver)
						*out_net_ver = net_ver;
				}
			}
			p = obj_end;
		}
		else
		{
			p = json_skip_value(p, end);
			if (!p)
				break;
		}
	}
	return best_build;
}

static int updater_local_build_number(void)
{
#ifdef FORGE_VERSION_STRING
	long parsed = parse_release_version_number(FORGE_VERSION_STRING);
	if (parsed > 0)
		return (int)parsed;
#endif
	return (int)HALO_BUILD_NUMBER;
}

/* the build number of GitHub's latest release, 0 if there is none */
static long updater_latest_release(void)
{
	char path[1200];
	char api_url[512];
	char error[512] = "";
	size_t size = 0;
	char *text;
	const char *repo = get_configured_update_repo();
	const char *channel = get_configured_update_channel();
	int allow_prerelease = SDL_strcasecmp(channel, "testing") == 0;
	const char *endpoint = allow_prerelease ? "releases?per_page=15" : "releases/latest";
	long build = 0;

	updater_path(path, sizeof(path), UPDATE_CHECK_FILE);
	snprintf(api_url, sizeof(api_url), "https://api.github.com/repos/%s/%s", repo, endpoint);
	snprintf(updater_active_repo, sizeof(updater_active_repo), "%s", repo);
	platform_log("update: checking %s (channel: %s)", repo, channel);
	if (!update_download(api_url, path, MAXIMUM_CHECK_SIZE, NULL, NULL, error, sizeof(error)))
	{
		if (strcmp(repo, UPDATE_FALLBACK_REPOSITORY) != 0)
		{
			error[0] = '\0';
			snprintf(api_url, sizeof(api_url), "https://api.github.com/repos/%s/%s", UPDATE_FALLBACK_REPOSITORY, endpoint);
			snprintf(updater_active_repo, sizeof(updater_active_repo), "%s", UPDATE_FALLBACK_REPOSITORY);
			if (!update_download(api_url, path, MAXIMUM_CHECK_SIZE, NULL, NULL, error, sizeof(error)))
			{
				platform_log("update: could not check for a new version: %s", error);
				return 0;
			}
		}
		else
		{
			platform_log("update: could not check for a new version: %s", error);
			return 0;
		}
	}
	text = SDL_LoadFile(path, &size);
	update_delete_file(path);
	if (!text)
		return 0;
	build = updater_parse_release_json(text, allow_prerelease,
		updater_latest_tag, sizeof(updater_latest_tag),
		updater_asset_url, sizeof(updater_asset_url),
		&updater_release_network_version);
	SDL_free(text);
	return build;
}

static int SDLCALL updater_check_thread(void *context)
{
	long latest = updater_latest_release();
	int local_build = updater_local_build_number();

	(void)context;
	if (latest > (long)local_build)
	{
		platform_log("update: build %ld is available (this is build %d)", latest, local_build);
		updater_latest_build = latest;
		updater_latest_network_version = updater_release_network_version;
		SDL_SetAtomicInt(&updater_state, _updater_available);
	}
	else
	{
		if (latest)
			platform_log("update: this is the latest build (%d)", local_build);
		SDL_SetAtomicInt(&updater_state, _updater_handled);
	}
	return 0;
}

/* ---------- updating */

struct updater_download
{
	SDL_Mutex *lock;
	char url[512];
	char zip_path[1200];
	unsigned long long received, total;
	int finished, succeeded;
	char error[512];
};

static void updater_download_progress(void *context, unsigned long long received, unsigned long long total)
{
	struct updater_download *download = context;

	SDL_LockMutex(download->lock);
	download->received = received;
	download->total = total;
	SDL_UnlockMutex(download->lock);
}

static int SDLCALL updater_download_thread(void *context)
{
	struct updater_download *download = context;
	char error[512] = "";
	int succeeded = update_download(download->url, download->zip_path, MAXIMUM_UPDATE_SIZE, updater_download_progress,
		download, error, sizeof(error));

	SDL_LockMutex(download->lock);
	download->succeeded = succeeded;
	snprintf(download->error, sizeof(download->error), "%s", error);
	download->finished = 1;
	SDL_UnlockMutex(download->lock);
	return 0;
}

/* downloads the release's zip, showing how far it has got in a window of its
own (drawn in software, clear of the game's OpenGL); 1 when it is there */
static int updater_download_zip(const char *zip_path, char *error, size_t error_size)
{
	static struct updater_download download;
	SDL_Window *window;
	SDL_Renderer *renderer = NULL;
	SDL_Thread *thread;
	int finished = 0;

	memset(&download, 0, sizeof(download));
	download.lock = SDL_CreateMutex();
	if (updater_asset_url[0])
	{
		snprintf(download.url, sizeof(download.url), "%s", updater_asset_url);
	}
	else
	{
		snprintf(download.url, sizeof(download.url),
			"https://github.com/%s/releases/download/%s/" UPDATE_ASSET,
			updater_active_repo[0] ? updater_active_repo : UPDATE_REPOSITORY,
			updater_latest_tag[0] ? updater_latest_tag : "latest");
	}
	snprintf(download.zip_path, sizeof(download.zip_path), "%s", zip_path);
	thread = SDL_CreateThread(updater_download_thread, "update download", &download);
	if (!thread)
	{
		SDL_DestroyMutex(download.lock);
		snprintf(error, error_size, "could not start the download");
		return 0;
	}
	window = SDL_CreateWindow("FaberCE", 640, 150, 0);
	if (window)
		renderer = SDL_CreateRenderer(window, SDL_SOFTWARE_RENDERER);
	while (!finished)
	{
		SDL_Event event;
		unsigned long long received, total;

		/* (the game's own events wait: its window is not drawn meanwhile) */
		while (SDL_PollEvent(&event))
		{
		}
		SDL_LockMutex(download.lock);
		finished = download.finished;
		received = download.received;
		total = download.total;
		SDL_UnlockMutex(download.lock);
		if (renderer)
		{
			char line[160];
			SDL_FRect bar = { 20.0f, 100.0f, 600.0f, 24.0f };
			float fraction = total ? (float)((double)received / (double)total) : 0.0f;

			SDL_SetRenderDrawColor(renderer, 12, 16, 20, 255);
			SDL_RenderClear(renderer);
			SDL_SetRenderDrawColor(renderer, 230, 230, 230, 255);
			SDL_SetRenderScale(renderer, 2.0f, 2.0f);
			SDL_RenderDebugText(renderer, 10.0f, 10.0f, "Downloading the new version...");
			SDL_SetRenderScale(renderer, 1.0f, 1.0f);
			snprintf(line, sizeof(line), "build %ld  (%llu of %llu MB)", updater_latest_build, received >> 20,
				total >> 20);
			SDL_RenderDebugText(renderer, 20.0f, 70.0f, line);
			SDL_SetRenderDrawColor(renderer, 60, 66, 72, 255);
			SDL_RenderFillRect(renderer, &bar);
			bar.w *= fraction;
			SDL_SetRenderDrawColor(renderer, 90, 160, 90, 255);
			SDL_RenderFillRect(renderer, &bar);
			SDL_RenderPresent(renderer);
		}
		SDL_Delay(16);
	}
	SDL_WaitThread(thread, NULL);
	if (renderer)
		SDL_DestroyRenderer(renderer);
	if (window)
		SDL_DestroyWindow(window);
	SDL_DestroyMutex(download.lock);
	if (!download.succeeded)
		snprintf(error, error_size, "%s", download.error);
	return download.succeeded;
}

/* the downloaded zip, read once and unpacked from that copy; the zip is
deleted either way */
static int updater_unpack(const char *zip_path, char names[][256], int *name_count, char *error, size_t error_size)
{
	size_t zip_size = 0;
	unsigned char *zip = SDL_LoadFile(zip_path, &zip_size);
	SDL_IOStream *stream;
	int succeeded = 0;

	update_delete_file(zip_path);
	if (!zip || zip_size > MAXIMUM_UPDATE_SIZE)
	{
		snprintf(error, error_size, "could not read the download");
		goto done;
	}
	stream = SDL_IOFromConstMem(zip, zip_size);
	if (!stream)
	{
		snprintf(error, error_size, "could not read the download");
		goto done;
	}
	succeeded = zip_extract(stream, names, name_count, error, error_size);
	SDL_CloseIO(stream);

done:
	SDL_free(zip);
	return succeeded;
}

/* the first count of the new files, already in place, taken back out (to
the update folder) and the old ones (<name>.old) put back, the last first:
the install as it was before the update. A new file that had no old one is
deleted */
static void updater_put_back(char names[][256], int count)
{
	int index, failures = 0;

	for (index = count - 1; index >= 0; index--)
	{
		char path[1200], new_path[1200], old_path[1300];

		updater_path(path, sizeof(path), names[index]);
		updater_partial_path(new_path, sizeof(new_path), names[index]);
		snprintf(old_path, sizeof(old_path), "%s.old", path);
		if (SDL_GetPathInfo(old_path, NULL))
		{
			if (!update_replace_file(path, old_path, new_path))
			{
				platform_log("update: could not put back %s", names[index]);
				failures++;
			}
		}
		else
		{
			update_delete_file(path);
		}
	}
	if (failures)
		platform_log("update: %d of %d replaced files could not be put back", failures, count);
	else
		platform_log("update: the %d replaced files put back: the install is as it was", count);
}

/* the new files in place of the old ones, each old one kept as <name>.old;
if one cannot be, the ones before it put back as they were, and 0 */
static int updater_replace_files(char names[][256], int name_count, char *error, size_t error_size)
{
	int index;

	for (index = 0; index < name_count; index++)
	{
		char path[1200], new_path[1200], old_path[1300];

		updater_path(path, sizeof(path), names[index]);
		updater_partial_path(new_path, sizeof(new_path), names[index]);
		snprintf(old_path, sizeof(old_path), "%s.old", path);
		ensure_parent_directories(path);
		if (!update_replace_file(path, new_path, old_path))
		{
			/* (that one is as it was: update_replace_file) */
			snprintf(error, error_size, "could not replace %s", path);
			if (index > 0)
				updater_put_back(names, index);
			return 0;
		}
	}
	return 1;
}

static void updater_clean_partial_tree(char names[][256], int name_count)
{
	char path[1200];
	int i;

	for (i = 0; i < name_count; i++)
	{
		updater_partial_path(path, sizeof(path), names[i]);
		update_delete_file(path);
	}
	for (i = 0; i < name_count; i++)
	{
		char rel[256];
		char *slash;

		snprintf(rel, sizeof(rel), "%s", names[i]);
		while ((slash = strrchr(rel, '/')) != NULL)
		{
			*slash = '\0';
			updater_partial_path(path, sizeof(path), rel);
			update_delete_file(path);
		}
	}
	updater_path(path, sizeof(path), UPDATE_DIRECTORY);
	update_delete_file(path);
}

static void updater_record_old_files(char names[][256], int name_count)
{
	char manifest_path[1200];
	SDL_IOStream *file;
	int i;

	updater_path(manifest_path, sizeof(manifest_path), UPDATE_OLD_MANIFEST);
	file = SDL_IOFromFile(manifest_path, "wb");
	if (!file)
		return;
	for (i = 0; i < name_count; i++)
	{
		SDL_WriteIO(file, names[i], strlen(names[i]));
		SDL_WriteIO(file, "\n", 1);
	}
	SDL_CloseIO(file);
}

/* downloads, unpacks and puts in place the new build, and starts it; returns
only if something failed */
static void updater_update(void)
{
	char names[MAXIMUM_UPDATE_FILES][256];
	char zip_path[1200], partial[1200], error[512] = "";
	int name_count = 0;

	updater_path(partial, sizeof(partial), UPDATE_DIRECTORY);
	updater_partial_path(zip_path, sizeof(zip_path), UPDATE_ASSET);
	platform_log("update: downloading build %ld (" UPDATE_ASSET ")", updater_latest_build);
	if (!update_make_directory(partial))
	{
		snprintf(error, sizeof(error), "could not make %s (is the game's folder read-only?)", partial);
	}
	else if (updater_download_zip(zip_path, error, sizeof(error)) &&
		updater_unpack(zip_path, names, &name_count, error, sizeof(error)))
	{
		if (!updater_zip_has_faber_exe(names, name_count))
		{
			updater_clean_partial_tree(names, name_count);
			snprintf(error, sizeof(error), "the download does not contain FaberCE.exe (refusing non-Faber archive)");
		}
		else if (updater_replace_files(names, name_count, error, sizeof(error)))
		{
			char faber_exe[1200];
			const char *launch_exe = updater_executable;

			updater_record_old_files(names, name_count);
			updater_clean_partial_tree(names, name_count);
			updater_path(faber_exe, sizeof(faber_exe), "FaberCE.exe");
			if (SDL_GetPathInfo(faber_exe, NULL))
				launch_exe = faber_exe;
			platform_log("update: starting build %ld (%s)", updater_latest_build, launch_exe);
			if (update_launch(launch_exe))
				exit(EXIT_SUCCESS);
			snprintf(error, sizeof(error), "the new version is in place, but could not be started: start it again");
		}
		else
		{
			updater_clean_partial_tree(names, name_count);
		}
	}
	platform_log("update: failed: %s", error);
	{
		char message[800];

		snprintf(message, sizeof(message), "The update failed:\n\n%s", error);
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "FaberCE", message, NULL);
	}
}

/* the files a previous update left behind, and the notice of extract-xiso,
which releases carried until the disc image readers were written again */
static void updater_clean_up(void)
{
	static const char *const names[] =
	{
		"FaberCE.exe.old", "OpenCE - Faber.exe.old", "OpenCE - Genesis.exe.old",
		"halo.old", "halo.exe.old", "SDL3.dll.old", "FaberOnlineLite.dll.old", "libSDL3.so.0.old",
		"SDL3-LICENSE.txt.old", "extract-xiso-LICENSE.txt.old", "mbedtls-LICENSE.txt.old",
		"LICENSE.txt.old", "extract-xiso-LICENSE.txt",
	};
	static const char *const partial_dirs[] =
	{
		"Faber_data/ui",
		"Faber_data/cached_tags/markers",
		"Faber_data/cached_tags",
		"Faber_data/custom_tags",
		"Faber_data",
		"gametypes",
	};
	char manifest_path[1200];
	char path[1200];
	char old_path[1300];
	size_t manifest_size = 0;
	char *manifest;
	size_t index;

	updater_path(manifest_path, sizeof(manifest_path), UPDATE_OLD_MANIFEST);
	manifest = SDL_LoadFile(manifest_path, &manifest_size);
	if (manifest)
	{
		char *line = manifest;

		while (line && *line)
		{
			char *nl = strchr(line, '\n');

			if (nl)
				*nl = '\0';
			if (line[0] && line[0] != '/' && line[0] != '\\' && strstr(line, "..") == NULL && strlen(line) < 256)
			{
				updater_path(path, sizeof(path), line);
				snprintf(old_path, sizeof(old_path), "%s.old", path);
				update_delete_file(old_path);
			}
			line = nl ? nl + 1 : NULL;
		}
		SDL_free(manifest);
		update_delete_file(manifest_path);
	}
	for (index = 0; index < sizeof(names) / sizeof(*names); index++)
	{
		updater_path(path, sizeof(path), names[index]);
		update_delete_file(path);
	}
	updater_path(path, sizeof(path), UPDATE_CHECK_FILE);
	update_delete_file(path);
	updater_partial_path(path, sizeof(path), UPDATE_ASSET);
	update_delete_file(path);
	for (index = 0; index < sizeof(partial_dirs) / sizeof(*partial_dirs); index++)
	{
		updater_partial_path(path, sizeof(path), partial_dirs[index]);
		update_delete_file(path);
	}
	updater_path(path, sizeof(path), UPDATE_DIRECTORY);
	update_delete_file(path);
}

/* ---------- the game's */

static int updater_disabled_by_env(void)
{
	char const *v = getenv("HALO_DISABLE_SELF_UPDATE");

	if (!v || !v[0])
		return 0;
	return strcmp(v, "1") == 0 || strcmp(v, "true") == 0 || strcmp(v, "TRUE") == 0;
}

/* at start-up (sdl_platform.c): looks for a new version, in the background */
void updater_start(void)
{
	char *slash;

	if (updater_disabled_by_env())
	{
		platform_log("update: not looked for: disabled by HALO_DISABLE_SELF_UPDATE");
		return;
	}

	if (!update_executable_path(updater_executable, sizeof(updater_executable)))
		return;
	snprintf(updater_directory, sizeof(updater_directory), "%s", updater_executable);
	slash = strrchr(updater_directory, PATH_SEPARATOR[0]);
	if (!slash)
		return;
	*slash = 0;
	updater_clean_up();
	/* (not for builds without a number, the player's no, or runs nobody is
	watching, but for a test with its answer) */
	if (updater_local_build_number() <= 0)
	{
		platform_log("update: not looked for: only the builds CI numbers update themselves (this one has no "
			"number)");
		return;
	}
	if (!config_boolean("update.auto"))
	{
		platform_log("update: not looked for: update.auto is false");
		return;
	}
	if (!config_string("debug.update_answer")[0] && (config_boolean("debug.hidden_window") ||
		config_real("debug.exit_after") > 0.0 || config_string("debug.network_test")[0]))
	{
		return;
	}
	SDL_SetAtomicInt(&updater_state, _updater_checking);
	{
		SDL_Thread *thread = SDL_CreateThread(updater_check_thread, "update check", NULL);

		if (thread)
			SDL_DetachThread(thread);
		else
			SDL_SetAtomicInt(&updater_state, _updater_handled);
	}
}

/* (the builds with a dedicated server alone: server_mode.h's HALO_SERVER_BUILD,
which the PS5's guest is not) */
#if HALO_SERVER_BUILD
/* ---------- a dedicated server's (server.auto_update: server_director.c) */

/* looks for a new version on a thread of its own, unless a look is under
way (update.auto and the tests' rules are not asked: the setting is the
operator's): 0 if it cannot be looked for (a build without a number) */
int updater_server_check(void)
{
	char *slash;

	if (updater_disabled_by_env())
		return 0;

	if (HALO_BUILD_NUMBER <= 0)
		return 0;
	if (!updater_directory[0])
	{
		if (!update_executable_path(updater_executable, sizeof(updater_executable)))
			return 0;
		snprintf(updater_directory, sizeof(updater_directory), "%s", updater_executable);
		slash = strrchr(updater_directory, PATH_SEPARATOR[0]);
		if (!slash)
		{
			updater_directory[0] = 0;
			return 0;
		}
		*slash = 0;
		updater_clean_up();
	}
	if (SDL_GetAtomicInt(&updater_state) == _updater_checking)
		return 1;
	SDL_SetAtomicInt(&updater_state, _updater_checking);
	{
		SDL_Thread *thread = SDL_CreateThread(updater_check_thread, "update check", NULL);

		if (thread)
			SDL_DetachThread(thread);
		else
			SDL_SetAtomicInt(&updater_state, _updater_handled);
	}
	return 1;
}

/* the newer build the last look found, 0 if none (or the look goes on) */
long updater_server_available(void)
{
	return SDL_GetAtomicInt(&updater_state) == _updater_available ? updater_latest_build : 0;
}

/* ... the network version of the newer build the last look found (its
release's notes'), 0 if not known (an older release's notes give none) */
long updater_server_available_network_version(void)
{
	return updater_latest_network_version;
}

/* the newer build put in place of this one's files, not started (the server
stops, to be started again by what runs it): 1, else 0 and why. The game's
thread waits for the whole download: updater_server_install_start does not */
int updater_server_install(char *error, int error_size)
{
	if (SDL_GetAtomicInt(&updater_state) != _updater_available)
	{
		snprintf(error, (size_t)error_size, "no newer build is known");
		return 0;
	}
	SDL_SetAtomicInt(&updater_state, _updater_handled);
	return updater_install(0, error, (size_t)error_size);
}

enum
{
	_updater_install_none,
	_updater_install_running,
	_updater_install_installed,
	_updater_install_failed,
};

/* the server's install on a thread of its own: its state, and why it
failed (written before the state says so) */
static SDL_AtomicInt updater_install_state;
static char updater_install_error[512];

static void updater_install_failed(const char *why)
{
	snprintf(updater_install_error, sizeof(updater_install_error), "%s", why);
	SDL_SetAtomicInt(&updater_install_state, _updater_install_failed);
}

static int SDLCALL updater_install_thread(void *context)
{
	char error[512] = "";

	(void)context;
	if (updater_install(0, error, sizeof(error)))
		SDL_SetAtomicInt(&updater_install_state, _updater_install_installed);
	else
		updater_install_failed(error[0] ? error : "the install failed");
	return 0;
}

/* the newer build put in place of this one's files on a thread of its own
(the game goes on meanwhile: updater_server_install_poll tells its end): 1
if it began or goes on, else 0 (updater_server_install_poll says why) */
int updater_server_install_start(void)
{
	SDL_Thread *thread;

	if (SDL_GetAtomicInt(&updater_install_state) == _updater_install_running)
		return 1;
	if (SDL_GetAtomicInt(&updater_state) != _updater_available)
	{
		updater_install_failed("no newer build is known");
		return 0;
	}
	SDL_SetAtomicInt(&updater_state, _updater_handled);
	SDL_SetAtomicInt(&updater_install_state, _updater_install_running);
	thread = SDL_CreateThread(updater_install_thread, "update install", NULL);
	if (!thread)
	{
		updater_install_failed("could not start the install");
		return 0;
	}
	SDL_DetachThread(thread);
	return 1;
}

/* the install's state: 0 while it goes on, 1 when the new build is in
place, -1 if it failed (or none was started), and why in error */
int updater_server_install_poll(char *error, int size)
{
	int state = SDL_GetAtomicInt(&updater_install_state);

	if (size > 0)
		error[0] = 0;
	switch (state)
	{
	case _updater_install_running:
		return 0;
	case _updater_install_installed:
		return 1;
	case _updater_install_failed:
		snprintf(error, (size_t)size, "%s", updater_install_error);
		return -1;
	}
	snprintf(error, (size_t)size, "no install was started");
	return -1;
}
#endif

/* whether the game runs under gamescope (the Steam Deck's Game Mode), where
a system dialog such as SDL's message box crashes the game. gamescope sets
GAMESCOPE_WAYLAND_DISPLAY for the programs it runs and Game Mode's session
XDG_CURRENT_DESKTOP; Steam sets SteamDeck and SteamGamepadUI there. Wine
passes them on to the Windows build under Proton. */
static int updater_gamescope(void)
{
	const char *wayland_display = getenv("GAMESCOPE_WAYLAND_DISPLAY");
	const char *desktop = getenv("XDG_CURRENT_DESKTOP");
	const char *steam_deck = getenv("SteamDeck");
	const char *gamepad_ui = getenv("SteamGamepadUI");

	return (wayland_display && wayland_display[0]) || (desktop && strstr(desktop, "gamescope")) ||
		(steam_deck && !strcmp(steam_deck, "1") && gamepad_ui && !strcmp(gamepad_ui, "1"));
}

/* every frame, on the game's thread (sdl_platform.c): asks the player once a
new version is found */
void updater_poll(SDL_Window *window)
{
	static const SDL_MessageBoxButtonData question_buttons[] =
	{
		{ SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Yes" },
		{ SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "No" },
		{ 0, 2, "Do not ask again" },
	};
	static const SDL_MessageBoxButtonData confirm_buttons[] =
	{
		{ SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Yes" },
		{ SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "No" },
	};
	char message[400];
	int answer = 0;
	int fullscreen;
	const char *test_answer = config_string("debug.update_answer");

	if (SDL_GetAtomicInt(&updater_state) != _updater_available)
		return;
	SDL_SetAtomicInt(&updater_state, _updater_handled);
	/* (an automated test's answer: debug.update_answer) */
	if (test_answer[0])
	{
		platform_log("update: answering %s (debug.update_answer)", test_answer);
		if (!strcmp(test_answer, "yes"))
			updater_update();
		else if (!strcmp(test_answer, "never"))
			config_write_boolean("update.auto", 0);
		return;
	}
	/* (no question under gamescope: the player updates from the desktop, or
	with debug.update_answer) */
	if (updater_gamescope())
	{
		platform_log("update: build %ld is out (this is build %d); not asking under gamescope (Steam Deck Game Mode)",
			updater_latest_build, updater_local_build_number());
		return;
	}
	/* (a dialog cannot show above a fullscreen game) */
	fullscreen = window && (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN);
	if (fullscreen)
		SDL_SetWindowFullscreen(window, false);
	snprintf(message, sizeof(message),
		"A new version of FaberCE was detected (%s / build %ld; this is build %d).\n\n"
		"Do you want to update now? The game will close and start the new version.",
		updater_latest_tag[0] ? updater_latest_tag : "latest",
		updater_latest_build, updater_local_build_number());
	{
		SDL_MessageBoxData question = { SDL_MESSAGEBOX_INFORMATION, window, "FaberCE - Update Available", message,
			3, question_buttons, NULL };

		if (!SDL_ShowMessageBox(&question, &answer))
			answer = 0;
	}
	if (answer == 2)
	{
		SDL_MessageBoxData confirm = { SDL_MESSAGEBOX_WARNING, window, "FaberCE - Update Available",
			"Stop asking about new versions?\n\n"
			"To ask again, set auto = true in the [update] section of config.toml.",
			2, confirm_buttons, NULL };
		int confirmed = 0;

		if (SDL_ShowMessageBox(&confirm, &confirmed) && confirmed == 1)
		{
			if (config_write_boolean("update.auto", 0))
				platform_log("update: update.auto = false written to config.toml");
			else
				platform_log("update: could not write update.auto to config.toml");
		}
	}
	else if (answer == 1)
	{
		updater_update();
	}
	if (fullscreen)
		SDL_SetWindowFullscreen(window, true);
}

void updater_init(void)
{
	char *slash;

	if (!update_executable_path(updater_executable, sizeof(updater_executable)))
		return;
	snprintf(updater_directory, sizeof(updater_directory), "%s", updater_executable);
	slash = strrchr(updater_directory, PATH_SEPARATOR[0]);
	if (!slash)
		return;
	*slash = 0;
	updater_clean_up();
}

void updater_start_check(void)
{
	updater_start();
}

int updater_get_status(long *out_latest_build)
{
	if (out_latest_build)
		*out_latest_build = updater_latest_build;
	return SDL_GetAtomicInt(&updater_state);
}

int updater_server_check(void)
{
	updater_start();
	return HALO_BUILD_NUMBER > 0 ? 1 : 0;
}

long updater_server_available(void)
{
	return SDL_GetAtomicInt(&updater_state) == _updater_available ? updater_latest_build : 0;
}

long updater_server_available_network_version(void)
{
	return SDL_GetAtomicInt(&updater_state) == _updater_available ? updater_latest_network_version : 0;
}

int updater_server_install(char *error, int error_size)
{
	if (error_size > 0)
		snprintf(error, (size_t)error_size, "no newer build is known");
	return 0;
}

int updater_server_install_start(void)
{
	return 0;
}

int updater_server_install_poll(char *error, int size)
{
	if (size > 0)
		snprintf(error, (size_t)size, "no install was started");
	return -1;
}

#else

void updater_start(void)
{
}

void updater_init(void)
{
}

void updater_start_check(void)
{
}

int updater_get_status(long *out_latest_build)
{
	if (out_latest_build)
		*out_latest_build = 0;
	return 0;
}

int updater_server_check(void)
{
	return 0;
}

long updater_server_available(void)
{
	return 0;
}

long updater_server_available_network_version(void)
{
	return 0;
}

int updater_server_install(char *error, int error_size)
{
	if (error_size > 0)
		error[0] = 0;
	return 0;
}

int updater_server_install_start(void)
{
	return 0;
}

int updater_server_install_poll(char *error, int size)
{
	if (size > 0)
		error[0] = 0;
	return -1;
}

#ifndef HALO_ANDROID
#include <SDL3/SDL.h>

/* (the site updates itself: port/web/site/sw.js; OpenCE : Genesis disables auto-update) */
void updater_poll(SDL_Window *window)
{
	(void)window;
}
#endif

#endif
