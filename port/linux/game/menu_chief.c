/*
 * MENU_CHIEF.C
 *
 * Dual-species (Spartan-II & Sangheili Elite) animated 3D showcase in menus.
 * Loads models, animations, shaders, and bitmaps asynchronously from Xbox
 * donor maps while ui.map is open, appends kept tags cleanly to ui.map's tag
 * table on the main thread, and renders interactive 3D previews into menu
 * panels with live armor permutations, 3-channel colors, and held weapons.
 */

#include "cseries.h"
#include "cseries/cseries_windows.h"
#include <xtl.h>
#include "bungie_net/common/thread.h"
#include "bitmaps/bitmap_group.h"
#include "math/real_math.h"
#include "models/model_animation_definitions.h"
#include "models/model_definitions.h"
#include "objects/objects.h"
#include "models/models.h"
#include "rasterizer/rasterizer.h"
#include "rasterizer/rasterizer_geometry.h"
#include "rasterizer/rasterizer_model_types.h"
#include "rasterizer/xbox/rasterizer_xbox_internal.h"
#include "render/render.h"
#include "render/render_cameras.h"
#include "render/render_cameras_internal.h"
#include "scenario/scenario_definitions.h"
#include "cache/cache_files.h"
#include "input/input.h"
#include "interface/player_ui.h"
#include "../../third_party/zlib/zlib_prefixed.h"
#include "tag_schema.h"
#include "menu_chief.h"
#include "halo_overlay_menu.h"
#include "faber_armor.h"
#include "halo_ui_theme.h"
#include "hud_theme_bridge.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void cache_files_set_tag_instances(void *instances, long count);
extern void *cache_files_tag_instances(long *count);

/* Use the C library allocator directly: the donor reader runs on a worker thread
while cleanup runs on the main thread. */
#undef malloc
#undef free

void platform_log(char const *format, ...);
void rasterizer_port_set_viewport(rectangle2d const *bounds);
void halo_screen_ui_offset(unsigned char centered);
long halo_screen_ui_offset_current(void);
void platform_translate_path(char const *xbox_path, char *host_path, unsigned long host_path_size);
real_rgb_color player_profile_get_rgb_color(long color_index);
extern D3DDevice *global_d3d_device;

/* ---------- constants */

#define TAGS_LINKED_ADDRESS 0x803A6000UL
#define MAP_HEADER_BYTES 2048
#define MAXIMUM_KEPT_TAGS 256
#define MAXIMUM_KEPT_PICTURES 384
#define MAXIMUM_KIT_WEAPONS 4
#define SPECIES_KIT_COUNT 2
#define HELD_MILLISECONDS 10000UL
#define BLEND_MILLISECONDS 400UL
#define ANIMATION_FRAMES_PER_SECOND 30UL
#define D3D_BUFFER_DATA_OFFSET 4
/* (models.c's _render_model_menu_bit) */
#define RENDER_MODEL_MENU_FLAG (1UL << 4)
#define VIEW_VERTICAL_ANGLE 0.42f
#define VIEW_ANGLE_AROUND 0.08f
#define CONTROLS_DEAD_ZONE 0.2f
#define CONTROLS_TURN_RADIANS_PER_SECOND 3.0f
#define CONTROLS_REST_MILLISECONDS 5000UL
#define CONTROLS_AWAY_MILLISECONDS 500UL

#define SPARTAN_MODEL "characters\\cyborg\\cyborg"
#define SPARTAN_ANIMATIONS "characters\\cyborg\\cyborg"
#define ELITE_MODEL "characters\\elite\\elite"
#define ELITE_SPECOPS_MODEL "characters\\elite\\elite_special\\elite_special"
#define ELITE_ANIMATIONS "characters\\elite\\elite"

static char const *const s_spartan_maps[] =
{
	"wizard.map",
	"bloodgulch.map",
	"beavercreek.map",
	"boardingaction.map",
	"chillout.map",
	"a10.map",
	"a30.map",
	"b40.map",
};

static char const *const s_elite_maps[] =
{
	"b40.map",
	"a30.map",
	"a50.map",
	"a10.map",
	"c10.map",
	"c20.map",
	"c40.map",
	"d20.map",
	"d40.map",
};

struct held_weapon_spec
{
	char const *model;
	char const *weapon_class;
	char const *display_name;
};

static struct held_weapon_spec const s_spartan_weapons[] =
{
	{ "weapons\\assault rifle\\assault rifle", "rifle", "ASSAULT RIFLE" },
	{ "weapons\\plasma rifle\\plasma rifle", "rifle", "PLASMA RIFLE" },
	{ "weapons\\pistol\\pistol", "pistol", "M6D PISTOL" },
	{ "weapons\\shotgun\\shotgun", "rifle", "M90 SHOTGUN" },
	{ "weapons\\ball\\ball", "pistol", "ODDBALL" },
};

static struct held_weapon_spec const s_elite_weapons[] =
{
	{ "weapons\\plasma rifle\\plasma rifle", "pistol", "PLASMA RIFLE" },
	{ "weapons\\plasma pistol\\plasma pistol", "pistol", "PLASMA PISTOL" },
	{ "weapons\\needler\\needler", "pistol", "NEEDLER" },
	{ "weapons\\energy sword\\energy sword", "sword", "ENERGY SWORD" },
};

/* ---------- structures */

struct cache_file_tag_instance
{
	long group_tag;
	long parent_group_tags[2];
	long tag_index;
	char *name;
	void *base_address;
	unsigned long unused[2];
};

struct tags_header
{
	struct cache_file_tag_instance *tag_instances;
	long scenario_tag_index;
	unsigned long checksum;
	long tag_count;
};

struct map_header
{
	unsigned long header_signature;
	long version;
	long file_length;
	byte reservedC[4];
	long tag_data_offset;
	long tag_data_size;
};

/* (models.c's) */
struct model_geometry
{
	byte reserved[0x24];
	struct tag_block parts;
};

struct model_geometry_part
{
	unsigned long flags;
	short shader_index;
	char previous_part_index;
	char next_part_index;
	short centroid_primary_node_index;
	short centroid_secondary_node_index;
	real centroid_primary_node_weight;
	real centroid_secondary_node_weight;
	real_point3d centroid;
	struct tag_block uncompressed_vertices;
	struct tag_block compressed_vertices;
	struct tag_block triangles;
	struct triangle_buffer triangle_buffer;
	struct vertex_buffer vertex_buffer;
};

typedef char verify_menu_chief_part_size[sizeof(struct model_geometry_part) == 0x68 ? 1 : -1];

struct kept_model
{
	long tag_index;
	struct model *model;
	real_matrix4x3 nodes[MAXIMUM_NODES_PER_MODEL];
	long node_count;
};

struct held_stance
{
	struct animation_graph_weapon_class const *weapon_class;
	struct animation const *idle;
	struct animation const *ready;
	struct animation const *walk;
};

struct kept_picture
{
	struct bitmap_data const *bitmap;
	void *pixels;
	long size;
};

struct kept_tag_entry
{
	short kit_index;
	long source_absolute;
};

struct species_kit
{
	boolean loaded;
	boolean ready;
	boolean failed;
	char donor_map_name[64];
	byte *file;
	long file_size;
	byte *tags;
	unsigned long tags_size;
	struct cache_file_tag_instance const *source_instances;
	long source_count;
	struct kept_model body;
	struct kept_model alt_body;
	boolean has_alt_body;
	long animations_index;
	struct kept_model weapons[MAXIMUM_KIT_WEAPONS];
	struct held_stance stances[MAXIMUM_KIT_WEAPONS];
	char const *weapon_names[MAXIMUM_KIT_WEAPONS];
	long weapon_count;
	real_point3d centre;
	real height;
};

/* ---------- globals */

static struct
{
	struct thread_reference *thread;
	long first_index;
	long first_salt;
	void *menu_instances;
	struct cache_file_tag_instance *instances;
	struct kept_tag_entry kept[MAXIMUM_KEPT_TAGS];
	long kept_count;
	struct kept_picture pictures[MAXIMUM_KEPT_PICTURES];
	long picture_count;
	struct species_kit kits[SPECIES_KIT_COUNT];
	short active_species;
	long held[SPECIES_KIT_COUNT];
	unsigned long held_since;
	struct real_orientation pose[MAXIMUM_NODES_PER_ANIMATION];
	struct real_orientation blended_from[MAXIMUM_NODES_PER_ANIMATION];
	unsigned long blended_since;
	boolean blending;
	boolean readying;
	boolean pose_valid;
	boolean controlled;
	real turned;
	unsigned long touched_at;
	unsigned long drawn_at;
	boolean north_down;
	boolean walking;
	unsigned long walking_since;
} chief;

/* ---------- helpers & address relocation */

static void rgb_set(real_rgb_color *color, real red, real green, real blue)
{
	color->red = red;
	color->green = green;
	color->blue = blue;
}

static void *moved(struct species_kit const *kit, void const *address, unsigned long size)
{
	unsigned long linked = (unsigned long)address;

	if (!kit || !kit->tags)
		return NULL;
	if (linked >= (unsigned long)kit->tags && linked - (unsigned long)kit->tags < kit->tags_size)
		return (void *)address;
	if (linked < TAGS_LINKED_ADDRESS || linked - TAGS_LINKED_ADDRESS > kit->tags_size ||
		size > kit->tags_size - (linked - TAGS_LINKED_ADDRESS))
	{
		return NULL;
	}
	return kit->tags + (linked - TAGS_LINKED_ADDRESS);
}

static struct tag_schema_group const *schema_of(long group_tag)
{
	struct tag_schema_group const *const *list;

	for (list = tag_schema_group_lists; *list; list++)
	{
		struct tag_schema_group const *group;

		for (group = *list; group->group_tag; group++)
		{
			if ((long)group->group_tag == group_tag)
				return group;
		}
	}
	return NULL;
}

static boolean group_kept(long group_tag)
{
	return group_tag == 'mode' || group_tag == 'antr' || group_tag == 'bitm' || group_tag == 'shdr';
}

static void fields_move(struct species_kit *kit, short kit_idx, byte *base, struct tag_schema_definition const *definition);

static long chief_tag_handle(long offset)
{
	unsigned long salt = (unsigned long)(chief.first_salt + offset) & 0xFFFFUL;

	if (salt == 0UL || salt == 0xFFFFUL)
		salt = 1UL;
	return (long)((salt << 16) | ((unsigned long)(chief.first_index + offset) & 0xFFFFUL));
}

static long tag_keep(struct species_kit *kit, short kit_idx, long source_index)
{
	long absolute = DATUM_INDEX_TO_ABSOLUTE_INDEX(source_index);
	struct cache_file_tag_instance const *source;
	struct tag_schema_group const *group;
	byte *data;
	long kept;

	if (!kit || source_index == NONE || absolute < 0 || absolute >= kit->source_count)
		return NONE;
	source = &kit->source_instances[absolute];
	if (source->tag_index != source_index ||
		(!group_kept(source->group_tag) && !group_kept(source->parent_group_tags[0]) &&
			!group_kept(source->parent_group_tags[1])))
	{
		return NONE;
	}
	for (kept = 0; kept < chief.kept_count; kept++)
	{
		if (chief.kept[kept].kit_index == kit_idx && chief.kept[kept].source_absolute == absolute)
			return chief_tag_handle(kept);
	}
	group = schema_of(source->group_tag);
	data = moved(kit, source->base_address, group ? (unsigned long)group->definition->size : 0);
	if (!group || !data || chief.kept_count >= MAXIMUM_KEPT_TAGS)
	{
		platform_log("menu chief: tag %ld (group %08lx) from kit %d cannot be kept",
			absolute, (unsigned long)source->group_tag, (int)kit_idx);
		kit->failed = TRUE;
		return NONE;
	}
	kept = chief.kept_count++;
	chief.kept[kept].kit_index = kit_idx;
	chief.kept[kept].source_absolute = absolute;
	fields_move(kit, kit_idx, data, group->definition);
	return chief_tag_handle(kept);
}

static void field_move(struct species_kit *kit, short kit_idx, byte *place, struct tag_schema_field const *field)
{
	switch (field->type)
	{
	case _tag_schema_block:
	{
		struct tag_schema_definition const *definition = field->definition;
		struct tag_block *block = (struct tag_block *)place;
		long index;

		block->definition = NULL;
		if (block->count <= 0)
		{
			block->count = 0;
			block->address = NULL;
			break;
		}
		block->address = moved(kit, block->address, (unsigned long)block->count * (unsigned long)definition->size);
		if (!block->address)
		{
			platform_log("menu chief: block %s in kit %d is outside tags", field->name, (int)kit_idx);
			block->count = 0;
			kit->failed = TRUE;
			break;
		}
		for (index = 0; index < block->count; index++)
			fields_move(kit, kit_idx, (byte *)block->address + index * definition->size, definition);
		break;
	}
	case _tag_schema_data:
	{
		struct tag_data *data = (struct tag_data *)place;

		data->definition = NULL;
		data->address = data->size > 0 ? moved(kit, data->address, (unsigned long)data->size) : NULL;
		if (!data->address)
			data->size = 0;
		break;
	}
	case _tag_schema_file_data:
	{
		struct tag_data *data = (struct tag_data *)place;

		data->definition = NULL;
		data->address = NULL;
		break;
	}
	case _tag_schema_reference:
	{
		struct tag_reference *reference = (struct tag_reference *)place;

		reference->name = "";
		reference->name_length = 0;
		reference->index = tag_keep(kit, kit_idx, reference->index);
		if (reference->index == NONE)
			reference->group_tag = NONE;
		break;
	}
	case _tag_schema_tag_index:
		*(long *)place = tag_keep(kit, kit_idx, *(long *)place);
		break;
	case _tag_schema_reset:
		if (field->size > 4)
			memset(place, 0, field->size);
		else
			memcpy(place, &field->target_offset, field->size);
		break;
	case _tag_schema_struct:
		fields_move(kit, kit_idx, place, field->definition);
		break;
	default:
		break;
	}
}

static void fields_move(struct species_kit *kit, short kit_idx, byte *base, struct tag_schema_definition const *definition)
{
	struct tag_schema_field const *field;

	for (field = definition->fields; field->type != _tag_schema_terminator && !kit->failed; field++)
	{
		long index;

		for (index = 0; index < field->count; index++)
			field_move(kit, kit_idx, base + field->offset + index * field->size, field);
	}
}

/* ---------- vertex, triangle, and bitmap buffers */

static boolean part_buffers_make(struct species_kit const *kit, struct model_geometry_part *part)
{
	struct vertex_buffer *vertices = &part->vertex_buffer;
	struct triangle_buffer *triangles = &part->triangle_buffer;
	long vertex_size = rasterizer_geometry_get_vertex_size(vertices->type);
	long index_count = triangles->type == _triangle_buffer_type_precompiled_strip ?
		triangles->count + 2 : 3 * triangles->count;
	byte *vertex_d3d = moved(kit, vertices->hardware_format, D3D_BUFFER_DATA_OFFSET + 4);
	void *vertex_data = vertex_d3d ?
		moved(kit, *(void **)(vertex_d3d + D3D_BUFFER_DATA_OFFSET), (unsigned long)vertices->count * (unsigned long)vertex_size) :
		NULL;
	void *index_data = moved(kit, triangles->base_address, (unsigned long)index_count * sizeof(word));
	long vertex_type = vertices->type;
	short triangle_type = triangles->type;
	long vertex_count = vertices->count;
	long triangle_count = triangles->count;

	memset(vertices, 0, sizeof(*vertices));
	memset(triangles, 0, sizeof(*triangles));
	if (!vertex_data || !index_data)
		return FALSE;
	return rasterizer_vertex_buffer_new(vertices, vertex_type, vertex_count, vertex_data, vertex_count * vertex_size) &&
		rasterizer_triangle_buffer_new(triangles, triangle_type, triangle_count, index_data);
}

static boolean geometry_make(struct species_kit const *kit, struct model *model)
{
	long geometry_index;

	if (!model)
		return FALSE;
	for (geometry_index = 0; geometry_index < model->geometries.count; geometry_index++)
	{
		struct model_geometry *geometry = (struct model_geometry *)model->geometries.address + geometry_index;
		long part_index;

		for (part_index = 0; part_index < geometry->parts.count; part_index++)
		{
			if (!part_buffers_make(kit, (struct model_geometry_part *)geometry->parts.address + part_index))
			{
				platform_log("menu chief: geometry %ld part %ld missing buffers", geometry_index, part_index);
				return FALSE;
			}
		}
	}
	return TRUE;
}

static void geometry_delete(struct model *model)
{
	long geometry_index;

	if (!model)
		return;
	for (geometry_index = 0; geometry_index < model->geometries.count; geometry_index++)
	{
		struct model_geometry *geometry = (struct model_geometry *)model->geometries.address + geometry_index;
		long part_index;

		for (part_index = 0; part_index < geometry->parts.count; part_index++)
		{
			struct model_geometry_part *part = (struct model_geometry_part *)geometry->parts.address + part_index;

			if (part->vertex_buffer.hardware_format)
				rasterizer_vertex_buffer_delete(&part->vertex_buffer);
			if (part->triangle_buffer.hardware_format)
				rasterizer_triangle_buffer_delete(&part->triangle_buffer);
		}
	}
}

static boolean pictures_keep(struct species_kit const *kit, struct bitmap_group *group, long tag_index)
{
	long index;

	if (!group)
		return FALSE;
	for (index = 0; index < group->bitmaps.count; index++)
	{
		struct bitmap_data *bitmap = (struct bitmap_data *)group->bitmaps.address + index;
		struct kept_picture *picture;

		bitmap->tag_index = tag_index;
		bitmap->cache_block_index = NONE;
		bitmap->hardware_format = NULL;
		bitmap->base_address = NULL;
		if (bitmap->pixels_size == 0)
			continue;
		if (chief.picture_count >= MAXIMUM_KEPT_PICTURES || bitmap->pixels_offset < 0 || bitmap->pixels_size < 0 ||
			bitmap->pixels_size > kit->file_size - bitmap->pixels_offset)
		{
			return FALSE;
		}
		picture = &chief.pictures[chief.picture_count];
		picture->pixels = malloc((size_t)bitmap->pixels_size);
		if (!picture->pixels)
			return FALSE;
		memcpy(picture->pixels, kit->file + bitmap->pixels_offset, (size_t)bitmap->pixels_size);
		picture->bitmap = bitmap;
		picture->size = bitmap->pixels_size;
		chief.picture_count++;
	}
	return TRUE;
}

boolean menu_chief_bitmap_read(struct bitmap_data *bitmap, void *buffer)
{
	long index;

	if (!bitmap || !buffer || (!chief.kits[0].ready && !chief.kits[1].ready))
		return FALSE;
	for (index = 0; index < chief.picture_count; index++)
	{
		if (chief.pictures[index].bitmap == bitmap)
		{
			memcpy(buffer, chief.pictures[index].pixels, (size_t)chief.pictures[index].size);
			return TRUE;
		}
	}
	return FALSE;
}

/* ---------- donor map reading */

static voidpf inflate_allocate(voidpf opaque, uInt items, uInt size)
{
	void *memory = malloc((size_t)items * size);

	(void)opaque;
	if (memory)
		memset(memory, 0, (size_t)items * size);
	return memory;
}

static void inflate_free(voidpf opaque, voidpf memory)
{
	(void)opaque;
	free(memory);
}

static boolean map_inflate(byte *to, unsigned long to_size, byte *from, unsigned long from_size)
{
	z_stream stream;
	boolean inflated = FALSE;

	memset(&stream, 0, sizeof(stream));
	stream.next_in = from;
	stream.avail_in = from_size;
	stream.next_out = to;
	stream.avail_out = to_size;
	stream.zalloc = inflate_allocate;
	stream.zfree = inflate_free;
	if (inflateInit(&stream) == Z_OK)
	{
		inflated = inflate(&stream, Z_FINISH) == Z_STREAM_END && stream.total_out == to_size;
		inflateEnd(&stream);
	}
	return inflated;
}

static FILE *open_candidate_path(char const *path)
{
	FILE *fp = fopen(path, "rb");

	if (!fp)
	{
		char host_path[512];

		platform_translate_path(path, host_path, sizeof(host_path));
		fp = fopen(host_path, "rb");
	}
	return fp;
}

static byte *kit_read_donor_file(char const *map_name, long *out_size)
{
	char candidates[4][320];
	FILE *stream = NULL;
	byte *packed = NULL;
	byte *file = NULL;
	struct map_header header;
	long packed_size = 0;
	int c;

	snprintf(candidates[0], sizeof(candidates[0]), "%s%s", cache_files_map_directory(), map_name);
	snprintf(candidates[1], sizeof(candidates[1]), "maps/%s", map_name);
	snprintf(candidates[2], sizeof(candidates[2]), "Faber_data/cached_tags/xbox_cache/%s", map_name);
	snprintf(candidates[3], sizeof(candidates[3]), "xbox_cache/%s", map_name);

	for (c = 0; c < 4; c++)
	{
		stream = open_candidate_path(candidates[c]);
		if (stream)
			break;
	}
	if (!stream)
		return NULL;

	fseek(stream, 0, SEEK_END);
	packed_size = ftell(stream);
	fseek(stream, 0, SEEK_SET);
	if (packed_size > MAP_HEADER_BYTES && (packed = malloc((size_t)packed_size)) != NULL &&
		fread(packed, 1, (size_t)packed_size, stream) == (size_t)packed_size)
	{
		memcpy(&header, packed, sizeof(header));
		/* Accept only Xbox maps (version 5, 'head' signature) linked at 0x803A6000. */
		if (header.header_signature == 'head' && header.version == 5)
		{
			if (header.file_length == packed_size)
			{
				fclose(stream);
				*out_size = packed_size;
				return packed;
			}
			if (header.file_length > MAP_HEADER_BYTES && (file = malloc((size_t)header.file_length)) != NULL)
			{
				memcpy(file, packed, MAP_HEADER_BYTES);
				if (!map_inflate(file + MAP_HEADER_BYTES, (unsigned long)(header.file_length - MAP_HEADER_BYTES),
						packed + MAP_HEADER_BYTES, (unsigned long)(packed_size - MAP_HEADER_BYTES)))
				{
					free(file);
					file = NULL;
				}
				else
				{
					*out_size = header.file_length;
				}
			}
		}
	}
	fclose(stream);
	if (packed)
		free(packed);
	return file;
}

static long source_find(struct species_kit const *kit, long group_tag, char const *wanted)
{
	long index;

	for (index = 0; index < kit->source_count; index++)
	{
		char const *name = moved(kit, kit->source_instances[index].name, 1);

		if (kit->source_instances[index].group_tag == group_tag && name && !strcmp(name, wanted))
			return kit->source_instances[index].tag_index;
	}
	return NONE;
}

static void *kept_data(struct species_kit const *kit, short kit_idx, long tag_index, unsigned long size)
{
	long kept = DATUM_INDEX_TO_ABSOLUTE_INDEX(tag_index) - chief.first_index;

	if (kept < 0 || kept >= chief.kept_count || chief.kept[kept].kit_index != kit_idx)
		return NULL;
	return moved(kit, kit->source_instances[chief.kept[kept].source_absolute].base_address, size);
}

static boolean model_keep(struct species_kit *kit, short kit_idx, struct kept_model *kept, char const *name)
{
	long index;

	kept->tag_index = tag_keep(kit, kit_idx, source_find(kit, 'mode', name));
	if (kit->failed || kept->tag_index == NONE)
		return FALSE;
	kept->model = kept_data(kit, kit_idx, kept->tag_index, sizeof(struct model));
	if (!kept->model)
		return FALSE;
	kept->node_count = MIN(kept->model->nodes.count, MAXIMUM_NODES_PER_MODEL);
	for (index = 0; index < kept->node_count; index++)
	{
		struct model_node *node = (struct model_node *)kept->model->nodes.address + index;

		matrix4x3_inverse(&node->runtime_default_inverse_matrix, &kept->nodes[index]);
	}
	return TRUE;
}

/* Match exact name first, then Halo CE Xbox suffix variants such as "stand pistol idle%0". */
static struct animation const *animation_named(struct animation_graph const *graph, char const *name)
{
	long index;
	size_t len;

	if (!graph || !name || !name[0])
		return NULL;
	for (index = 0; index < graph->animations.count; index++)
	{
		struct animation const *animation = (struct animation const *)graph->animations.address + index;

		if (!strcmp(animation->name, name))
			return animation;
	}
	len = strlen(name);
	for (index = 0; index < graph->animations.count; index++)
	{
		struct animation const *animation = (struct animation const *)graph->animations.address + index;

		if (!strncmp(animation->name, name, len) &&
			(animation->name[len] == '\0' || animation->name[len] == '%'))
		{
			return animation;
		}
	}
	return NULL;
}

static struct animation const *animation_find_fallback(struct animation_graph const *graph, char const *suffix)
{
	long index;
	size_t sfx_len;

	if (!graph || !suffix)
		return NULL;
	sfx_len = strlen(suffix);
	for (index = 0; index < graph->animations.count; index++)
	{
		struct animation const *anim = (struct animation const *)graph->animations.address + index;

		if (anim->frame_count > 0 && strstr(anim->name, suffix) != NULL && strlen(anim->name) >= sfx_len)
			return anim;
	}
	return NULL;
}

static struct animation const *find_stance_anim(
	struct animation_graph const *graph,
	char const *weapon_class,
	char const *action)
{
	static char const *const s_seats[] = { "stand", "alert" };
	static char const *const s_alt_cls[] = { "pistol", "rifle" };
	char name[64];
	int s, c;

	for (s = 0; s < 2; s++)
	{
		struct animation const *anim;

		snprintf(name, sizeof(name), "%s %s %s", s_seats[s], weapon_class, action);
		anim = animation_named(graph, name);
		if (anim && anim->frame_count > 0)
			return anim;
	}
	for (c = 0; c < 2; c++)
	{
		for (s = 0; s < 2; s++)
		{
			struct animation const *anim;

			snprintf(name, sizeof(name), "%s %s %s", s_seats[s], s_alt_cls[c], action);
			anim = animation_named(graph, name);
			if (anim && anim->frame_count > 0)
				return anim;
		}
	}
	return NULL;
}

static struct animation_graph_weapon_class const *find_weapon_class(
	struct animation_graph const *graph,
	char const *label)
{
	static char const *const s_seats[] = { "stand", "alert" };
	struct animation_graph_unit_seat const *seats;
	int s;

	if (!graph || graph->unit_seats.count <= 0)
		return NULL;
	seats = graph->unit_seats.address;
	for (s = 0; s < 2; s++)
	{
		long seat, idx;

		for (seat = 0; seat < graph->unit_seats.count; seat++)
		{
			struct animation_graph_weapon_class const *classes;

			if (strcmp(seats[seat].label, s_seats[s]) != 0)
				continue;
			classes = seats[seat].weapon_classes.address;
			for (idx = 0; idx < seats[seat].weapon_classes.count; idx++)
			{
				if (!strcmp(classes[idx].label, label))
					return &classes[idx];
			}
		}
	}
	for (s = 0; s < 2; s++)
	{
		long seat, idx;

		for (seat = 0; seat < graph->unit_seats.count; seat++)
		{
			struct animation_graph_weapon_class const *classes;

			if (strcmp(seats[seat].label, s_seats[s]) != 0)
				continue;
			classes = seats[seat].weapon_classes.address;
			for (idx = 0; idx < seats[seat].weapon_classes.count; idx++)
			{
				if (!strcmp(classes[idx].label, "pistol") || !strcmp(classes[idx].label, "rifle"))
					return &classes[idx];
			}
			if (seats[seat].weapon_classes.count > 0)
				return &classes[0];
		}
	}
	return NULL;
}

static boolean kit_load_from_map(
	short kit_idx,
	char const *map_name,
	char const *body_path,
	char const *alt_body_path,
	char const *antr_path,
	struct held_weapon_spec const *specs,
	long spec_count,
	real height,
	real cx,
	real cy,
	real cz)
{
	struct species_kit *kit = &chief.kits[kit_idx];
	long prev_kept = chief.kept_count;
	long prev_pics = chief.picture_count;
	struct map_header header;
	struct tags_header const *tags_header;
	struct animation_graph const *graph;
	long i;

	memset(kit, 0, sizeof(*kit));
	kit->animations_index = NONE;
	kit->file = kit_read_donor_file(map_name, &kit->file_size);
	if (!kit->file)
		goto fail;

	memcpy(&header, kit->file, sizeof(header));
	if (header.tag_data_offset < MAP_HEADER_BYTES ||
		header.tag_data_size <= (long)sizeof(*tags_header) ||
		header.tag_data_size > kit->file_size - header.tag_data_offset)
	{
		goto fail;
	}
	kit->tags_size = (unsigned long)header.tag_data_size;
	kit->tags = malloc(kit->tags_size);
	if (!kit->tags)
		goto fail;
	memcpy(kit->tags, kit->file + header.tag_data_offset, kit->tags_size);
	tags_header = (struct tags_header const *)kit->tags;
	kit->source_count = tags_header->tag_count;
	kit->source_instances = kit->source_count > 0 ?
		moved(kit, tags_header->tag_instances, (unsigned long)kit->source_count * sizeof(*kit->source_instances)) : NULL;
	if (!kit->source_instances)
		goto fail;

	if (!model_keep(kit, kit_idx, &kit->body, body_path))
		goto fail;

	/* Optional SpecOps Elite alternate model (kept non-fatal if absent in e.g. a30.map). */
	if (alt_body_path && source_find(kit, 'mode', alt_body_path) != NONE)
	{
		long mark_kept = chief.kept_count;
		if (model_keep(kit, kit_idx, &kit->alt_body, alt_body_path) &&
			kit->alt_body.node_count == kit->body.node_count)
		{
			kit->has_alt_body = TRUE;
		}
		else
		{
			kit->failed = FALSE;
			chief.kept_count = mark_kept;
			memset(&kit->alt_body, 0, sizeof(kit->alt_body));
		}
	}

	kit->animations_index = tag_keep(kit, kit_idx, source_find(kit, 'antr', antr_path));
	if (kit->failed || kit->animations_index == NONE)
		goto fail;
	graph = kept_data(kit, kit_idx, kit->animations_index, sizeof(*graph));
	if (!graph || graph->unit_seats.count <= 0)
		goto fail;

	for (i = 0; i < spec_count && kit->weapon_count < MAXIMUM_KIT_WEAPONS; i++)
	{
		long slot = kit->weapon_count;
		long mark_kept = chief.kept_count;
		struct held_stance *st = &kit->stances[slot];

		if (source_find(kit, 'mode', specs[i].model) == NONE)
			continue;
		if (!model_keep(kit, kit_idx, &kit->weapons[slot], specs[i].model))
		{
			kit->failed = FALSE;
			chief.kept_count = mark_kept;
			memset(&kit->weapons[slot], 0, sizeof(kit->weapons[slot]));
			continue;
		}
		st->weapon_class = find_weapon_class(graph, specs[i].weapon_class);
		st->idle = find_stance_anim(graph, specs[i].weapon_class, "idle");
		if (!st->idle)
			st->idle = animation_find_fallback(graph, "idle");
		st->ready = find_stance_anim(graph, specs[i].weapon_class, "ready");
		st->walk = find_stance_anim(graph, specs[i].weapon_class, "move-front");
		if (!st->weapon_class || !st->idle || st->idle->frame_count <= 0)
		{
			chief.kept_count = mark_kept;
			memset(&kit->weapons[slot], 0, sizeof(kit->weapons[slot]));
			memset(st, 0, sizeof(*st));
			continue;
		}
		kit->weapon_names[slot] = specs[i].display_name;
		kit->weapon_count++;
	}
	if (kit->weapon_count <= 0)
		goto fail;

	for (i = prev_kept; i < chief.kept_count; i++)
	{
		struct cache_file_tag_instance const *source = &kit->source_instances[chief.kept[i].source_absolute];

		if (source->group_tag == 'bitm' && !pictures_keep(kit,
				moved(kit, source->base_address, 0),
				chief_tag_handle(i)))
		{
			goto fail;
		}
	}

	kit->height = height;
	set_real_point3d(&kit->centre, cx, cy, cz);
	snprintf(kit->donor_map_name, sizeof(kit->donor_map_name), "%s", map_name);
	free(kit->file);
	kit->file = NULL;
	kit->loaded = TRUE;
	return TRUE;

fail:
	for (i = prev_pics; i < chief.picture_count; i++)
	{
		free(chief.pictures[i].pixels);
		chief.pictures[i].pixels = NULL;
	}
	chief.picture_count = prev_pics;
	chief.kept_count = prev_kept;
	if (kit->tags)
		free(kit->tags);
	if (kit->file)
		free(kit->file);
	memset(kit, 0, sizeof(*kit));
	kit->animations_index = NONE;
	return FALSE;
}

static unsigned long __stdcall chief_read_thread(void *input)
{
	unsigned long started = GetTickCount();
	int i;

	(void)input;
	for (i = 0; i < (int)(sizeof(s_spartan_maps) / sizeof(s_spartan_maps[0])); i++)
	{
		if (kit_load_from_map(
				0,
				s_spartan_maps[i],
				SPARTAN_MODEL,
				NULL,
				SPARTAN_ANIMATIONS,
				s_spartan_weapons,
				(long)(sizeof(s_spartan_weapons) / sizeof(s_spartan_weapons[0])),
				0.72f,
				0.0f,
				-0.025f,
				0.315f))
		{
			break;
		}
	}
	for (i = 0; i < (int)(sizeof(s_elite_maps) / sizeof(s_elite_maps[0])); i++)
	{
		if (kit_load_from_map(
				1,
				s_elite_maps[i],
				ELITE_MODEL,
				ELITE_SPECOPS_MODEL,
				ELITE_ANIMATIONS,
				s_elite_weapons,
				(long)(sizeof(s_elite_weapons) / sizeof(s_elite_weapons[0])),
				0.84f,
				0.02f,
				-0.02f,
				0.39f))
		{
			break;
		}
	}

	platform_log("menu chief: loaded in %lu ms (spartan=%s:%s, elite=%s:%s, kept=%ld tags, pics=%ld)",
		GetTickCount() - started,
		chief.kits[0].loaded ? "ok" : "none",
		chief.kits[0].loaded ? chief.kits[0].donor_map_name : "-",
		chief.kits[1].loaded ? "ok" : "none",
		chief.kits[1].loaded ? chief.kits[1].donor_map_name : "-",
		chief.kept_count,
		chief.picture_count);
	return 0;
}

static void kit_forget_buffers(struct species_kit *kit)
{
	long w;

	if (!kit)
		return;
	if (kit->body.model)
		geometry_delete(kit->body.model);
	if (kit->has_alt_body && kit->alt_body.model)
		geometry_delete(kit->alt_body.model);
	for (w = 0; w < kit->weapon_count; w++)
	{
		if (kit->weapons[w].model)
			geometry_delete(kit->weapons[w].model);
	}
	if (kit->tags)
		free(kit->tags);
	if (kit->file)
		free(kit->file);
	memset(kit, 0, sizeof(*kit));
	kit->animations_index = NONE;
}

static void chief_forget(void)
{
	long index;
	int k;

	if (chief.thread)
	{
		while (!thread_has_exited(chief.thread))
			SwitchToThread();
		dispose_thread(chief.thread);
		chief.thread = NULL;
	}
	if (chief.instances)
	{
		for (k = 0; k < SPECIES_KIT_COUNT; k++)
			kit_forget_buffers(&chief.kits[k]);
		cache_files_set_tag_instances(chief.menu_instances, chief.first_index);
		free(chief.instances);
		chief.instances = NULL;
	}
	else
	{
		for (k = 0; k < SPECIES_KIT_COUNT; k++)
		{
			if (chief.kits[k].tags)
				free(chief.kits[k].tags);
			if (chief.kits[k].file)
				free(chief.kits[k].file);
			memset(&chief.kits[k], 0, sizeof(chief.kits[k]));
		}
	}
	for (index = 0; index < chief.picture_count; index++)
		free(chief.pictures[index].pixels);
	memset(&chief, 0, sizeof(chief));
}

void menu_chief_tags_loaded(char const *map_name)
{
	struct cache_file_tag_instance *menu_instances;
	long index, salt = 0;

	if (cache_files_loaded_scenario_type() != _scenario_type_main_menu &&
		(!map_name || _stricmp(map_name, "ui") != 0))
	{
		return;
	}
	memset(&chief, 0, sizeof(chief));
	chief.kits[0].animations_index = NONE;
	chief.kits[1].animations_index = NONE;
	menu_instances = cache_files_tag_instances(&chief.first_index);
	for (index = 0; index < chief.first_index; index++)
	{
		long instance_salt = (unsigned long)menu_instances[index].tag_index >> 16;

		if (instance_salt > salt)
			salt = instance_salt;
	}
	chief.first_salt = salt + 1;
	if (chief.first_salt <= 0 || chief.first_salt + MAXIMUM_KEPT_TAGS >= 0xFFFF)
		chief.first_salt = 1;
	chief.menu_instances = menu_instances;
	if (!create_thread(1, chief_read_thread, NULL, &chief.thread))
		chief.thread = NULL;
}

static boolean kit_make_buffers(struct species_kit *kit)
{
	long w;

	if (!kit->loaded)
		return FALSE;
	if (!geometry_make(kit, kit->body.model))
		return FALSE;
	if (kit->has_alt_body && !geometry_make(kit, kit->alt_body.model))
		kit->has_alt_body = FALSE;
	for (w = 0; w < kit->weapon_count; w++)
	{
		if (!geometry_make(kit, kit->weapons[w].model))
			return FALSE;
	}
	kit->ready = TRUE;
	return TRUE;
}

static boolean chief_finish(void)
{
	long count, index;
	struct cache_file_tag_instance *menu_instances;
	unsigned long started;
	int k;

	if (chief.kits[0].ready || chief.kits[1].ready)
		return TRUE;
	if (!chief.thread || !thread_has_exited(chief.thread))
		return FALSE;
	dispose_thread(chief.thread);
	chief.thread = NULL;
	started = GetTickCount();

	menu_instances = cache_files_tag_instances(&count);
	if (chief.kept_count <= 0 || (!chief.kits[0].loaded && !chief.kits[1].loaded) ||
		(void *)menu_instances != chief.menu_instances || count != chief.first_index)
	{
		goto failed;
	}
	chief.instances = malloc((size_t)(count + chief.kept_count) * sizeof(*chief.instances));
	if (!chief.instances)
		goto failed;
	memcpy(chief.instances, menu_instances, (size_t)count * sizeof(*chief.instances));
	for (index = 0; index < chief.kept_count; index++)
	{
		short kit_idx = chief.kept[index].kit_index;
		struct species_kit const *kit = &chief.kits[kit_idx];
		struct cache_file_tag_instance const *source = &kit->source_instances[chief.kept[index].source_absolute];
		struct cache_file_tag_instance *instance = &chief.instances[count + index];

		*instance = *source;
		instance->tag_index = chief_tag_handle(index);
		instance->name = moved(kit, source->name, 1);
		instance->base_address = moved(kit, source->base_address, 0);
	}
	for (k = 0; k < SPECIES_KIT_COUNT; k++)
	{
		if (chief.kits[k].loaded)
			kit_make_buffers(&chief.kits[k]);
	}
	if (!chief.kits[0].ready && !chief.kits[1].ready)
		goto failed;
	cache_files_set_tag_instances(chief.instances, count + chief.kept_count);
	chief.held_since = GetTickCount();
	platform_log("menu chief: GPU buffers created in %lu ms (spartan=%d, elite=%d)",
		GetTickCount() - started, (int)chief.kits[0].ready, (int)chief.kits[1].ready);
	return TRUE;

failed:
	platform_log("menu chief: failed to append donor tags to ui.map");
	chief_forget();
	return FALSE;
}

void menu_chief_tags_unloaded(void)
{
	chief_forget();
}

/* ---------- animation & pose helpers */

static void animation_pose(
	struct kept_model const *body,
	struct animation const *animation,
	unsigned long milliseconds,
	struct real_orientation *pose)
{
	struct real_orientation next[MAXIMUM_NODES_PER_ANIMATION];
	unsigned long ticks = milliseconds * ANIMATION_FRAMES_PER_SECOND;
	long frame = (long)((ticks / 1000UL) % (unsigned long)animation->frame_count);
	long fraction = (long)(ticks % 1000UL);

	animation_get_node_orientations(body->model, animation, (short)frame, pose);
	animation_get_node_orientations(body->model, animation,
		(short)((frame + 1) % animation->frame_count), next);
	interpolate_node_orientations((short)body->node_count, pose, next, (short)(fraction - 1), 1000);
	memcpy(pose, next, (size_t)body->node_count * sizeof(*pose));
}

static void pose_blend_begin(unsigned long now)
{
	if (!chief.pose_valid)
		return;
	memcpy(chief.blended_from, chief.pose, sizeof(chief.pose));
	chief.blended_since = now;
	chief.blending = TRUE;
}

static void weapon_next(short sp, unsigned long now)
{
	struct species_kit const *kit = &chief.kits[sp];
	long held;

	if (kit->weapon_count <= 0)
		return;
	chief.held[sp] = (chief.held[sp] + 1) % kit->weapon_count;
	held = chief.held[sp];
	chief.held_since = now;
	chief.readying = kit->stances[held].ready != NULL && !chief.walking;
	pose_blend_begin(now);
}

static void chief_controls(short sp, boolean controlled)
{
	struct species_kit const *kit = &chief.kits[sp];
	long held = chief.held[sp] % MAX(kit->weapon_count, 1L);
	unsigned long now = GetTickCount();
	unsigned long since_drawn = now - chief.drawn_at;
	real turn = 0.0f;
	boolean north = FALSE;
	boolean wanted;
	short controller;

	if (!overlay_menu_open())
	{
		for (controller = 0; controller < MAXIMUM_GAMEPADS; controller++)
		{
			struct gamepad_state const *gamepad = input_get_gamepad_state(controller);

			if (!gamepad)
				continue;
			turn += gamepad->sticks[_gamepad_stick_right].x / 32767.0f;
			north |= gamepad->buttons[FIRST_GAMEPAD_ANALOG_BUTTON + _gamepad_analog_button_y] > 0;
		}
	}
	if (turn > -CONTROLS_DEAD_ZONE && turn < CONTROLS_DEAD_ZONE)
		turn = 0.0f;
	chief.drawn_at = now;
	if (controlled != chief.controlled || since_drawn >= CONTROLS_AWAY_MILLISECONDS)
	{
		chief.controlled = controlled;
		chief.turned = 0.0f;
		chief.touched_at = now;
		chief.north_down = north;
		if (chief.walking)
		{
			chief.walking = FALSE;
			pose_blend_begin(now);
		}
		return;
	}
	if (!controlled)
		return;
	if (turn != 0.0f || (north && !chief.north_down))
	{
		chief.touched_at = now;
		if (chief.walking)
		{
			chief.walking = FALSE;
			pose_blend_begin(now);
		}
		chief.turned += turn * CONTROLS_TURN_RADIANS_PER_SECOND * since_drawn / 1000.0f;
		if (north && !chief.north_down)
			weapon_next(sp, now);
	}
	chief.north_down = north;
	wanted = ((now - chief.touched_at) / CONTROLS_REST_MILLISECONDS) % 2 == 1 &&
		kit->stances[held].walk != NULL && !chief.readying;
	if (wanted != chief.walking)
	{
		chief.walking = wanted;
		chief.walking_since = now;
		pose_blend_begin(now);
	}
}

static void pose_update(struct species_kit const *kit, short sp, struct kept_model const *body, real_matrix4x3 *nodes)
{
	static real_point3d const origin = { 0.0f, 0.0f, 0.0f };
	static real_vector3d const up = { 0.0f, 0.0f, 1.0f };
	real_vector3d forward;
	struct real_orientation pose[MAXIMUM_NODES_PER_ANIMATION];
	struct held_stance const *stance;
	unsigned long now = GetTickCount();
	unsigned long elapsed = now - chief.held_since;
	unsigned long ready_milliseconds;

	if (elapsed >= HELD_MILLISECONDS)
	{
		weapon_next(sp, now);
		elapsed = 0;
	}
	stance = &kit->stances[chief.held[sp] % MAX(kit->weapon_count, 1L)];
	ready_milliseconds = stance->ready ?
		(unsigned long)stance->ready->frame_count * 1000UL / ANIMATION_FRAMES_PER_SECOND : 0;
	if (chief.readying && elapsed >= ready_milliseconds)
	{
		chief.readying = FALSE;
		pose_blend_begin(now);
	}
	if (chief.readying && stance->ready)
		animation_pose(body, stance->ready, elapsed, pose);
	else if (chief.walking && stance->walk)
		animation_pose(body, stance->walk, now - chief.walking_since, pose);
	else
		animation_pose(body, stance->idle, elapsed, pose);

	if (chief.blending)
	{
		unsigned long blended = now - chief.blended_since;

		if (blended < BLEND_MILLISECONDS)
		{
			interpolate_node_orientations((short)body->node_count, chief.blended_from, pose,
				(short)(blended * 1000UL / BLEND_MILLISECONDS), 1001);
		}
		else
		{
			chief.blending = FALSE;
		}
	}
	memcpy(chief.pose, pose, sizeof(chief.pose));
	chief.pose_valid = TRUE;
	forward.i = (real)cos(chief.turned);
	forward.j = (real)sin(chief.turned);
	forward.k = 0.0f;
	animation_graph_node_matrices_from_orientations(kit->animations_index, nodes, pose, &origin, &forward, &up);
}

static boolean marker_matrix(
	struct kept_model const *kept,
	char const *name,
	real_matrix4x3 const *nodes,
	struct object_marker *marker)
{
	return name && name[0] &&
		model_get_marker_by_name(kept->tag_index, name, NULL, NULL, 0, nodes, FALSE, marker, 1) > 0;
}

static void weapon_attach(
	struct kept_model const *body,
	struct held_stance const *stance,
	struct kept_model const *weapon,
	real_matrix4x3 *body_nodes,
	real_matrix4x3 *weapon_nodes,
	boolean other_hand)
{
	struct object_marker hand, grip;
	real_matrix4x3 root, inverse;
	long index;

	if (!marker_matrix(body, stance->weapon_class->hand_marker_name, body_nodes, &hand))
		matrix4x3_identity(&hand.matrix);
	root = hand.matrix;
	if (marker_matrix(weapon, stance->weapon_class->grip_marker_name, weapon->nodes, &grip))
	{
		matrix4x3_inverse(&grip.matrix, &inverse);
		matrix4x3_multiply(&hand.matrix, &inverse, &root);
	}
	for (index = 0; index < weapon->node_count; index++)
		matrix4x3_multiply(&root, &weapon->nodes[index], &weapon_nodes[index]);
	if (!other_hand)
		return;
	for (index = 0; index < stance->weapon_class->ik_points.count; index++)
	{
		struct animation_graph_ik_point const *point =
			(struct animation_graph_ik_point const *)stance->weapon_class->ik_points.address + index;
		struct object_marker hand_marker, grip_marker;

		if (marker_matrix(body, point->marker_name, body_nodes, &hand_marker) &&
			marker_matrix(weapon, point->attached_to_marker_name, weapon_nodes, &grip_marker))
		{
			struct model_node const *nodes = body->model->nodes.address;
			short hand_node = hand_marker.node_index;
			short parent_node = nodes[hand_node].parent_node_index;
			short grandparent_node = parent_node != NONE ? nodes[parent_node].parent_node_index : NONE;

			if (grandparent_node != NONE)
			{
				real_matrix4x3 desired;

				matrix4x3_inverse(&hand_marker.node_matrix, &desired);
				matrix4x3_multiply(&grip_marker.matrix, &desired, &desired);
				inverse_kinematics_adjust_matrices(&desired, &body_nodes[grandparent_node],
					&body_nodes[parent_node], &body_nodes[hand_node]);
			}
		}
	}
}

static void build_region_perms(
	struct kept_model const *body,
	struct faber_armor_loadout const *loadout,
	short sp,
	char *out_perms)
{
	long r;

	memset(out_perms, 0, MAXIMUM_REGIONS_PER_MODEL);
	if (!body || !body->model || !loadout)
		return;
	for (r = 0; r < body->model->regions.count && r < MAXIMUM_REGIONS_PER_MODEL; r++)
	{
		struct model_region const *reg = (struct model_region const *)body->model->regions.address + r;
		long perm_count = MAX(reg->permutations.count, 1L);
		long want = 0;

		if (sp == 1)
		{
			if (_stricmp(reg->name, "arms") == 0)
				want = loadout->region_perms[0];
			else if (_stricmp(reg->name, "head") == 0)
				want = loadout->region_perms[1];
			else if (_stricmp(reg->name, "legs") == 0)
				want = loadout->region_perms[2];
			else if (_stricmp(reg->name, "torso") == 0)
				want = loadout->region_perms[3];
		}
		else if (r < FABER_ARMOR_REGION_SLOTS)
		{
			want = loadout->region_perms[r];
		}
		out_perms[r] = (char)PIN(want, 0L, perm_count - 1L);
	}
}

/* ---------- public drawing & interactive controls */

boolean menu_chief_species_ready(short species)
{
	short sp = (species == _faber_species_elite) ? 1 : 0;

	if (!chief_finish())
		return FALSE;
	return chief.kits[sp].ready;
}

void menu_chief_rotate_by(real delta_radians)
{
	unsigned long now = GetTickCount();

	chief.touched_at = now;
	if (chief.walking)
	{
		chief.walking = FALSE;
		pose_blend_begin(now);
	}
	chief.turned += delta_radians;
}

void menu_chief_cycle_weapon(short species)
{
	short sp = (species == _faber_species_elite) ? 1 : 0;
	unsigned long now = GetTickCount();

	if (!chief.kits[sp].ready)
		return;
	chief.touched_at = now;
	weapon_next(sp, now);
}

char const *menu_chief_current_weapon_name(short species)
{
	short sp = (species == _faber_species_elite) ? 1 : 0;
	struct species_kit const *kit = &chief.kits[sp];
	long idx;

	if (!kit->ready || kit->weapon_count <= 0)
		return NULL;
	idx = chief.held[sp] % kit->weapon_count;
	return kit->weapon_names[idx];
}

boolean menu_chief_draw_loadout(
	short x0,
	short y0,
	short x1,
	short y1,
	struct faber_armor_loadout const *loadout,
	boolean controlled)
{
	struct render_camera saved_render_camera, saved_rasterizer_camera;
	struct render_frustum saved_render_frustum, saved_rasterizer_frustum;
	real_rgb_color colors[MAXIMUM_CHANGE_COLORS_PER_MODEL];
	real_rgb_color white[MAXIMUM_CHANGE_COLORS_PER_MODEL];
	char region_perms[MAXIMUM_REGIONS_PER_MODEL];
	real_matrix4x3 body_nodes[MAXIMUM_NODES_PER_ANIMATION];
	real_matrix4x3 weapon_nodes[MAXIMUM_NODES_PER_MODEL];
	struct render_lighting lighting;
	rectangle2d panel;
	short sp = (loadout && loadout->species == _faber_species_elite) ? 1 : 0;
	struct species_kit const *kit;
	struct kept_model const *body;
	real distance;
	real look_y;
	long index;
	short ui_off;

	if (x1 <= x0 || y1 <= y0 || !chief_finish())
		return FALSE;

	firefight_stats_poll_cosmetics_live();

	kit = &chief.kits[sp];
	if (!kit->ready)
		return FALSE;

	if (chief.active_species != sp)
	{
		chief.active_species = sp;
		chief.pose_valid = FALSE;
		chief.blending = FALSE;
		chief.readying = FALSE;
		chief.walking = FALSE;
		chief.held_since = GetTickCount();
	}

	body = &kit->body;
	if (sp == 1 && loadout && loadout->elite_preset == _elite_preset_specops && kit->has_alt_body)
		body = &kit->alt_body;

	saved_render_camera = render.camera;
	saved_render_frustum = render.frustum;
	saved_rasterizer_camera = global_window_parameters.camera;
	saved_rasterizer_frustum = global_window_parameters.frustum;

	ui_off = (short)halo_screen_ui_offset_current();
	/* Keep camera Y target consistent across Select Profile, Edit Profile, and Change Colour */
	look_y = kit->centre.y;
	{
		struct ui_theme_overlay_override const *ov = ui_theme_overlay_get("armor_showcase");

		if (ov && ov->hidden)
			return TRUE;
		panel.x0 = (short)(x0 + ui_off + (ov && ov->has_x ? ov->x : 0));
		panel.y0 = (short)(y0 + (ov && ov->has_y ? ov->y : 0));
		panel.x1 = (short)((ov && ov->has_w && ov->w > 16) ? (panel.x0 + ov->w) : (x1 + ui_off + (ov && ov->has_x ? ov->x : 0)));
		panel.y1 = (short)((ov && ov->has_h && ov->h > 16) ? (panel.y0 + ov->h) : (y1 + (ov && ov->has_y ? ov->y : 0)));
		hud_theme_record_rect("armor_showcase", 1,
			(short)(panel.x0 - ui_off), panel.y0,
			(short)(panel.x1 - ui_off), panel.y1);
	}
	distance = kit->height * 0.62f / (real)tan(VIEW_VERTICAL_ANGLE * 0.5f);
	render.camera.position.x = kit->centre.x + (real)cos(VIEW_ANGLE_AROUND) * distance;
	render.camera.position.y = look_y + (real)sin(VIEW_ANGLE_AROUND) * distance;
	render.camera.position.z = kit->centre.z;
	render.camera.forward.i = -(real)cos(VIEW_ANGLE_AROUND);
	render.camera.forward.j = -(real)sin(VIEW_ANGLE_AROUND);
	render.camera.forward.k = 0.0f;
	render.camera.up.i = 0.0f;
	render.camera.up.j = 0.0f;
	render.camera.up.k = 1.0f;
	render.camera.mirrored = FALSE;
	render.camera.vertical_field_of_view = VIEW_VERTICAL_ANGLE;
	render.camera.viewport_bounds = panel;
	render.camera.window_bounds = panel;
	render.camera.z_near = 0.05f;
	render.camera.z_far = 50.0f;
	global_window_parameters.camera = render.camera;
	render_camera_build_frustum(&render.camera, NULL, &render.frustum, TRUE);
	render_camera_build_frustum(&global_window_parameters.camera, NULL, &global_window_parameters.frustum, TRUE);

	halo_screen_ui_offset(FALSE);
	rasterizer_port_set_viewport(&panel);
	rasterizer_set_frustum_z(-1.0f, -1.0f);
	IDirect3DDevice8_Clear(global_d3d_device, 0, NULL, D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0, 1.0f, 0);

	memset(&lighting, 0, sizeof(lighting));
	rgb_set(&lighting.ambient_color, 0.45f, 0.45f, 0.5f);
	lighting.distant_light_count = 1;
	rgb_set(&lighting.distant_lights[0].color, 0.9f, 0.9f, 0.85f);
	set_real_vector3d(&lighting.distant_lights[0].direction, -0.7f, -0.5f, -0.5f);
	lighting.reflection_tint_color.alpha = 1.0f;
	lighting.reflection_tint_color.red = 0.5f;
	lighting.reflection_tint_color.green = 0.5f;
	lighting.reflection_tint_color.blue = 0.5f;

	if (loadout)
	{
		real_rgb_color primary_rgb = player_profile_get_rgb_color(PIN(loadout->primary_color, 0, 17));
		for (index = 0; index < MAXIMUM_CHANGE_COLORS_PER_MODEL; index++)
			colors[index] = primary_rgb;
	}
	else
	{
		colors[0] = player_profile_get_rgb_color(0);
		for (index = 1; index < MAXIMUM_CHANGE_COLORS_PER_MODEL; index++)
			colors[index] = colors[0];
	}
	for (index = 0; index < MAXIMUM_CHANGE_COLORS_PER_MODEL; index++)
		white[index] = *global_real_rgb_white;

	build_region_perms(body, loadout, sp, region_perms);

	chief_controls(sp, controlled);
	pose_update(kit, sp, body, body_nodes);
	{
		long held = chief.held[sp] % MAX(kit->weapon_count, 1L);
		struct kept_model const *weapon = &kit->weapons[held];

		weapon_attach(body, &kit->stances[held], weapon, body_nodes, weapon_nodes,
			!chief.readying && !chief.blending);
		rasterizer_transparent_geometry_begin();
		rasterizer_models_begin(TRUE);
		if (sp == 0 && loadout && loadout->visor_style > 0)
			faber_armor_visor_render_begin((short)loadout->visor_style, body->tag_index);
		render_model(body->tag_index, 1000.0f, body_nodes, region_perms, colors, NULL, &lighting, &kit->centre,
			kit->height, NULL, NONE, 0, RENDER_MODEL_MENU_FLAG);
		faber_armor_visor_render_end();
		render_model(weapon->tag_index, 1000.0f, weapon_nodes, NULL, white, NULL, &lighting, &kit->centre,
			kit->height, NULL, NONE, 0, RENDER_MODEL_MENU_FLAG);
		rasterizer_models_end();
		/* Flush queued schi/scex transparent geometry (Elite Energy Sword plasma blades, AR display, etc.). */
		rasterizer_transparent_geometry_draw(TRUE);
		rasterizer_transparent_geometry_draw(FALSE);
		rasterizer_transparent_geometry_stop();
	}

	halo_screen_ui_offset(ui_off != 0 ? 1 : 0);
	rasterizer_port_set_viewport(&saved_rasterizer_camera.viewport_bounds);
	render.camera = saved_render_camera;
	render.frustum = saved_render_frustum;
	global_window_parameters.camera = saved_rasterizer_camera;
	global_window_parameters.frustum = saved_rasterizer_frustum;
	rasterizer_set_frustum_z(-1.0f, -1.0f);
	return TRUE;
}

boolean menu_chief_draw(short x0, short y0, short x1, short y1, short color_index, boolean controlled)
{
	struct faber_armor_loadout lo;
	long pid = player_ui_get_edit_player_profile() ? player_ui_get_edit_profile_index() : NONE;

	firefight_stats_poll_cosmetics_live();
	faber_armor_get_loadout(pid, &lo);
	lo.primary_color = (byte)PIN(color_index, 0, 17);
	lo.secondary_color = lo.primary_color;
	return menu_chief_draw_loadout(x0, y0, x1, y1, &lo, controlled);
}
