/*
MAP_SHARE_COMPRESS.C (test)

Custom Edition (MHS1) V2 map sharing compression (port/linux/game/map_share.c):
capability negotiation (_frame_capabilities), piece-level deflate (level 3),
per-piece incompressible raw fallback, multi-slice compressed reception
(_frame_block_compressed), zip-bomb / corrupt / trailing rejection, and request
slot cleanup & reuse. test_map_share_compress.py supplies config.inc and
under_test.inc extracted from map_share.c.
*/

#include "harness.h"
#include "zlib_prefixed.h"

typedef unsigned short word;

#include "config.inc"

#define csmemset(destination, value, size) memset(destination, value, size)
#define csmemcpy(destination, source, size) memcpy(destination, source, size)
#define csmemmove(destination, source, size) memmove(destination, source, size)
#define csmemcmp(first, second, size) memcmp(first, second, size)
#define MIN(a, b) ((a) < (b) ? (a) : (b))

/* ---------- fake world */

static int fake_compress_enabled = 1;
static unsigned long fake_now = 1000;
static struct map_share_globals map_share_globals;
static z_stream map_share_deflate_stream;
static boolean map_share_deflate_ready;

static boolean fake_close_called;
static char fake_close_reason[128];
static long fake_pieces_had;
static short fake_had_file = NONE;
static long fake_had_piece = NONE;
static unsigned long fake_had_size;
static byte fake_had_bytes[MAP_SHARE_PIECE_BYTES];

static int config_boolean(char const *name)
{
	return !strcmp(name, "network.map_share_compress") ? fake_compress_enabled : 0;
}

static unsigned long system_milliseconds(void)
{
	return fake_now;
}

/* Deterministic 256-bit mixing digest covering every input byte and length. */
static void p2p_blake2b_256(byte const *data, unsigned long size, byte out[MAP_SHARE_HASH_BYTES])
{
	unsigned long long s[4];
	unsigned long i;
	int lane;

	s[0] = 0x243F6A8885A308D3ULL ^ (unsigned long long)size;
	s[1] = 0x13198A2E03707344ULL ^ ((unsigned long long)size * 0x9E3779B97F4A7C15ULL);
	s[2] = 0xA4093822299F31D0ULL ^ ((unsigned long long)size << 13);
	s[3] = 0x082EFA98EC4E6C89ULL ^ ((unsigned long long)size * 0xBF58476D1CE4E5B9ULL);
	for (i = 0; i < size; i++)
	{
		unsigned long long v = (unsigned long long)data[i] + 0x9E3779B97F4A7C15ULL * (i + 1ULL);

		lane = (int)(i & 3);
		s[lane] ^= v;
		s[lane] *= 0xBF58476D1CE4E5B9ULL;
		s[lane] = (s[lane] << 27) | (s[lane] >> 37);
		s[(lane + 1) & 3] += s[lane] ^ (v >> 3);
	}
	for (lane = 0; lane < 4; lane++)
	{
		unsigned long long x = s[lane];
		int b;

		x ^= x >> 30;
		x *= 0xBF58476D1CE4E5B9ULL;
		x ^= x >> 27;
		x *= 0x94D049BB133111EBULL;
		x ^= x >> 31;
		for (b = 0; b < 8; b++)
			out[lane * 8 + b] = (byte)(x >> (b * 8));
	}
}

static void connection_close(struct connection *connection, char const *reason)
{
	connection->used = FALSE;
	fake_close_called = TRUE;
	snprintf(fake_close_reason, sizeof(fake_close_reason), "%s", reason ? reason : "");
}

static void download_piece_had(short file_index, long piece, byte const *data)
{
	struct download_file *file = &map_share_globals.download.files[file_index];
	unsigned long bytes = MIN(MAP_SHARE_PIECE_BYTES, file->size - (unsigned long)piece * MAP_SHARE_PIECE_BYTES);

	fake_pieces_had++;
	fake_had_file = file_index;
	fake_had_piece = piece;
	fake_had_size = bytes;
	memcpy(fake_had_bytes, data, bytes);
	if (file->have)
		file->have[piece >> 3] |= (byte)(1 << (piece & 7));
}

#include "under_test.inc"

/* ---------- test helpers */

static byte piece_hashes_storage[4 * MAP_SHARE_HASH_BYTES];
static byte have_storage[4];
static byte asked_storage[4];

static void reset_world(unsigned long file_size)
{
	memset(&map_share_globals, 0, sizeof(map_share_globals));
	if (map_share_deflate_ready)
	{
		z_deflateEnd(&map_share_deflate_stream);
		map_share_deflate_ready = FALSE;
	}
	memset(&map_share_deflate_stream, 0, sizeof(map_share_deflate_stream));
	memset(piece_hashes_storage, 0, sizeof(piece_hashes_storage));
	memset(have_storage, 0, sizeof(have_storage));
	memset(asked_storage, 0, sizeof(asked_storage));
	fake_compress_enabled = 1;
	fake_now = 1000;
	fake_close_called = FALSE;
	fake_close_reason[0] = 0;
	fake_pieces_had = 0;
	fake_had_file = NONE;
	fake_had_piece = NONE;
	fake_had_size = 0;
	memset(fake_had_bytes, 0, sizeof(fake_had_bytes));

	map_share_globals.download.state = _download_transferring;
	map_share_globals.download.file_count = 1;
	map_share_globals.download.files[0].size = file_size;
	map_share_globals.download.files[0].piece_count =
		(long)((file_size + MAP_SHARE_PIECE_BYTES - 1) / MAP_SHARE_PIECE_BYTES);
	map_share_globals.download.files[0].piece_hashes = piece_hashes_storage;
	map_share_globals.download.files[0].have = have_storage;
	map_share_globals.download.files[0].asked = asked_storage;
	map_share_globals.download.source_count = 1;
}

static struct connection *init_connection(boolean negotiate)
{
	struct connection *conn = &map_share_globals.connections[0];
	short i;

	memset(conn, 0, sizeof(*conn));
	conn->used = TRUE;
	conn->state = _connection_open;
	conn->source = 0;
	conn->hello_heard = TRUE;
	conn->file_count = 1;
	for (i = 0; i < MAXIMUM_FILES; i++)
	{
		conn->download_file[i] = NONE;
		conn->catalog_file[i] = NONE;
	}
	conn->download_file[0] = 0;
	if (negotiate)
	{
		byte caps[4];

		put_long(caps, MAP_SHARE_CODEC_ZLIB);
		frame_capabilities(conn, caps, 4);
	}
	return conn;
}

static void add_request(struct connection *conn, short file_index, long piece)
{
	struct request *req = &conn->requests[conn->request_count];

	memset(req, 0, sizeof(*req));
	req->file = file_index;
	req->piece = piece;
	req->asked_at = fake_now;
	req->buffer = malloc(MAP_SHARE_PIECE_BYTES);
	CHECK(req->buffer != NULL, "oom");
	memset(req->buffer, 0xCC, MAP_SHARE_PIECE_BYTES);
	asked_storage[piece]++;
	conn->request_count++;
}

static void fill_compressible(byte *buf, unsigned long size, unsigned long random_prefix)
{
	unsigned long rng = 0x13579BDFUL;
	unsigned long i;

	for (i = 0; i < size; i++)
	{
		if (i < random_prefix)
		{
			rng = rng * 1664525UL + 1013904223UL;
			buf[i] = (byte)(rng >> 24);
		}
		else
		{
			buf[i] = (byte)((i >> 2) & 0x0F);
		}
	}
}

static void fill_incompressible(byte *buf, unsigned long size)
{
	unsigned long rng = 0x2468ACE1UL;
	unsigned long i;

	for (i = 0; i < size; i++)
	{
		rng = rng * 1664525UL + 1013904223UL;
		rng ^= rng >> 13;
		buf[i] = (byte)((rng >> 24) ^ (rng >> 8));
	}
}

static unsigned long raw_deflate_bytes(byte const *in, unsigned long in_bytes, byte *out, unsigned long out_cap)
{
	z_stream s;
	int rc;
	unsigned long produced;

	memset(&s, 0, sizeof(s));
	CHECK(z_deflateInit2(&s, MAP_SHARE_ZLEVEL, Z_DEFLATED, 15, 6, Z_DEFAULT_STRATEGY) == Z_OK, "deflateInit2");
	s.next_in = (Bytef *)in;
	s.avail_in = (uInt)in_bytes;
	s.next_out = (Bytef *)out;
	s.avail_out = (uInt)out_cap;
	rc = z_deflate(&s, Z_FINISH);
	produced = (unsigned long)(out_cap - s.avail_out);
	z_deflateEnd(&s);
	CHECK(rc == Z_STREAM_END && s.avail_in == 0, "raw deflate failed rc=%d", rc);
	return produced;
}

static void send_compressed_slices(struct connection *conn, short conn_file, long piece,
	byte const *zbuf, unsigned long compressed_total, unsigned long wire_total)
{
	byte frame[13 + MAP_SHARE_BLOCK_BYTES];
	unsigned long sent = 0;

	while (sent < wire_total && conn->used)
	{
		unsigned long slice = MIN(MAP_SHARE_BLOCK_BYTES, wire_total - sent);

		frame[0] = (byte)conn_file;
		put_long(frame + 1, (unsigned long)piece);
		put_long(frame + 5, compressed_total);
		put_long(frame + 9, sent);
		memcpy(frame + 13, zbuf + sent, slice);
		frame_block_compressed(conn, frame, (long)(13 + slice));
		sent += slice;
	}
}

static void send_raw_slices(struct connection *conn, short conn_file, long piece,
	byte const *raw, unsigned long piece_bytes)
{
	byte frame[9 + MAP_SHARE_BLOCK_BYTES];
	unsigned long sent = 0;

	while (sent < piece_bytes && conn->used)
	{
		unsigned long slice = MIN(MAP_SHARE_BLOCK_BYTES, piece_bytes - sent);

		frame[0] = (byte)conn_file;
		put_long(frame + 1, (unsigned long)piece);
		put_long(frame + 5, sent);
		memcpy(frame + 9, raw + sent, slice);
		frame_block(conn, frame, (long)(9 + slice));
		sent += slice;
	}
}

/* ---------- cases */

int main(int argc, char **argv)
{
	char const *case_name = argc > 1 ? argv[1] : "";

	CASE("round-trip-compressed")
	{
		byte raw[MAP_SHARE_PIECE_BYTES];
		byte *zbuf = NULL;
		unsigned long zsize = 0;
		struct connection *conn;

		/* Full 256 KiB piece with ~20 KiB random prefix compresses >16 KiB (multiple wire slices). */
		reset_world(MAP_SHARE_PIECE_BYTES + 50000UL);
		fill_compressible(raw, MAP_SHARE_PIECE_BYTES, 20000UL);
		p2p_blake2b_256(raw, MAP_SHARE_PIECE_BYTES, piece_hashes_storage);
		conn = init_connection(TRUE);
		CHECK(conn->caps_heard && (conn->remote_codecs & MAP_SHARE_CODEC_ZLIB), "capabilities not recorded");
		add_request(conn, 0, 0);

		CHECK(serving_compress_piece(raw, MAP_SHARE_PIECE_BYTES, &zbuf, &zsize), "compression failed");
		CHECK(zbuf != NULL && zsize > MAP_SHARE_BLOCK_BYTES && zsize < MAP_SHARE_PIECE_BYTES,
			"unexpected zsize=%lu", zsize);
		send_compressed_slices(conn, 0, 0, zbuf, zsize, zsize);
		free(zbuf);

		CHECK(conn->used && !fake_close_called, "unexpected close: %s", fake_close_reason);
		CHECK(fake_pieces_had == 1 && fake_had_file == 0 && fake_had_piece == 0 &&
			fake_had_size == MAP_SHARE_PIECE_BYTES, "piece not completed (%ld)", fake_pieces_had);
		CHECK(memcmp(fake_had_bytes, raw, MAP_SHARE_PIECE_BYTES) == 0, "round-trip data mismatch");
		CHECK(conn->request_count == 0 && conn->requests[0].compressed_buffer == NULL, "request leak");
		CHECK(conn->bytes_in == zsize, "bytes_in %lu != %lu", conn->bytes_in, zsize);

		/* Also verify partial last piece (< 256 KiB). */
		fill_compressible(raw, 50000UL, 0);
		p2p_blake2b_256(raw, 50000UL, piece_hashes_storage + MAP_SHARE_HASH_BYTES);
		add_request(conn, 0, 1);
		zbuf = NULL;
		zsize = 0;
		CHECK(serving_compress_piece(raw, 50000UL, &zbuf, &zsize), "tail compression failed");
		CHECK(zbuf != NULL && zsize < 50000UL, "unexpected tail zsize=%lu", zsize);
		send_compressed_slices(conn, 0, 1, zbuf, zsize, zsize);
		free(zbuf);
		CHECK(conn->used && fake_pieces_had == 2 && fake_had_piece == 1 && fake_had_size == 50000UL,
			"tail piece failed");
		CHECK(memcmp(fake_had_bytes, raw, 50000UL) == 0, "tail round-trip mismatch");
		return 0;
	}

	CASE("incompressible-fallback")
	{
		byte raw[MAP_SHARE_PIECE_BYTES];
		byte *zbuf = NULL;
		unsigned long zsize = 0;
		struct connection *conn;

		reset_world(MAP_SHARE_PIECE_BYTES);
		fill_incompressible(raw, MAP_SHARE_PIECE_BYTES);
		p2p_blake2b_256(raw, MAP_SHARE_PIECE_BYTES, piece_hashes_storage);
		CHECK(!serving_compress_piece(raw, MAP_SHARE_PIECE_BYTES, &zbuf, &zsize),
			"incompressible piece unexpectedly succeeded");
		CHECK(zbuf == NULL && zsize == 0, "fallback left dirty outputs");

		conn = init_connection(TRUE);
		add_request(conn, 0, 0);
		send_raw_slices(conn, 0, 0, raw, MAP_SHARE_PIECE_BYTES);
		CHECK(conn->used && !fake_close_called, "raw fallback closed: %s", fake_close_reason);
		CHECK(fake_pieces_had == 1 && memcmp(fake_had_bytes, raw, MAP_SHARE_PIECE_BYTES) == 0,
			"raw fallback failed");
		return 0;
	}

	CASE("unnegotiated-rejected")
	{
		byte raw[MAP_SHARE_PIECE_BYTES];
		byte zbuf[MAP_SHARE_PIECE_BYTES];
		unsigned long zsize;
		struct connection *conn;

		fill_compressible(raw, MAP_SHARE_PIECE_BYTES, 0);
		zsize = raw_deflate_bytes(raw, MAP_SHARE_PIECE_BYTES, zbuf, sizeof(zbuf));
		CHECK(zsize < MAP_SHARE_PIECE_BYTES, "zsize");

		/* Case A: peer never sent _frame_capabilities (remote_codecs == 0). */
		reset_world(MAP_SHARE_PIECE_BYTES);
		p2p_blake2b_256(raw, MAP_SHARE_PIECE_BYTES, piece_hashes_storage);
		conn = init_connection(FALSE);
		add_request(conn, 0, 0);
		send_compressed_slices(conn, 0, 0, zbuf, zsize, zsize);
		CHECK(!conn->used && fake_close_called, "unnegotiated compressed block accepted");
		CHECK(strcmp(fake_close_reason, "unexpected compressed block") == 0, "wrong reason: %s", fake_close_reason);
		CHECK(fake_pieces_had == 0, "unnegotiated piece completed");
		free(conn->requests[0].buffer);
		free(conn->requests[0].compressed_buffer);

		/* Case B: compression toggled off locally even if remote advertised capability. */
		reset_world(MAP_SHARE_PIECE_BYTES);
		p2p_blake2b_256(raw, MAP_SHARE_PIECE_BYTES, piece_hashes_storage);
		conn = init_connection(TRUE);
		fake_compress_enabled = 0;
		add_request(conn, 0, 0);
		send_compressed_slices(conn, 0, 0, zbuf, zsize, zsize);
		CHECK(!conn->used && fake_close_called, "disabled compressed block accepted");
		CHECK(strcmp(fake_close_reason, "unexpected compressed block") == 0, "wrong reason: %s", fake_close_reason);
		CHECK(fake_pieces_had == 0, "disabled piece completed");
		free(conn->requests[0].buffer);
		free(conn->requests[0].compressed_buffer);
		return 0;
	}

	CASE("zip-bomb-rejected")
	{
		byte raw[MAP_SHARE_PIECE_BYTES + 1];
		byte zbuf[MAP_SHARE_PIECE_BYTES];
		unsigned long zsize;
		struct connection *conn;

		/* Valid deflate of (piece_bytes + 1) whose first piece_bytes match the expected hash. */
		reset_world(MAP_SHARE_PIECE_BYTES);
		fill_compressible(raw, MAP_SHARE_PIECE_BYTES, 0);
		raw[MAP_SHARE_PIECE_BYTES] = 0x5A;
		p2p_blake2b_256(raw, MAP_SHARE_PIECE_BYTES, piece_hashes_storage);
		zsize = raw_deflate_bytes(raw, MAP_SHARE_PIECE_BYTES + 1UL, zbuf, sizeof(zbuf));
		CHECK(zsize > 0 && zsize < MAP_SHARE_PIECE_BYTES, "bomb zsize=%lu", zsize);

		conn = init_connection(TRUE);
		add_request(conn, 0, 0);
		send_compressed_slices(conn, 0, 0, zbuf, zsize, zsize);

		CHECK(!conn->used && fake_close_called, "zip bomb accepted");
		CHECK(strcmp(fake_close_reason, "a corrupt compressed piece") == 0,
			"unexpected reason: %s", fake_close_reason);
		CHECK(map_share_globals.download.sources[0].banned, "sender not banned");
		CHECK(fake_pieces_had == 0, "zip bomb marked as completed");
		CHECK(conn->requests[0].compressed_buffer == NULL, "compressed_buffer leaked");
		free(conn->requests[0].buffer);
		return 0;
	}

	CASE("corrupt-and-trailing-rejected")
	{
		byte raw[MAP_SHARE_PIECE_BYTES];
		byte *zbuf = NULL;
		unsigned long zsize = 0;
		byte corrupted[MAP_SHARE_PIECE_BYTES];
		byte frame[13 + MAP_SHARE_BLOCK_BYTES];
		struct connection *conn;

		fill_compressible(raw, MAP_SHARE_PIECE_BYTES, 20000UL);
		CHECK(serving_compress_piece(raw, MAP_SHARE_PIECE_BYTES, &zbuf, &zsize), "compress");

		/* (a) Bit flip inside deflate payload. */
		reset_world(MAP_SHARE_PIECE_BYTES);
		p2p_blake2b_256(raw, MAP_SHARE_PIECE_BYTES, piece_hashes_storage);
		conn = init_connection(TRUE);
		add_request(conn, 0, 0);
		memcpy(corrupted, zbuf, zsize);
		corrupted[zsize / 2] ^= 0x55;
		send_compressed_slices(conn, 0, 0, corrupted, zsize, zsize);
		CHECK(!conn->used && map_share_globals.download.sources[0].banned &&
			strcmp(fake_close_reason, "a corrupt compressed piece") == 0,
			"corrupt stream not rejected (%s)", fake_close_reason);
		CHECK(conn->requests[0].compressed_buffer == NULL, "leak on corrupt");
		free(conn->requests[0].buffer);

		/* (b) Trailing garbage byte appended past valid Z_STREAM_END. */
		reset_world(MAP_SHARE_PIECE_BYTES);
		p2p_blake2b_256(raw, MAP_SHARE_PIECE_BYTES, piece_hashes_storage);
		conn = init_connection(TRUE);
		add_request(conn, 0, 0);
		memcpy(corrupted, zbuf, zsize);
		corrupted[zsize] = 0xAA;
		send_compressed_slices(conn, 0, 0, corrupted, zsize + 1UL, zsize + 1UL);
		CHECK(!conn->used && map_share_globals.download.sources[0].banned &&
			strcmp(fake_close_reason, "a corrupt compressed piece") == 0,
			"trailing byte not rejected (%s)", fake_close_reason);
		CHECK(conn->requests[0].compressed_buffer == NULL, "leak on trailing");
		free(conn->requests[0].buffer);

		/* (c) Mismatched compressed_total on second slice. */
		reset_world(MAP_SHARE_PIECE_BYTES);
		p2p_blake2b_256(raw, MAP_SHARE_PIECE_BYTES, piece_hashes_storage);
		conn = init_connection(TRUE);
		add_request(conn, 0, 0);
		frame[0] = 0;
		put_long(frame + 1, 0);
		put_long(frame + 5, zsize);
		put_long(frame + 9, 0);
		memcpy(frame + 13, zbuf, 100);
		frame_block_compressed(conn, frame, 13 + 100);
		CHECK(conn->used, "first slice closed");
		put_long(frame + 5, zsize + 1);
		put_long(frame + 9, 100);
		frame_block_compressed(conn, frame, 13 + 100);
		CHECK(!conn->used && strcmp(fake_close_reason, "a compressed block out of place") == 0,
			"mismatched total not rejected (%s)", fake_close_reason);
		free(conn->requests[0].buffer);
		free(conn->requests[0].compressed_buffer);

		/* (d1) Mixed raw _frame_block mid-compressed-piece. */
		reset_world(MAP_SHARE_PIECE_BYTES);
		p2p_blake2b_256(raw, MAP_SHARE_PIECE_BYTES, piece_hashes_storage);
		conn = init_connection(TRUE);
		add_request(conn, 0, 0);
		frame[0] = 0;
		put_long(frame + 1, 0);
		put_long(frame + 5, zsize);
		put_long(frame + 9, 0);
		memcpy(frame + 13, zbuf, 100);
		frame_block_compressed(conn, frame, 13 + 100);
		frame[0] = 0;
		put_long(frame + 1, 0);
		put_long(frame + 5, 100);
		frame_block(conn, frame, 9 + 100);
		CHECK(!conn->used && strcmp(fake_close_reason, "a block out of place") == 0,
			"mixed raw frame accepted (%s)", fake_close_reason);
		free(conn->requests[0].buffer);
		free(conn->requests[0].compressed_buffer);

		/* (d2) Mixed _frame_block_compressed mid-raw-piece. */
		reset_world(MAP_SHARE_PIECE_BYTES);
		p2p_blake2b_256(raw, MAP_SHARE_PIECE_BYTES, piece_hashes_storage);
		conn = init_connection(TRUE);
		add_request(conn, 0, 0);
		frame[0] = 0;
		put_long(frame + 1, 0);
		put_long(frame + 5, 0);
		memcpy(frame + 9, raw, 100);
		frame_block(conn, frame, 9 + 100);
		frame[0] = 0;
		put_long(frame + 1, 0);
		put_long(frame + 5, zsize);
		put_long(frame + 9, 100);
		memcpy(frame + 13, zbuf, 100);
		frame_block_compressed(conn, frame, 13 + 100);
		CHECK(!conn->used && strcmp(fake_close_reason, "a compressed block out of place") == 0,
			"mixed compressed frame accepted (%s)", fake_close_reason);
		free(conn->requests[0].buffer);
		free(conn->requests[0].compressed_buffer);

		free(zbuf);
		return 0;
	}

	CASE("slot-reuse-after-compressed")
	{
		byte raw0[MAP_SHARE_PIECE_BYTES];
		byte raw1[MAP_SHARE_PIECE_BYTES];
		byte *zbuf = NULL;
		unsigned long zsize = 0;
		byte empty_frame[13];
		struct connection *conn;
		byte zeroes[sizeof(struct request)];

		reset_world(MAP_SHARE_PIECE_BYTES * 2UL);
		fill_compressible(raw0, MAP_SHARE_PIECE_BYTES, 0);
		fill_incompressible(raw1, MAP_SHARE_PIECE_BYTES);
		p2p_blake2b_256(raw0, MAP_SHARE_PIECE_BYTES, piece_hashes_storage);
		p2p_blake2b_256(raw1, MAP_SHARE_PIECE_BYTES, piece_hashes_storage + MAP_SHARE_HASH_BYTES);

		conn = init_connection(TRUE);
		add_request(conn, 0, 0);
		add_request(conn, 0, 1);

		/* Partially populate slot 0 compressed and complete it while slot 1 stays queued. */
		CHECK(serving_compress_piece(raw0, MAP_SHARE_PIECE_BYTES, &zbuf, &zsize), "compress");
		send_compressed_slices(conn, 0, 0, zbuf, zsize, zsize);
		free(zbuf);
		CHECK(conn->used && fake_pieces_had == 1, "slot 0 compressed failed");
		CHECK(conn->request_count == 1 && conn->requests[0].piece == 1, "slot 1 did not shift");

		/* Vacated tail slot 1 must be completely zeroed after request_remove(). */
		memset(zeroes, 0, sizeof(zeroes));
		CHECK(memcmp(&conn->requests[1], zeroes, sizeof(zeroes)) == 0, "vacated tail slot not zeroed");

		/* Re-ask piece 0 (takes slot 1) as raw, or finish piece 1 as raw in shifted slot 0. */
		send_raw_slices(conn, 0, 1, raw1, MAP_SHARE_PIECE_BYTES);
		CHECK(conn->used && fake_pieces_had == 2 && memcmp(fake_had_bytes, raw1, MAP_SHARE_PIECE_BYTES) == 0,
			"raw piece in shifted slot failed");
		CHECK(conn->request_count == 0, "request_count not 0");
		CHECK(memcmp(&conn->requests[0], zeroes, sizeof(zeroes)) == 0, "vacated slot 0 not zeroed");

		/* Empty 13-byte _frame_block_compressed frame (bytes == 0) must close connection. */
		add_request(conn, 0, 0);
		empty_frame[0] = 0;
		put_long(empty_frame + 1, 0);
		put_long(empty_frame + 5, 100);
		put_long(empty_frame + 9, 0);
		frame_block_compressed(conn, empty_frame, 13);
		CHECK(!conn->used && strcmp(fake_close_reason, "a compressed block out of place") == 0,
			"empty compressed frame did not close (%s)", fake_close_reason);
		free(conn->requests[0].buffer);
		return 0;
	}

	fprintf(stderr, "unknown case: %s\n", case_name);
	return 2;
}
