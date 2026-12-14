/*
OCEM_TAG_EXT.H

OCEM v2 sidecar tag extension table ("OEXT", OCEM_CHUNK_TAG_EXT = 9).
Supports SHADER_PBR (0x0001, 108 B) and MODEL_RIG (0x0002, 40 B + palettes)
with explicit VISUAL_ONLY vs GAMEPLAY_SIM compatibility gating.
Zero engine-header dependencies; safe for inclusion by standalone build/test tools.
*/

#ifndef __OCEM_TAG_EXT_H
#define __OCEM_TAG_EXT_H

#include <stdint.h>

struct ocem_tag_ext_record_view
{
	uint32_t tag_index;
	uint32_t group_fourcc;
	uint16_t ext_type;
	uint8_t compat_class;
	uint8_t ext_version;
	uint32_t payload_offset;
	uint32_t payload_size;
};

struct ocem_tag_ext_build_record
{
	uint32_t tag_index;
	uint32_t group_fourcc;
	uint16_t ext_type;
	uint8_t compat_class;
	uint8_t ext_version;
	uint8_t const *payload;
	uint32_t payload_size;
};

struct ocem_tag_ext_table
{
	uint16_t flags;
	uint32_t record_count;
	struct ocem_tag_ext_record_view *records;
	uint8_t *blob;
	uint32_t blob_bytes;
};

struct ocem_ext_shader_pbr
{
	uint32_t pbr_flags;
	uint8_t channel_layout;
	uint8_t pad[3];
	uint32_t otex_page_ids[8];
	float scalars[17];
};

struct ocem_ext_model_rig_header
{
	uint32_t rig_flags;
	uint16_t total_node_count;
	uint16_t max_nodes_per_part;
	uint32_t palette_entry_count;
	float model_scale;
	float bounds_min[3];
	float bounds_max[3];
};

int ocem_tag_ext_pack(
	struct ocem_tag_ext_build_record const *records,
	uint32_t record_count,
	uint8_t **out_buf,
	uint32_t *out_bytes);

/* Unpacks "OEXT". Returns 1 on success, 0 on invalid/truncated data,
or -2 if !allow_sim and the table contains GAMEPLAY_SIM records/flag. */
int ocem_tag_ext_unpack(
	uint8_t const *buf,
	uint32_t bytes,
	int allow_sim,
	struct ocem_tag_ext_table *out);

void ocem_tag_ext_free(
	struct ocem_tag_ext_table *table);

struct ocem_tag_ext_record_view const *ocem_tag_ext_find(
	struct ocem_tag_ext_table const *table,
	uint32_t tag_index,
	uint16_t ext_type);

int ocem_tag_ext_write_shader_pbr(
	struct ocem_ext_shader_pbr const *pbr,
	uint8_t out_payload[108]);

int ocem_tag_ext_read_shader_pbr(
	struct ocem_tag_ext_table const *table,
	struct ocem_tag_ext_record_view const *rec,
	struct ocem_ext_shader_pbr *out_pbr);

int ocem_tag_ext_read_model_rig_header(
	struct ocem_tag_ext_table const *table,
	struct ocem_tag_ext_record_view const *rec,
	struct ocem_ext_model_rig_header *out_hdr);

int ocem_tag_ext_find_model_rig_palette(
	struct ocem_tag_ext_table const *table,
	struct ocem_tag_ext_record_view const *rec,
	uint16_t geometry_index,
	uint16_t part_index,
	uint16_t *out_nodes,
	uint16_t max_nodes,
	uint16_t *out_node_count);

#endif /* __OCEM_TAG_EXT_H */
