/*
 * FABER_MIGRATOR.C
 * Non-destructive standalone FaberCE directory auto-migrator (v1 -> v2).
 */

#include "faber_migrator.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

static int mig_dir_exists(const char *path)
{
	DWORD a = GetFileAttributesA(path);
	return (a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY)) ? 1 : 0;
}

static int mig_file_exists(const char *path)
{
	DWORD a = GetFileAttributesA(path);
	return (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY)) ? 1 : 0;
}

static void mig_ensure_dir(const char *path)
{
	char tmp[600];
	size_t i;

	snprintf(tmp, sizeof(tmp), "%s", path);
	for (i = 0; tmp[i]; i++)
	{
		if (tmp[i] == '/')
			tmp[i] = '\\';
		if (tmp[i] == '\\' && i > 2)
		{
			tmp[i] = '\0';
			CreateDirectoryA(tmp, NULL);
			tmp[i] = '\\';
		}
	}
	CreateDirectoryA(tmp, NULL);
}

static long long mig_file_size(const char *path)
{
	FILE *f = fopen(path, "rb");
	long long sz = -1;

	if (!f)
		return -1;
	_fseeki64(f, 0, SEEK_END);
	sz = _ftelli64(f);
	fclose(f);
	return sz;
}

static int mig_files_identical(const char *a, const char *b)
{
	long long sa = mig_file_size(a);
	long long sb = mig_file_size(b);
	FILE *fa, *fb;
	unsigned char ba[8192], bb[8192];
	size_t na, nb;
	int eq = 1;

	if (sa < 0 || sa != sb)
		return 0;
	if (sa == 0)
		return 1;
	fa = fopen(a, "rb");
	fb = fopen(b, "rb");
	if (!fa || !fb)
	{
		if (fa) fclose(fa);
		if (fb) fclose(fb);
		return 0;
	}
	while ((na = fread(ba, 1, sizeof(ba), fa)) > 0)
	{
		nb = fread(bb, 1, sizeof(bb), fb);
		if (na != nb || memcmp(ba, bb, na) != 0)
		{
			eq = 0;
			break;
		}
	}
	fclose(fa);
	fclose(fb);
	return eq;
}

static void mig_log_line(FILE *logf, const char *line)
{
	if (logf && line)
		fprintf(logf, "%s\n", line);
}

static int mig_move_or_copy(const char *src, const char *dst)
{
	if (MoveFileExA(src, dst, 0))
		return 1;
	if (CopyFileA(src, dst, TRUE))
	{
		long long ss = mig_file_size(src);
		long long sd = mig_file_size(dst);
		if (ss >= 0 && ss == sd)
		{
			remove(src);
			return 1;
		}
		remove(dst);
	}
	return 0;
}

static void mig_format_backup_path(const char *d_item, int to_ver, char *out_bak, size_t cap)
{
	int suffix;

	snprintf(out_bak, cap, "%s.pre_v%d.bak", d_item, to_ver);
	if (!mig_file_exists(out_bak))
		return;
	for (suffix = 1; suffix < 1000; suffix++)
	{
		snprintf(out_bak, cap, "%s.pre_v%d.bak.%d", d_item, to_ver, suffix);
		if (!mig_file_exists(out_bak))
			return;
	}
}

static int mig_move_one_file(
	const char *s_item,
	const char *d_item,
	int to_ver,
	FILE *logf,
	int *out_moved,
	int *out_backed_up)
{
	char bak[680], log_entry[1500];

	if (!mig_file_exists(d_item))
	{
		if (mig_move_or_copy(s_item, d_item))
		{
			(*out_moved)++;
			snprintf(log_entry, sizeof(log_entry), "MOVE %s -> %s", s_item, d_item);
			mig_log_line(logf, log_entry);
			return 1;
		}
		return 0;
	}
	if (mig_files_identical(s_item, d_item))
	{
		remove(s_item);
		snprintf(log_entry, sizeof(log_entry), "DEDUP %s (identical to %s)", s_item, d_item);
		mig_log_line(logf, log_entry);
		return 1;
	}
	mig_format_backup_path(d_item, to_ver, bak, sizeof(bak));
	if (!mig_file_exists(bak) && mig_move_or_copy(s_item, bak))
	{
		(*out_backed_up)++;
		snprintf(log_entry, sizeof(log_entry), "BACKUP_COLLISION %s -> %s", s_item, bak);
		mig_log_line(logf, log_entry);
		return 1;
	}
	return 0;
}

static void mig_merge_dir_recursive(
	const char *src_dir,
	const char *dst_dir,
	int to_ver,
	FILE *logf,
	int *out_moved,
	int *out_backed_up)
{
	char pat[600], s_item[600], d_item[600];
	WIN32_FIND_DATAA fd;
	HANDLE h;

	if (!mig_dir_exists(src_dir))
		return;
	mig_ensure_dir(dst_dir);
	snprintf(pat, sizeof(pat), "%s\\*", src_dir);
	h = FindFirstFileA(pat, &fd);
	if (h == INVALID_HANDLE_VALUE)
		return;
	do
	{
		if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0)
			continue;
		snprintf(s_item, sizeof(s_item), "%s\\%s", src_dir, fd.cFileName);
		snprintf(d_item, sizeof(d_item), "%s\\%s", dst_dir, fd.cFileName);
		if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			mig_merge_dir_recursive(s_item, d_item, to_ver, logf, out_moved, out_backed_up);
			RemoveDirectoryA(s_item);
		}
		else
		{
			mig_move_one_file(s_item, d_item, to_ver, logf, out_moved, out_backed_up);
		}
	} while (FindNextFileA(h, &fd));
	FindClose(h);
	RemoveDirectoryA(src_dir);
}

static void mig_migrate_ofpacks_from_cosmetics(
	const char *data_sub,
	int to_ver,
	FILE *logf,
	int *out_moved,
	int *out_backed_up)
{
	char src_dir[600], dst_dir[600], pat[620], s_item[620], d_item[620];
	WIN32_FIND_DATAA fd;
	HANDLE h;

	snprintf(src_dir, sizeof(src_dir), "%s\\cosmetics\\packs", data_sub);
	if (!mig_dir_exists(src_dir))
		return;
	snprintf(dst_dir, sizeof(dst_dir), "%s\\packs", data_sub);
	mig_ensure_dir(dst_dir);
	snprintf(pat, sizeof(pat), "%s\\*.ofpack", src_dir);
	h = FindFirstFileA(pat, &fd);
	if (h != INVALID_HANDLE_VALUE)
	{
		do
		{
			if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
				continue;
			snprintf(s_item, sizeof(s_item), "%s\\%s", src_dir, fd.cFileName);
			snprintf(d_item, sizeof(d_item), "%s\\%s", dst_dir, fd.cFileName);
			mig_move_one_file(s_item, d_item, to_ver, logf, out_moved, out_backed_up);
		} while (FindNextFileA(h, &fd));
		FindClose(h);
	}
	RemoveDirectoryA(src_dir);
}

static void mig_normalize_path(const char *in, char *out, size_t cap)
{
	char full[600];
	size_t n, i;

	if (!in || !in[0])
	{
		out[0] = '\0';
		return;
	}
	n = (size_t)GetFullPathNameA(in, (DWORD)sizeof(full), full, NULL);
	if (n == 0 || n >= sizeof(full))
		snprintf(full, sizeof(full), "%s", in);
	for (i = 0; full[i] && i + 1 < cap; i++)
	{
		char c = full[i];
		if (c == '/')
			c = '\\';
		out[i] = (char)tolower((unsigned char)c);
	}
	out[i] = '\0';
	while (i > 3 && out[i - 1] == '\\')
		out[--i] = '\0';
}

static int mig_is_protected_external_root(const char *app_dir)
{
	char env_data_root[600];
	const char *data_root = NULL;
	char norm_app[600], norm_data[600];
	const char *base;

	if (!app_dir || !app_dir[0])
		return 1;
	mig_normalize_path(app_dir, norm_app, sizeof(norm_app));

	/* Never touch GAME MAPS directory itself if invoked there. */
	base = strrchr(norm_app, '\\');
	base = base ? (base + 1) : norm_app;
	if (_stricmp(base, "game maps") == 0)
		return 1;

	/* Never touch HALO_DATA_ROOT when managed externally by FaberOnline. */
	{
		DWORD n = GetEnvironmentVariableA("HALO_DATA_ROOT", env_data_root, (DWORD)sizeof(env_data_root));
		if (n > 0 && n < (DWORD)sizeof(env_data_root))
			data_root = env_data_root;
		else
			data_root = getenv("HALO_DATA_ROOT");
	}
	if (data_root && data_root[0])
	{
		mig_normalize_path(data_root, norm_data, sizeof(norm_data));
		if (norm_data[0] && strcmp(norm_app, norm_data) == 0)
			return 1;
	}
	return 0;
}

static int mig_read_schema(const char *cookie_path)
{
	FILE *f = fopen(cookie_path, "r");
	int v = 1;

	if (!f)
		return 1;
	if (fscanf(f, "%d", &v) != 1 || v < 1)
		v = 1;
	fclose(f);
	return v;
}

static void mig_write_schema(const char *cookie_path, int ver)
{
	FILE *f = fopen(cookie_path, "wb");
	if (f)
	{
		fprintf(f, "%d\n", ver);
		fclose(f);
	}
}

int faber_migrator_run(
	const char *app_dir,
	char *log_summary,
	size_t cap)
{
	char data_sub[600], cookie[600], log_path[600];
	char leg1[600], leg2[600], dst_fm[600];
	int cur_ver, moved = 0, backed = 0;
	FILE *logf;

	if (log_summary && cap > 0)
		log_summary[0] = '\0';
	if (!app_dir || !app_dir[0] || !mig_dir_exists(app_dir))
		return 0;
	if (mig_is_protected_external_root(app_dir))
		return 1;

	snprintf(data_sub, sizeof(data_sub), "%s\\Faber_data", app_dir);
	snprintf(cookie, sizeof(cookie), "%s\\layout_version.txt", data_sub);
	cur_ver = mig_read_schema(cookie);
	if (cur_ver >= FABER_LAYOUT_VERSION)
		return 1;

	{
		char ext_lp[16];
		DWORD en = GetEnvironmentVariableA("HALO_EXTERNAL_LAUNCHPAD", ext_lp, (DWORD)sizeof(ext_lp));
		if (en > 0 && en < (DWORD)sizeof(ext_lp) && strcmp(ext_lp, "1") == 0 && cur_ver >= FABER_LAYOUT_VERSION)
			return 1;
	}

	mig_ensure_dir(data_sub);
	snprintf(log_path, sizeof(log_path), "%s\\migration_v%d.log", data_sub, FABER_LAYOUT_VERSION);
	logf = fopen(log_path, "a");

	/* 1. Legacy OpenCE Forge/ -> Faber_data/ (never overwrites user custom_tags/ or forge_maps/) */
	snprintf(leg1, sizeof(leg1), "%s\\OpenCE Forge", app_dir);
	mig_merge_dir_recursive(leg1, data_sub, FABER_LAYOUT_VERSION, logf, &moved, &backed);

	/* 2. Legacy root forge_maps/ -> Faber_data/forge_maps/ */
	snprintf(leg2, sizeof(leg2), "%s\\forge_maps", app_dir);
	snprintf(dst_fm, sizeof(dst_fm), "%s\\forge_maps", data_sub);
	mig_merge_dir_recursive(leg2, dst_fm, FABER_LAYOUT_VERSION, logf, &moved, &backed);

	/* 3. Legacy Faber_data/cosmetics/packs/ (.ofpack) -> Faber_data/packs/ */
	mig_migrate_ofpacks_from_cosmetics(data_sub, FABER_LAYOUT_VERSION, logf, &moved, &backed);

	if (logf)
	{
		fprintf(logf, "DONE schema %d -> %d (moved=%d, backed_up=%d)\n",
			cur_ver, FABER_LAYOUT_VERSION, moved, backed);
		fclose(logf);
	}
	mig_write_schema(cookie, FABER_LAYOUT_VERSION);
	if (log_summary && cap > 0)
	{
		snprintf(log_summary, cap,
			"Migrated FaberCE layout v%d -> v%d (%d moved, %d .bak preserved)",
			cur_ver, FABER_LAYOUT_VERSION, moved, backed);
	}
	return 1;
}

int faber_migrator_run_exe_dir(void)
{
	char exe_path[600];
	char *slash;
	char summary[256];
	DWORD len = GetModuleFileNameA(NULL, exe_path, (DWORD)sizeof(exe_path));

	if (len == 0 || len >= (DWORD)sizeof(exe_path))
		return 0;
	slash = strrchr(exe_path, '\\');
	if (!slash)
		slash = strrchr(exe_path, '/');
	if (!slash)
		return 0;
	*slash = '\0';
	return faber_migrator_run(exe_path, summary, sizeof(summary));
}

#else

int faber_migrator_run(
	const char *app_dir,
	char *log_summary,
	size_t cap)
{
	(void)app_dir;
	if (log_summary && cap > 0)
		log_summary[0] = '\0';
	return 1;
}

int faber_migrator_run_exe_dir(void)
{
	return 1;
}

#endif
