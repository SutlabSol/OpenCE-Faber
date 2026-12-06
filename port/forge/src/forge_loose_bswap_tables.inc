/* Auto-generated from Windows i686 tag_schema struct layouts for big->little endian loose Blam swapping. */
struct forge_loose_bswap_op { uint16_t width; uint16_t offset; uint16_t count; };
struct forge_loose_bswap_desc { char const *schema_name; uint16_t struct_size; struct forge_loose_bswap_op const *ops; };

static struct forge_loose_bswap_op const s_bswap_actor_definition[] = { {4u, 0u, 5u}, {2u, 20u, 2u}, {4u, 24u, 74u}, {4u, 324u, 70u}, {4u, 608u, 2u}, {2u, 616u, 4u}, {4u, 624u, 2u}, {2u, 632u, 2u}, {4u, 636u, 10u}, {2u, 676u, 2u}, {4u, 680u, 20u}, {2u, 760u, 2u}, {4u, 764u, 22u}, {2u, 852u, 2u}, {4u, 856u, 89u}, {4u, 1216u, 14u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_actor_palette[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_actor_starting_location[] = { {4u, 0u, 4u}, {2u, 16u, 1u}, {2u, 20u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_actor_variant_change_colors[] = { {4u, 0u, 8u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_actor_variant_definition[] = { {4u, 0u, 2u}, {4u, 12u, 3u}, {4u, 28u, 3u}, {4u, 44u, 8u}, {2u, 76u, 2u}, {4u, 80u, 6u}, {4u, 108u, 58u}, {2u, 340u, 2u}, {4u, 344u, 10u}, {2u, 384u, 4u}, {4u, 392u, 15u}, {4u, 456u, 2u}, {2u, 464u, 2u}, {4u, 468u, 3u}, {2u, 480u, 2u}, {4u, 484u, 10u}, {2u, 524u, 2u}, {4u, 528u, 8u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ai_animation_reference[] = { {4u, 32u, 1u}, {4u, 40u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ai_command[] = { {2u, 0u, 2u}, {4u, 4u, 2u}, {2u, 12u, 8u}, {4u, 28u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ai_command_list[] = { {4u, 32u, 3u}, {2u, 44u, 2u}, {4u, 48u, 1u}, {4u, 60u, 1u}, {4u, 72u, 2u}, {4u, 84u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ai_command_point[] = { {4u, 0u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ai_recording_reference[] = { {4u, 32u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ai_script_reference[] = { {4u, 32u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_animation[] = { {2u, 32u, 4u}, {4u, 40u, 1u}, {2u, 44u, 2u}, {4u, 48u, 1u}, {2u, 52u, 6u}, {2u, 66u, 1u}, {4u, 68u, 4u}, {4u, 92u, 15u}, {4u, 160u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_animation_graph[] = { {4u, 0u, 1u}, {4u, 12u, 1u}, {4u, 24u, 1u}, {4u, 36u, 1u}, {4u, 48u, 1u}, {4u, 60u, 1u}, {4u, 72u, 1u}, {4u, 84u, 1u}, {4u, 96u, 1u}, {2u, 100u, 2u}, {4u, 104u, 1u}, {4u, 116u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_animation_graph_device_animations[] = { {4u, 0u, 22u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_animation_graph_first_person_weapon_animations[] = { {4u, 0u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_animation_graph_ik_point[] = { {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_animation_graph_node[] = { {2u, 32u, 4u}, {4u, 40u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_animation_graph_object_overlay[] = { {2u, 0u, 4u}, {4u, 8u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_animation_graph_sound_reference[] = { {4u, 0u, 1u}, {4u, 8u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_animation_graph_unit_seat[] = { {4u, 32u, 2u}, {2u, 40u, 2u}, {4u, 44u, 2u}, {2u, 52u, 2u}, {4u, 56u, 3u}, {4u, 76u, 1u}, {4u, 88u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_animation_graph_weapon_animations[] = { {4u, 0u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_animation_graph_weapon_class[] = { {4u, 96u, 2u}, {2u, 104u, 2u}, {4u, 108u, 2u}, {2u, 116u, 2u}, {4u, 120u, 9u}, {4u, 164u, 1u}, {4u, 176u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_animation_graph_weapon_type[] = { {4u, 32u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_animation_index[] = { {2u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_antenna[] = { {4u, 32u, 1u}, {4u, 40u, 3u}, {4u, 56u, 36u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_antenna_vertex[] = { {4u, 0u, 10u}, {2u, 40u, 2u}, {4u, 44u, 21u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_auxilary_meter[] = { {2u, 0u, 2u}, {4u, 4u, 4u}, {2u, 20u, 2u}, {4u, 24u, 2u}, {2u, 32u, 2u}, {4u, 36u, 6u}, {4u, 64u, 6u}, {2u, 88u, 2u}, {4u, 92u, 3u}, {2u, 104u, 2u}, {4u, 108u, 1u}, {4u, 120u, 1u}, {2u, 124u, 2u}, {4u, 128u, 2u}, {2u, 136u, 2u}, {4u, 140u, 6u}, {4u, 168u, 6u}, {2u, 194u, 1u}, {2u, 198u, 1u}, {4u, 200u, 4u}, {4u, 224u, 25u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_auxilary_overlay[] = { {2u, 0u, 2u}, {4u, 4u, 2u}, {2u, 12u, 2u}, {4u, 16u, 6u}, {4u, 44u, 6u}, {2u, 68u, 2u}, {4u, 72u, 3u}, {2u, 84u, 2u}, {4u, 88u, 1u}, {4u, 100u, 1u}, {2u, 104u, 2u}, {4u, 108u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_biped[] = { {2u, 0u, 4u}, {4u, 8u, 6u}, {2u, 32u, 2u}, {4u, 36u, 5u}, {4u, 64u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_biped_contact_point[] = { {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_biped_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {4u, 380u, 1u}, {2u, 384u, 2u}, {4u, 388u, 2u}, {4u, 400u, 2u}, {2u, 408u, 4u}, {4u, 416u, 2u}, {4u, 488u, 4u}, {4u, 512u, 20u}, {4u, 596u, 2u}, {2u, 604u, 2u}, {4u, 608u, 11u}, {4u, 656u, 2u}, {2u, 664u, 2u}, {4u, 668u, 4u}, {4u, 692u, 1u}, {4u, 704u, 1u}, {2u, 708u, 4u}, {4u, 716u, 1u}, {4u, 728u, 1u}, {4u, 740u, 1u}, {4u, 752u, 7u}, {2u, 780u, 4u}, {4u, 788u, 1u}, {4u, 796u, 29u}, {4u, 916u, 84u}, {2u, 1252u, 2u}, {4u, 1256u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_bitmap_data[] = { {4u, 0u, 1u}, {2u, 4u, 10u}, {4u, 24u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_bitmap_group[] = { {2u, 0u, 4u}, {4u, 8u, 3u}, {2u, 20u, 4u}, {4u, 28u, 3u}, {4u, 48u, 3u}, {4u, 68u, 2u}, {2u, 76u, 4u}, {4u, 84u, 1u}, {4u, 96u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_bitmap_sequence[] = { {2u, 32u, 2u}, {4u, 36u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_bitmap_sprite[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_breakable_surface_particle_effect[] = { {4u, 0u, 1u}, {4u, 8u, 30u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_bsp2d_node[] = { {4u, 0u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_bsp2d_reference[] = { {4u, 0u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_bsp3d_node[] = { {4u, 0u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_bsp_switch_trigger_volume[] = { {2u, 0u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_camera_track[] = { {4u, 0u, 2u}, {4u, 16u, 8u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_camera_track_control_point[] = { {4u, 0u, 15u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_collision_bsp[] = { {4u, 0u, 1u}, {4u, 12u, 1u}, {4u, 24u, 1u}, {4u, 36u, 1u}, {4u, 48u, 1u}, {4u, 60u, 1u}, {4u, 72u, 1u}, {4u, 84u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_collision_edge[] = { {4u, 0u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_collision_leaf[] = { {2u, 0u, 2u}, {4u, 4u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_collision_model[] = { {4u, 0u, 1u}, {2u, 4u, 2u}, {4u, 8u, 27u}, {4u, 120u, 4u}, {4u, 140u, 4u}, {4u, 160u, 3u}, {4u, 176u, 4u}, {4u, 196u, 3u}, {2u, 208u, 2u}, {4u, 212u, 6u}, {2u, 236u, 2u}, {4u, 240u, 39u}, {4u, 400u, 3u}, {4u, 416u, 3u}, {4u, 432u, 34u}, {4u, 576u, 1u}, {4u, 588u, 1u}, {4u, 600u, 11u}, {4u, 652u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_collision_node[] = { {2u, 32u, 4u}, {4u, 40u, 2u}, {2u, 48u, 2u}, {4u, 52u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_collision_surface[] = { {4u, 0u, 2u}, {2u, 10u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_collision_vertex[] = { {4u, 0u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_color_table[] = { {4u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_color_table_color[] = { {4u, 32u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_continuous_damage_effect[] = { {4u, 0u, 22u}, {2u, 88u, 2u}, {4u, 92u, 50u}, {2u, 292u, 2u}, {4u, 296u, 54u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_contrail[] = { {2u, 0u, 2u}, {4u, 4u, 5u}, {2u, 24u, 2u}, {4u, 28u, 6u}, {4u, 56u, 2u}, {2u, 64u, 2u}, {4u, 68u, 16u}, {2u, 132u, 2u}, {4u, 136u, 7u}, {2u, 164u, 4u}, {2u, 176u, 1u}, {4u, 312u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_contrail_point_state[] = { {4u, 0u, 5u}, {4u, 24u, 20u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_control[] = { {2u, 0u, 4u}, {4u, 8u, 6u}, {2u, 32u, 2u}, {4u, 36u, 1u}, {2u, 40u, 2u}, {4u, 44u, 1u}, {2u, 48u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_conversation[] = { {2u, 32u, 2u}, {4u, 36u, 2u}, {4u, 80u, 1u}, {4u, 92u, 1u}, {4u, 104u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_conversation_line[] = { {2u, 0u, 4u}, {4u, 8u, 2u}, {4u, 28u, 24u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_conversation_participant[] = { {2u, 0u, 6u}, {2u, 24u, 6u}, {4u, 68u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_cutscene_camera_point[] = { {4u, 0u, 1u}, {4u, 36u, 17u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_cutscene_flag[] = { {4u, 0u, 1u}, {4u, 36u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_cutscene_title[] = { {4u, 0u, 1u}, {4u, 36u, 1u}, {2u, 40u, 8u}, {4u, 56u, 1u}, {4u, 68u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_damage[] = { {2u, 0u, 2u}, {4u, 4u, 54u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_damage_effect[] = { {4u, 0u, 9u}, {2u, 36u, 2u}, {4u, 40u, 4u}, {2u, 56u, 2u}, {4u, 60u, 10u}, {2u, 100u, 2u}, {4u, 104u, 4u}, {2u, 120u, 2u}, {4u, 124u, 8u}, {2u, 156u, 2u}, {4u, 160u, 12u}, {2u, 208u, 2u}, {4u, 212u, 5u}, {2u, 232u, 2u}, {4u, 236u, 11u}, {4u, 284u, 42u}, {2u, 452u, 2u}, {4u, 456u, 54u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_damage_permutation[] = { {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_damage_region[] = { {4u, 32u, 7u}, {4u, 64u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_damage_resistance[] = { {4u, 0u, 1u}, {2u, 4u, 2u}, {4u, 8u, 27u}, {4u, 120u, 4u}, {4u, 140u, 4u}, {4u, 160u, 3u}, {4u, 176u, 4u}, {4u, 196u, 3u}, {2u, 208u, 2u}, {4u, 212u, 6u}, {2u, 236u, 2u}, {4u, 240u, 39u}, {4u, 400u, 3u}, {4u, 416u, 3u}, {4u, 432u, 34u}, {4u, 576u, 1u}, {4u, 588u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_damage_resistance_material[] = { {4u, 32u, 1u}, {2u, 36u, 2u}, {4u, 40u, 8u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_decal[] = { {2u, 0u, 4u}, {4u, 8u, 1u}, {4u, 16u, 18u}, {2u, 88u, 2u}, {4u, 92u, 14u}, {2u, 148u, 2u}, {4u, 152u, 7u}, {2u, 180u, 8u}, {4u, 196u, 6u}, {4u, 224u, 8u}, {2u, 256u, 2u}, {4u, 260u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_decal_palette[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_detail_object[] = { {2u, 4u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_detail_object_cell[] = { {2u, 0u, 4u}, {4u, 8u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_detail_object_collection[] = { {2u, 0u, 2u}, {4u, 4u, 13u}, {4u, 60u, 3u}, {4u, 80u, 12u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_detail_object_collection_palette[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_detail_object_type[] = { {4u, 36u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_device[] = { {4u, 0u, 7u}, {2u, 28u, 4u}, {4u, 36u, 1u}, {4u, 44u, 3u}, {4u, 60u, 3u}, {4u, 76u, 3u}, {4u, 92u, 3u}, {4u, 108u, 3u}, {4u, 124u, 6u}, {4u, 152u, 31u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_device_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {4u, 380u, 7u}, {2u, 408u, 4u}, {4u, 416u, 1u}, {4u, 424u, 3u}, {4u, 440u, 3u}, {4u, 456u, 3u}, {4u, 472u, 3u}, {4u, 488u, 3u}, {4u, 504u, 6u}, {4u, 532u, 31u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_device_group[] = { {4u, 32u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_dialogue_definition[] = { {2u, 0u, 2u}, {4u, 4u, 1027u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_effect[] = { {4u, 0u, 1u}, {2u, 4u, 2u}, {4u, 8u, 9u}, {4u, 52u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_effect_event[] = { {4u, 0u, 12u}, {4u, 56u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_effect_location[] = { {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_effect_part[] = { {2u, 0u, 4u}, {4u, 8u, 5u}, {4u, 32u, 18u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_effect_particles[] = { {2u, 0u, 6u}, {4u, 12u, 19u}, {4u, 92u, 3u}, {2u, 104u, 4u}, {4u, 112u, 30u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_encounter[] = { {4u, 32u, 1u}, {2u, 36u, 4u}, {4u, 44u, 20u}, {2u, 124u, 2u}, {4u, 128u, 1u}, {4u, 140u, 1u}, {4u, 152u, 1u}, {4u, 164u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_encounter_player_starting_location[] = { {4u, 0u, 4u}, {2u, 16u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_equipment[] = { {2u, 0u, 4u}, {4u, 8u, 6u}, {2u, 32u, 2u}, {4u, 36u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_equipment_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {4u, 380u, 1u}, {2u, 384u, 2u}, {4u, 388u, 1u}, {2u, 392u, 2u}, {4u, 396u, 4u}, {2u, 412u, 4u}, {4u, 420u, 42u}, {4u, 592u, 3u}, {4u, 608u, 35u}, {4u, 752u, 3u}, {4u, 768u, 2u}, {2u, 776u, 2u}, {4u, 780u, 2u}, {4u, 792u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_firing_position[] = { {4u, 0u, 3u}, {2u, 12u, 2u}, {4u, 20u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_flag[] = { {4u, 0u, 1u}, {2u, 4u, 6u}, {4u, 16u, 3u}, {4u, 32u, 3u}, {4u, 48u, 6u}, {4u, 76u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_flag_attachment_point[] = { {2u, 0u, 2u}, {4u, 4u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_fog[] = { {2u, 0u, 2u}, {4u, 4u, 1u}, {4u, 88u, 1u}, {4u, 96u, 1u}, {4u, 104u, 1u}, {4u, 116u, 4u}, {2u, 132u, 2u}, {4u, 136u, 5u}, {4u, 164u, 3u}, {4u, 184u, 2u}, {4u, 196u, 10u}, {4u, 244u, 1u}, {4u, 252u, 3u}, {4u, 268u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_font[] = { {4u, 0u, 1u}, {2u, 4u, 4u}, {4u, 12u, 10u}, {4u, 60u, 17u}, {4u, 136u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_font_character[] = { {2u, 0u, 8u}, {4u, 16u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_font_character_index[] = { {2u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_font_character_table[] = { {4u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_game_globals[] = { {4u, 0u, 63u}, {4u, 260u, 1u}, {4u, 272u, 1u}, {4u, 284u, 1u}, {4u, 296u, 1u}, {4u, 308u, 1u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {4u, 380u, 1u}, {4u, 392u, 1u}, {4u, 404u, 1u}, {4u, 416u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_game_globals_difficulty_information[] = { {4u, 0u, 161u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_game_globals_falling_damage[] = { {4u, 0u, 5u}, {4u, 24u, 6u}, {4u, 52u, 3u}, {4u, 68u, 3u}, {4u, 84u, 3u}, {4u, 100u, 3u}, {4u, 116u, 9u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_game_globals_first_person_interface[] = { {4u, 0u, 1u}, {4u, 8u, 3u}, {4u, 24u, 3u}, {4u, 40u, 2u}, {2u, 48u, 2u}, {4u, 52u, 1u}, {4u, 60u, 2u}, {2u, 68u, 2u}, {4u, 72u, 1u}, {4u, 80u, 3u}, {4u, 96u, 24u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_game_globals_grenade[] = { {2u, 0u, 2u}, {4u, 4u, 1u}, {4u, 12u, 3u}, {4u, 28u, 3u}, {4u, 44u, 3u}, {4u, 60u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_game_globals_interface_tag_references[] = { {4u, 0u, 76u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_game_globals_multiplayer_information[] = { {4u, 0u, 1u}, {4u, 8u, 3u}, {4u, 24u, 3u}, {4u, 44u, 1u}, {4u, 52u, 3u}, {4u, 68u, 3u}, {4u, 84u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_game_globals_player_control[] = { {4u, 0u, 27u}, {2u, 108u, 2u}, {4u, 112u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_game_globals_player_information[] = { {4u, 0u, 1u}, {4u, 8u, 45u}, {4u, 192u, 13u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_game_globals_rasterizer_data[] = { {4u, 0u, 1u}, {4u, 8u, 3u}, {4u, 24u, 3u}, {4u, 40u, 3u}, {4u, 56u, 3u}, {4u, 72u, 3u}, {4u, 88u, 3u}, {4u, 104u, 46u}, {4u, 292u, 3u}, {4u, 308u, 15u}, {2u, 368u, 2u}, {4u, 372u, 11u}, {4u, 420u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_game_globals_vehicle[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_garbage_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {4u, 380u, 1u}, {2u, 384u, 2u}, {4u, 388u, 1u}, {2u, 392u, 2u}, {4u, 396u, 4u}, {2u, 412u, 4u}, {4u, 420u, 42u}, {4u, 592u, 3u}, {4u, 608u, 35u}, {4u, 752u, 3u}, {4u, 768u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_gbxmodel[] = { {4u, 0u, 7u}, {2u, 28u, 6u}, {4u, 40u, 34u}, {4u, 184u, 1u}, {4u, 196u, 1u}, {4u, 208u, 1u}, {4u, 220u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_gbxmodel_geometry[] = { {4u, 36u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_gbxmodel_geometry_part[] = { {4u, 0u, 1u}, {2u, 4u, 1u}, {2u, 8u, 2u}, {4u, 12u, 6u}, {4u, 44u, 1u}, {4u, 56u, 1u}, {2u, 68u, 2u}, {4u, 72u, 3u}, {2u, 84u, 2u}, {4u, 88u, 4u}, {2u, 130u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_glow[] = { {2u, 32u, 4u}, {4u, 40u, 8u}, {2u, 72u, 2u}, {4u, 76u, 1u}, {2u, 80u, 2u}, {4u, 84u, 3u}, {2u, 96u, 2u}, {4u, 100u, 3u}, {2u, 112u, 2u}, {4u, 116u, 3u}, {2u, 128u, 2u}, {4u, 132u, 6u}, {2u, 156u, 2u}, {4u, 160u, 4u}, {2u, 176u, 2u}, {4u, 180u, 37u}, {4u, 332u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_grenade_count_panel[] = { {2u, 0u, 2u}, {4u, 4u, 2u}, {2u, 12u, 2u}, {4u, 16u, 6u}, {4u, 44u, 6u}, {2u, 68u, 2u}, {4u, 72u, 3u}, {2u, 84u, 2u}, {4u, 88u, 1u}, {4u, 100u, 1u}, {2u, 104u, 2u}, {4u, 108u, 2u}, {2u, 116u, 2u}, {4u, 120u, 9u}, {2u, 156u, 2u}, {4u, 160u, 3u}, {4u, 176u, 3u}, {2u, 188u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_grenade_hud_interface[] = { {2u, 0u, 2u}, {4u, 4u, 8u}, {2u, 36u, 2u}, {4u, 40u, 2u}, {2u, 48u, 2u}, {4u, 52u, 6u}, {4u, 80u, 6u}, {2u, 104u, 2u}, {4u, 108u, 3u}, {2u, 120u, 2u}, {4u, 124u, 1u}, {4u, 136u, 1u}, {2u, 140u, 2u}, {4u, 144u, 2u}, {2u, 152u, 2u}, {4u, 156u, 6u}, {4u, 184u, 6u}, {2u, 208u, 2u}, {4u, 212u, 3u}, {2u, 224u, 2u}, {4u, 228u, 1u}, {4u, 240u, 1u}, {2u, 244u, 2u}, {4u, 248u, 2u}, {2u, 256u, 2u}, {4u, 260u, 9u}, {2u, 296u, 2u}, {4u, 300u, 3u}, {4u, 316u, 3u}, {2u, 328u, 2u}, {4u, 332u, 1u}, {4u, 340u, 3u}, {4u, 360u, 1u}, {4u, 372u, 18u}, {4u, 448u, 14u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_hs_global[] = { {2u, 32u, 2u}, {4u, 36u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_hs_reference[] = { {4u, 24u, 1u}, {4u, 32u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_hs_script[] = { {2u, 32u, 2u}, {4u, 36u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_hs_source_file[] = { {4u, 32u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_hud_absolute_placement[] = { {2u, 0u, 2u}, {4u, 4u, 8u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_hud_globals[] = { {2u, 0u, 2u}, {4u, 4u, 8u}, {2u, 36u, 2u}, {4u, 40u, 2u}, {2u, 48u, 2u}, {4u, 52u, 6u}, {4u, 80u, 3u}, {4u, 96u, 14u}, {4u, 156u, 3u}, {4u, 172u, 3u}, {4u, 188u, 3u}, {4u, 208u, 4u}, {2u, 224u, 2u}, {4u, 228u, 4u}, {4u, 248u, 6u}, {2u, 272u, 2u}, {4u, 276u, 16u}, {4u, 344u, 3u}, {4u, 364u, 86u}, {4u, 712u, 5u}, {2u, 732u, 4u}, {4u, 740u, 11u}, {2u, 784u, 4u}, {4u, 792u, 9u}, {4u, 832u, 2u}, {2u, 840u, 2u}, {4u, 844u, 9u}, {2u, 880u, 2u}, {4u, 884u, 7u}, {2u, 912u, 2u}, {4u, 916u, 14u}, {4u, 976u, 2u}, {2u, 984u, 4u}, {4u, 992u, 1u}, {4u, 1000u, 26u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_hud_message_text[] = { {4u, 0u, 3u}, {4u, 20u, 1u}, {4u, 32u, 1u}, {4u, 44u, 21u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_hud_number[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {2u, 22u, 1u}, {4u, 24u, 19u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_hud_screen_effect[] = { {4u, 0u, 1u}, {2u, 4u, 2u}, {4u, 8u, 5u}, {4u, 32u, 3u}, {4u, 48u, 4u}, {2u, 64u, 2u}, {4u, 68u, 10u}, {2u, 108u, 2u}, {4u, 112u, 7u}, {2u, 140u, 2u}, {4u, 144u, 10u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_hud_sound[] = { {4u, 0u, 1u}, {4u, 8u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_hud_state_message[] = { {2u, 32u, 2u}, {4u, 40u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_hud_state_message_element[] = { {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_hud_waypoint_arrow[] = { {4u, 32u, 5u}, {2u, 52u, 4u}, {4u, 60u, 11u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_icon_hud_element[] = { {2u, 0u, 4u}, {4u, 8u, 1u}, {2u, 14u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_item[] = { {4u, 0u, 1u}, {2u, 4u, 2u}, {4u, 8u, 1u}, {2u, 12u, 2u}, {4u, 16u, 4u}, {2u, 32u, 4u}, {4u, 40u, 42u}, {4u, 212u, 3u}, {4u, 228u, 35u}, {4u, 372u, 3u}, {4u, 388u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_item_collection_definition[] = { {4u, 0u, 1u}, {2u, 12u, 2u}, {4u, 16u, 19u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_item_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {4u, 380u, 1u}, {2u, 384u, 2u}, {4u, 388u, 1u}, {2u, 392u, 2u}, {4u, 396u, 4u}, {2u, 412u, 4u}, {4u, 420u, 42u}, {4u, 592u, 3u}, {4u, 608u, 35u}, {4u, 752u, 3u}, {4u, 768u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_item_permutation[] = { {4u, 0u, 10u}, {4u, 44u, 10u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_leaf_map[] = { {4u, 0u, 2u}, {4u, 16u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_leaf_portal[] = { {4u, 0u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_lens_flare[] = { {4u, 0u, 5u}, {2u, 20u, 2u}, {4u, 24u, 3u}, {4u, 40u, 2u}, {2u, 48u, 2u}, {2u, 128u, 2u}, {4u, 132u, 1u}, {4u, 160u, 2u}, {4u, 196u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_lens_flare_reflection[] = { {2u, 0u, 4u}, {4u, 28u, 2u}, {4u, 40u, 2u}, {2u, 48u, 2u}, {4u, 52u, 2u}, {2u, 60u, 2u}, {4u, 64u, 12u}, {2u, 112u, 2u}, {4u, 116u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_light[] = { {4u, 0u, 11u}, {4u, 52u, 9u}, {4u, 100u, 1u}, {4u, 108u, 2u}, {2u, 116u, 2u}, {4u, 120u, 2u}, {4u, 132u, 2u}, {2u, 140u, 2u}, {4u, 144u, 1u}, {2u, 148u, 2u}, {4u, 152u, 1u}, {2u, 156u, 2u}, {4u, 160u, 1u}, {4u, 172u, 1u}, {4u, 180u, 2u}, {4u, 244u, 1u}, {2u, 248u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_light_fixture[] = { {2u, 0u, 4u}, {4u, 8u, 6u}, {2u, 32u, 2u}, {4u, 36u, 1u}, {2u, 40u, 2u}, {4u, 44u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_light_fixture_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {4u, 380u, 7u}, {2u, 408u, 4u}, {4u, 416u, 1u}, {4u, 424u, 3u}, {4u, 440u, 3u}, {4u, 456u, 3u}, {4u, 472u, 3u}, {4u, 488u, 3u}, {4u, 504u, 6u}, {4u, 532u, 31u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_light_volume[] = { {2u, 32u, 2u}, {4u, 36u, 8u}, {2u, 68u, 2u}, {4u, 72u, 6u}, {4u, 100u, 2u}, {2u, 108u, 2u}, {4u, 112u, 18u}, {2u, 184u, 2u}, {4u, 188u, 26u}, {4u, 300u, 8u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_light_volume_frame[] = { {4u, 0u, 44u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_lightning[] = { {2u, 0u, 2u}, {4u, 20u, 2u}, {2u, 44u, 4u}, {4u, 52u, 1u}, {4u, 60u, 2u}, {4u, 152u, 1u}, {4u, 164u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_lightning_marker[] = { {2u, 32u, 4u}, {4u, 116u, 9u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_lightning_shader[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {2u, 32u, 8u}, {4u, 76u, 1u}, {4u, 84u, 2u}, {2u, 92u, 4u}, {4u, 100u, 3u}, {2u, 112u, 2u}, {4u, 116u, 3u}, {2u, 128u, 2u}, {4u, 132u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_looping_sound[] = { {4u, 0u, 12u}, {4u, 52u, 3u}, {4u, 72u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_looping_sound_detail[] = { {4u, 0u, 1u}, {4u, 8u, 24u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_looping_sound_track[] = { {4u, 0u, 13u}, {4u, 56u, 3u}, {4u, 72u, 3u}, {4u, 88u, 11u}, {4u, 136u, 3u}, {4u, 152u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_machine[] = { {2u, 0u, 4u}, {4u, 8u, 6u}, {2u, 32u, 2u}, {4u, 36u, 1u}, {2u, 40u, 2u}, {4u, 44u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_machine_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {4u, 380u, 7u}, {2u, 408u, 4u}, {4u, 416u, 1u}, {4u, 424u, 3u}, {4u, 440u, 3u}, {4u, 456u, 3u}, {4u, 472u, 3u}, {4u, 488u, 3u}, {4u, 504u, 6u}, {4u, 532u, 31u}, {2u, 656u, 2u}, {4u, 660u, 21u}, {2u, 744u, 2u}, {4u, 748u, 14u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_map_leaf[] = { {4u, 0u, 1u}, {4u, 12u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_map_leaf_face[] = { {4u, 0u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_mass_point[] = { {2u, 32u, 2u}, {4u, 36u, 14u}, {2u, 92u, 2u}, {4u, 96u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_material[] = { {4u, 0u, 186u}, {4u, 748u, 3u}, {4u, 764u, 9u}, {4u, 808u, 16u}, {4u, 876u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_material_effect[] = { {4u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_material_effect_material[] = { {4u, 0u, 1u}, {4u, 8u, 3u}, {4u, 24u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_material_effects[] = { {4u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_meter_hud_element[] = { {2u, 0u, 2u}, {4u, 4u, 2u}, {2u, 12u, 2u}, {4u, 16u, 6u}, {4u, 44u, 6u}, {2u, 70u, 1u}, {2u, 74u, 1u}, {4u, 76u, 4u}, {4u, 100u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_metered_panel[] = { {2u, 0u, 2u}, {4u, 4u, 2u}, {2u, 12u, 2u}, {4u, 16u, 6u}, {4u, 44u, 6u}, {2u, 68u, 2u}, {4u, 72u, 3u}, {2u, 84u, 2u}, {4u, 88u, 1u}, {4u, 100u, 1u}, {2u, 104u, 2u}, {4u, 108u, 2u}, {2u, 116u, 2u}, {4u, 120u, 6u}, {4u, 148u, 6u}, {2u, 174u, 1u}, {2u, 178u, 1u}, {4u, 180u, 4u}, {4u, 204u, 9u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_model[] = { {4u, 0u, 7u}, {2u, 28u, 6u}, {4u, 40u, 34u}, {4u, 184u, 1u}, {4u, 196u, 1u}, {4u, 208u, 1u}, {4u, 220u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_model_geometry[] = { {4u, 36u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_model_geometry_part[] = { {4u, 0u, 1u}, {2u, 4u, 1u}, {2u, 8u, 2u}, {4u, 12u, 6u}, {4u, 44u, 1u}, {4u, 56u, 1u}, {2u, 68u, 2u}, {4u, 72u, 3u}, {2u, 84u, 2u}, {4u, 88u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_model_marker[] = { {4u, 32u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_model_marker_instance[] = { {4u, 4u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_model_node[] = { {2u, 32u, 4u}, {4u, 40u, 29u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_model_region[] = { {4u, 32u, 9u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_model_region_permutation[] = { {4u, 32u, 1u}, {2u, 36u, 2u}, {4u, 40u, 6u}, {2u, 64u, 6u}, {4u, 76u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_model_region_permutation_marker[] = { {2u, 32u, 2u}, {4u, 36u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_model_shader_reference[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {2u, 16u, 2u}, {4u, 20u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_model_triangle[] = { {2u, 0u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_model_vertex_compressed[] = { {4u, 0u, 3u}, {2u, 12u, 8u}, {2u, 28u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_model_vertex_uncompressed[] = { {4u, 0u, 14u}, {2u, 56u, 2u}, {4u, 60u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_motion_sensor_panel[] = { {2u, 0u, 2u}, {4u, 4u, 2u}, {2u, 12u, 2u}, {4u, 16u, 6u}, {4u, 44u, 6u}, {2u, 68u, 2u}, {4u, 72u, 3u}, {2u, 84u, 2u}, {4u, 88u, 1u}, {4u, 100u, 1u}, {2u, 104u, 2u}, {4u, 108u, 2u}, {2u, 116u, 2u}, {4u, 120u, 6u}, {4u, 148u, 6u}, {2u, 172u, 2u}, {4u, 176u, 3u}, {2u, 188u, 2u}, {4u, 192u, 1u}, {4u, 204u, 9u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_move_position[] = { {4u, 0u, 7u}, {2u, 28u, 1u}, {4u, 32u, 2u}, {2u, 40u, 2u}, {4u, 44u, 9u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_multiplayer_scenario_description[] = { {4u, 0u, 1u}, {4u, 8u, 3u}, {4u, 24u, 2u}, {4u, 64u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_multiplayer_scenario_descriptions[] = { {4u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_multitexture_overlay[] = { {2u, 0u, 4u}, {4u, 8u, 8u}, {2u, 40u, 6u}, {4u, 100u, 12u}, {2u, 148u, 4u}, {4u, 156u, 47u}, {4u, 352u, 32u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_multitexture_overlay_effector[] = { {4u, 0u, 16u}, {2u, 64u, 4u}, {4u, 72u, 26u}, {2u, 176u, 2u}, {4u, 180u, 10u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_netgame_equipment[] = { {4u, 0u, 1u}, {2u, 4u, 6u}, {4u, 16u, 17u}, {4u, 88u, 14u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_netgame_flag[] = { {4u, 0u, 4u}, {2u, 16u, 2u}, {4u, 20u, 32u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_object[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_object_attachment[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {2u, 48u, 4u}, {4u, 56u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_object_change_color[] = { {2u, 0u, 2u}, {4u, 4u, 8u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_object_change_color_permutation[] = { {4u, 0u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_object_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_object_function[] = { {4u, 0u, 2u}, {2u, 8u, 4u}, {4u, 16u, 3u}, {2u, 28u, 6u}, {4u, 40u, 3u}, {2u, 52u, 2u}, {4u, 56u, 68u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_object_name[] = { {2u, 32u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_object_widget[] = { {4u, 0u, 1u}, {4u, 8u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_optional_meter_hud_element[] = { {2u, 0u, 2u}, {4u, 4u, 2u}, {2u, 12u, 2u}, {4u, 16u, 6u}, {4u, 44u, 6u}, {2u, 70u, 1u}, {2u, 74u, 1u}, {4u, 76u, 4u}, {4u, 100u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_optional_static_hud_element[] = { {2u, 0u, 2u}, {4u, 4u, 2u}, {2u, 12u, 2u}, {4u, 16u, 6u}, {4u, 44u, 6u}, {2u, 68u, 2u}, {4u, 72u, 3u}, {2u, 84u, 2u}, {4u, 88u, 1u}, {4u, 100u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_particle[] = { {4u, 0u, 2u}, {4u, 12u, 3u}, {4u, 28u, 3u}, {4u, 44u, 8u}, {4u, 80u, 3u}, {4u, 96u, 14u}, {2u, 152u, 4u}, {4u, 160u, 3u}, {2u, 172u, 4u}, {4u, 180u, 7u}, {2u, 208u, 8u}, {4u, 252u, 1u}, {4u, 260u, 2u}, {2u, 268u, 4u}, {4u, 276u, 3u}, {2u, 288u, 2u}, {4u, 292u, 3u}, {2u, 304u, 2u}, {4u, 308u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_particle_system[] = { {4u, 56u, 1u}, {4u, 64u, 2u}, {2u, 72u, 2u}, {4u, 76u, 2u}, {4u, 92u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_particle_system_particle_state[] = { {4u, 32u, 5u}, {4u, 56u, 2u}, {2u, 64u, 2u}, {4u, 68u, 17u}, {4u, 140u, 2u}, {2u, 184u, 2u}, {4u, 188u, 7u}, {2u, 216u, 8u}, {4u, 260u, 1u}, {4u, 268u, 2u}, {2u, 276u, 4u}, {4u, 284u, 3u}, {2u, 296u, 2u}, {4u, 300u, 3u}, {2u, 312u, 2u}, {4u, 316u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_particle_system_physics_constant[] = { {4u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_particle_system_type[] = { {4u, 32u, 1u}, {2u, 36u, 4u}, {4u, 44u, 1u}, {2u, 84u, 2u}, {4u, 88u, 2u}, {4u, 104u, 1u}, {4u, 116u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_particle_system_type_state[] = { {4u, 32u, 36u}, {2u, 176u, 2u}, {4u, 180u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_pathfinding_sphere[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_physics[] = { {4u, 0u, 24u}, {4u, 104u, 1u}, {4u, 116u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_placeholder_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_platoon[] = { {4u, 32u, 4u}, {2u, 48u, 2u}, {4u, 52u, 2u}, {2u, 60u, 2u}, {4u, 64u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_platoon_rule[] = { {2u, 0u, 2u}, {4u, 4u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_player_starting_location[] = { {4u, 0u, 4u}, {2u, 16u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_point_physics[] = { {4u, 0u, 16u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_powered_mass_point[] = { {4u, 32u, 24u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_predicted_resource[] = { {2u, 0u, 2u}, {4u, 4u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_projectile[] = { {4u, 0u, 1u}, {2u, 4u, 6u}, {4u, 16u, 1u}, {4u, 24u, 7u}, {4u, 56u, 15u}, {2u, 116u, 2u}, {4u, 120u, 1u}, {4u, 128u, 3u}, {4u, 144u, 3u}, {4u, 160u, 3u}, {4u, 176u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_projectile_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {4u, 380u, 1u}, {2u, 384u, 6u}, {4u, 396u, 1u}, {4u, 404u, 7u}, {4u, 436u, 15u}, {2u, 496u, 2u}, {4u, 500u, 1u}, {4u, 508u, 3u}, {4u, 524u, 3u}, {4u, 540u, 3u}, {4u, 556u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_projectile_material_response[] = { {2u, 0u, 2u}, {4u, 4u, 1u}, {4u, 12u, 2u}, {2u, 36u, 2u}, {4u, 40u, 6u}, {4u, 68u, 2u}, {2u, 92u, 2u}, {4u, 96u, 3u}, {4u, 112u, 2u}, {4u, 144u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_recorded_animation[] = { {2u, 36u, 2u}, {4u, 40u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_render_lighting[] = { {4u, 0u, 3u}, {2u, 12u, 2u}, {4u, 16u, 12u}, {2u, 64u, 2u}, {4u, 68u, 12u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_scenario[] = { {4u, 0u, 1u}, {4u, 8u, 3u}, {4u, 24u, 3u}, {4u, 40u, 3u}, {2u, 60u, 2u}, {4u, 64u, 1u}, {4u, 76u, 41u}, {4u, 248u, 1u}, {4u, 260u, 3u}, {4u, 280u, 1u}, {4u, 292u, 57u}, {4u, 528u, 1u}, {4u, 540u, 1u}, {4u, 552u, 1u}, {4u, 564u, 1u}, {4u, 576u, 1u}, {4u, 588u, 1u}, {4u, 600u, 1u}, {4u, 612u, 1u}, {4u, 624u, 1u}, {4u, 636u, 1u}, {4u, 648u, 1u}, {4u, 660u, 1u}, {4u, 672u, 1u}, {4u, 684u, 1u}, {4u, 696u, 1u}, {4u, 708u, 1u}, {4u, 720u, 1u}, {4u, 732u, 1u}, {4u, 744u, 1u}, {4u, 756u, 2u}, {4u, 768u, 2u}, {4u, 780u, 2u}, {4u, 792u, 2u}, {4u, 804u, 2u}, {4u, 816u, 2u}, {4u, 828u, 2u}, {4u, 840u, 1u}, {4u, 852u, 1u}, {4u, 864u, 1u}, {4u, 876u, 1u}, {4u, 888u, 1u}, {4u, 900u, 1u}, {4u, 912u, 1u}, {4u, 924u, 1u}, {4u, 936u, 1u}, {4u, 948u, 1u}, {4u, 960u, 1u}, {4u, 972u, 22u}, {4u, 1068u, 1u}, {4u, 1080u, 1u}, {4u, 1092u, 1u}, {4u, 1104u, 1u}, {4u, 1116u, 1u}, {4u, 1128u, 1u}, {4u, 1140u, 3u}, {4u, 1160u, 3u}, {4u, 1180u, 1u}, {4u, 1192u, 1u}, {4u, 1204u, 1u}, {4u, 1216u, 1u}, {4u, 1228u, 7u}, {4u, 1264u, 1u}, {4u, 1276u, 1u}, {4u, 1288u, 28u}, {4u, 1404u, 3u}, {4u, 1420u, 3u}, {4u, 1436u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_scenery[] = { {2u, 0u, 4u}, {4u, 8u, 6u}, {2u, 32u, 2u}, {4u, 36u, 5u}, {4u, 64u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_scenery_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {2u, 32u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_definition[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {2u, 32u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_effect[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {2u, 32u, 8u}, {4u, 76u, 1u}, {4u, 84u, 2u}, {2u, 92u, 4u}, {4u, 100u, 3u}, {2u, 112u, 2u}, {4u, 116u, 3u}, {2u, 128u, 2u}, {4u, 132u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_environment[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {2u, 32u, 6u}, {4u, 44u, 2u}, {4u, 56u, 2u}, {2u, 108u, 2u}, {4u, 136u, 1u}, {4u, 144u, 2u}, {2u, 176u, 2u}, {4u, 180u, 2u}, {4u, 192u, 4u}, {4u, 212u, 2u}, {2u, 244u, 2u}, {4u, 248u, 2u}, {4u, 260u, 5u}, {4u, 292u, 2u}, {4u, 304u, 4u}, {2u, 336u, 2u}, {4u, 340u, 2u}, {2u, 348u, 2u}, {4u, 352u, 2u}, {2u, 384u, 2u}, {4u, 412u, 6u}, {2u, 436u, 2u}, {4u, 440u, 2u}, {4u, 472u, 6u}, {2u, 496u, 2u}, {4u, 500u, 2u}, {4u, 532u, 6u}, {2u, 556u, 2u}, {4u, 560u, 2u}, {4u, 592u, 2u}, {4u, 604u, 2u}, {2u, 636u, 2u}, {2u, 720u, 2u}, {4u, 804u, 1u}, {4u, 812u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_layer[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_model[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {2u, 32u, 6u}, {4u, 56u, 1u}, {2u, 76u, 1u}, {2u, 108u, 4u}, {4u, 116u, 7u}, {4u, 156u, 3u}, {4u, 172u, 2u}, {4u, 188u, 1u}, {4u, 196u, 2u}, {2u, 212u, 2u}, {4u, 216u, 2u}, {4u, 228u, 3u}, {2u, 252u, 2u}, {4u, 256u, 3u}, {2u, 268u, 2u}, {4u, 272u, 3u}, {2u, 284u, 2u}, {4u, 288u, 5u}, {4u, 316u, 11u}, {4u, 364u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_texture_animation[] = { {2u, 0u, 2u}, {4u, 4u, 3u}, {2u, 16u, 2u}, {4u, 20u, 3u}, {2u, 32u, 2u}, {4u, 36u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_transparent[] = { {2u, 2u, 5u}, {4u, 12u, 2u}, {4u, 24u, 3u}, {4u, 44u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_transparent_chicago[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {2u, 32u, 4u}, {2u, 42u, 5u}, {4u, 52u, 2u}, {4u, 64u, 3u}, {4u, 84u, 1u}, {4u, 96u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_transparent_chicago_extended[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {2u, 32u, 4u}, {2u, 42u, 5u}, {4u, 52u, 2u}, {4u, 64u, 3u}, {4u, 84u, 1u}, {4u, 96u, 1u}, {4u, 108u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_transparent_chicago_map[] = { {2u, 0u, 1u}, {2u, 44u, 2u}, {4u, 84u, 7u}, {4u, 116u, 2u}, {2u, 164u, 2u}, {4u, 168u, 3u}, {2u, 180u, 2u}, {4u, 184u, 3u}, {2u, 196u, 2u}, {4u, 200u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_transparent_generic[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {2u, 32u, 4u}, {2u, 42u, 5u}, {4u, 52u, 2u}, {4u, 64u, 3u}, {4u, 84u, 1u}, {4u, 96u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_transparent_generic_map[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {4u, 36u, 2u}, {2u, 44u, 2u}, {4u, 48u, 3u}, {2u, 60u, 2u}, {4u, 64u, 3u}, {2u, 76u, 2u}, {4u, 80u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_transparent_generic_stage[] = { {2u, 0u, 4u}, {4u, 8u, 13u}, {2u, 60u, 26u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_transparent_glass[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {2u, 32u, 6u}, {4u, 84u, 5u}, {4u, 108u, 2u}, {2u, 136u, 2u}, {4u, 140u, 9u}, {4u, 180u, 4u}, {4u, 200u, 2u}, {2u, 336u, 2u}, {4u, 340u, 2u}, {4u, 352u, 4u}, {4u, 372u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_transparent_meter[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {2u, 32u, 6u}, {4u, 76u, 1u}, {4u, 84u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_transparent_plasma[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {2u, 32u, 4u}, {2u, 44u, 2u}, {4u, 48u, 1u}, {2u, 52u, 2u}, {4u, 56u, 2u}, {4u, 96u, 8u}, {2u, 128u, 1u}, {4u, 192u, 6u}, {4u, 220u, 2u}, {4u, 264u, 6u}, {4u, 292u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_shader_transparent_water[] = { {2u, 0u, 2u}, {4u, 4u, 7u}, {2u, 32u, 6u}, {4u, 76u, 1u}, {4u, 84u, 2u}, {4u, 108u, 8u}, {4u, 156u, 1u}, {4u, 164u, 2u}, {4u, 188u, 4u}, {4u, 208u, 2u}, {2u, 216u, 2u}, {4u, 220u, 2u}, {4u, 292u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_sky[] = { {4u, 0u, 1u}, {4u, 8u, 3u}, {4u, 24u, 2u}, {4u, 152u, 1u}, {4u, 160u, 4u}, {4u, 184u, 1u}, {4u, 196u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_sky_animation[] = { {2u, 0u, 2u}, {4u, 4u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_sky_light[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_sky_reference[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_sky_shader_function[] = { {4u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_sound[] = { {4u, 0u, 1u}, {2u, 4u, 2u}, {4u, 8u, 10u}, {4u, 60u, 3u}, {4u, 84u, 3u}, {2u, 108u, 2u}, {4u, 112u, 1u}, {4u, 120u, 2u}, {2u, 128u, 2u}, {4u, 132u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_sound_environment[] = { {4u, 0u, 1u}, {2u, 4u, 2u}, {4u, 8u, 12u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_sound_permutation[] = { {4u, 32u, 2u}, {2u, 40u, 2u}, {4u, 44u, 8u}, {4u, 84u, 3u}, {4u, 104u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_sound_pitch_range[] = { {4u, 32u, 3u}, {2u, 44u, 2u}, {4u, 48u, 2u}, {2u, 56u, 2u}, {4u, 60u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_sound_scenery[] = { {2u, 0u, 4u}, {4u, 8u, 6u}, {2u, 32u, 2u}, {4u, 36u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_sound_scenery_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_squad[] = { {2u, 32u, 4u}, {4u, 40u, 1u}, {2u, 44u, 2u}, {4u, 48u, 7u}, {2u, 76u, 2u}, {4u, 80u, 11u}, {2u, 124u, 8u}, {4u, 140u, 15u}, {4u, 208u, 1u}, {4u, 220u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_starting_equipment[] = { {4u, 0u, 1u}, {2u, 4u, 4u}, {4u, 12u, 48u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_starting_profile[] = { {4u, 32u, 3u}, {4u, 48u, 2u}, {2u, 56u, 2u}, {4u, 60u, 1u}, {4u, 68u, 2u}, {2u, 76u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_static_hud_element[] = { {2u, 0u, 2u}, {4u, 4u, 2u}, {2u, 12u, 2u}, {4u, 16u, 6u}, {4u, 44u, 6u}, {2u, 68u, 2u}, {4u, 72u, 3u}, {2u, 84u, 2u}, {4u, 88u, 1u}, {4u, 100u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_string_list[] = { {4u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_string_list_entry[] = { {4u, 0u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_background_sound_palette_entry[] = { {4u, 32u, 1u}, {4u, 40u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_breakable_surface[] = { {4u, 0u, 12u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_bsp[] = { {4u, 0u, 1u}, {4u, 8u, 12u}, {2u, 56u, 2u}, {4u, 60u, 12u}, {2u, 108u, 2u}, {4u, 112u, 14u}, {4u, 176u, 1u}, {4u, 188u, 1u}, {4u, 200u, 7u}, {4u, 236u, 1u}, {4u, 248u, 1u}, {4u, 260u, 1u}, {4u, 272u, 4u}, {4u, 296u, 1u}, {4u, 308u, 1u}, {4u, 320u, 3u}, {4u, 340u, 1u}, {4u, 352u, 4u}, {4u, 376u, 1u}, {4u, 388u, 1u}, {4u, 400u, 1u}, {4u, 412u, 7u}, {4u, 448u, 1u}, {4u, 460u, 7u}, {4u, 496u, 1u}, {4u, 508u, 1u}, {4u, 520u, 1u}, {4u, 532u, 3u}, {4u, 552u, 7u}, {4u, 588u, 1u}, {4u, 600u, 1u}, {4u, 612u, 4u}, {4u, 636u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_bsp_reference[] = { {4u, 0u, 3u}, {4u, 16u, 1u}, {4u, 24u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_cluster[] = { {2u, 0u, 8u}, {4u, 16u, 7u}, {4u, 52u, 1u}, {2u, 64u, 2u}, {4u, 68u, 1u}, {4u, 80u, 1u}, {4u, 92u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_cluster_portal[] = { {2u, 0u, 2u}, {4u, 4u, 13u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_collision_material[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {2u, 16u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_detail_object_data[] = { {4u, 0u, 1u}, {4u, 12u, 1u}, {4u, 24u, 1u}, {4u, 36u, 1u}, {4u, 52u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_fog_palette_entry[] = { {4u, 32u, 1u}, {4u, 40u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_fog_plane[] = { {2u, 0u, 2u}, {4u, 4u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_fog_region[] = { {2u, 36u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_leaf[] = { {2u, 6u, 3u}, {4u, 12u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_lens_flare[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_lens_flare_marker[] = { {4u, 0u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_lightmap[] = { {2u, 0u, 2u}, {4u, 4u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_material[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {2u, 16u, 2u}, {4u, 20u, 8u}, {2u, 52u, 2u}, {4u, 56u, 12u}, {2u, 104u, 2u}, {4u, 108u, 16u}, {2u, 172u, 4u}, {4u, 180u, 4u}, {2u, 196u, 2u}, {4u, 200u, 7u}, {4u, 236u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_mirror[] = { {4u, 0u, 10u}, {4u, 44u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_portal_index[] = { {2u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_runtime_decal[] = { {4u, 0u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_sound_environment_palette_entry[] = { {4u, 32u, 1u}, {4u, 40u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_subcluster[] = { {4u, 0u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_surface[] = { {2u, 0u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_surface_reference[] = { {4u, 0u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_weather_palette_entry[] = { {4u, 32u, 1u}, {4u, 40u, 2u}, {2u, 48u, 2u}, {4u, 84u, 12u}, {4u, 136u, 6u}, {2u, 160u, 2u}, {4u, 196u, 11u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_structure_weather_polyhedron[] = { {4u, 0u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_tag_reference_camera_track[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_tag_reference_item[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_tag_reference_object[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_tag_reference_sound[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_trigger_volume[] = { {2u, 0u, 2u}, {4u, 48u, 12u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ui_widget[] = { {2u, 0u, 2u}, {2u, 36u, 4u}, {4u, 44u, 4u}, {4u, 64u, 3u}, {4u, 84u, 1u}, {4u, 96u, 1u}, {4u, 236u, 1u}, {4u, 244u, 3u}, {4u, 260u, 6u}, {2u, 284u, 2u}, {2u, 302u, 3u}, {4u, 336u, 2u}, {4u, 348u, 3u}, {4u, 364u, 2u}, {2u, 372u, 8u}, {4u, 420u, 1u}, {4u, 428u, 2u}, {4u, 724u, 1u}, {4u, 992u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ui_widget_child[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {4u, 48u, 1u}, {2u, 52u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ui_widget_collection[] = { {4u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ui_widget_collection_widget[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ui_widget_conditional[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {4u, 48u, 1u}, {2u, 52u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ui_widget_event_handler[] = { {4u, 0u, 1u}, {2u, 4u, 2u}, {4u, 8u, 1u}, {4u, 16u, 3u}, {4u, 32u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ui_widget_game_data_input[] = { {2u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_ui_widget_search_and_replace[] = { {2u, 32u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_unicode_string_list[] = { {4u, 0u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_unicode_string_list_entry[] = { {4u, 0u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_unit[] = { {4u, 0u, 1u}, {2u, 4u, 2u}, {4u, 8u, 2u}, {4u, 20u, 2u}, {2u, 28u, 4u}, {4u, 36u, 2u}, {4u, 108u, 4u}, {4u, 132u, 20u}, {4u, 216u, 2u}, {2u, 224u, 2u}, {4u, 228u, 11u}, {4u, 276u, 2u}, {2u, 284u, 2u}, {4u, 288u, 4u}, {4u, 312u, 1u}, {4u, 324u, 1u}, {2u, 328u, 4u}, {4u, 336u, 1u}, {4u, 348u, 1u}, {4u, 360u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_unit_camera[] = { {4u, 64u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_unit_camera_track[] = { {4u, 0u, 1u}, {4u, 8u, 5u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_unit_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {4u, 380u, 1u}, {2u, 384u, 2u}, {4u, 388u, 2u}, {4u, 400u, 2u}, {2u, 408u, 4u}, {4u, 416u, 2u}, {4u, 488u, 4u}, {4u, 512u, 20u}, {4u, 596u, 2u}, {2u, 604u, 2u}, {4u, 608u, 11u}, {4u, 656u, 2u}, {2u, 664u, 2u}, {4u, 668u, 4u}, {4u, 692u, 1u}, {4u, 704u, 1u}, {2u, 708u, 4u}, {4u, 716u, 1u}, {4u, 728u, 1u}, {4u, 740u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_unit_dialogue_variant[] = { {2u, 0u, 2u}, {4u, 4u, 2u}, {4u, 16u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_unit_hud[] = { {4u, 0u, 1u}, {4u, 8u, 10u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_unit_hud_interface[] = { {2u, 0u, 2u}, {4u, 4u, 8u}, {2u, 36u, 2u}, {4u, 40u, 2u}, {2u, 48u, 2u}, {4u, 52u, 6u}, {4u, 80u, 6u}, {2u, 104u, 2u}, {4u, 108u, 3u}, {2u, 120u, 2u}, {4u, 124u, 1u}, {4u, 136u, 1u}, {2u, 140u, 2u}, {4u, 144u, 2u}, {2u, 152u, 2u}, {4u, 156u, 6u}, {4u, 184u, 6u}, {2u, 208u, 2u}, {4u, 212u, 3u}, {2u, 224u, 2u}, {4u, 228u, 1u}, {4u, 240u, 1u}, {2u, 244u, 2u}, {4u, 248u, 2u}, {2u, 256u, 2u}, {4u, 260u, 6u}, {4u, 288u, 6u}, {2u, 314u, 1u}, {2u, 318u, 1u}, {4u, 320u, 4u}, {4u, 344u, 9u}, {2u, 380u, 2u}, {4u, 384u, 2u}, {2u, 392u, 2u}, {4u, 396u, 6u}, {4u, 424u, 6u}, {2u, 448u, 2u}, {4u, 452u, 3u}, {2u, 464u, 2u}, {4u, 468u, 1u}, {4u, 480u, 1u}, {2u, 484u, 2u}, {4u, 488u, 2u}, {2u, 496u, 2u}, {4u, 500u, 6u}, {4u, 528u, 6u}, {2u, 554u, 1u}, {2u, 558u, 1u}, {4u, 560u, 4u}, {4u, 584u, 9u}, {2u, 620u, 2u}, {4u, 624u, 2u}, {2u, 632u, 2u}, {4u, 636u, 6u}, {4u, 664u, 6u}, {2u, 688u, 2u}, {4u, 692u, 3u}, {2u, 704u, 2u}, {4u, 708u, 1u}, {4u, 720u, 1u}, {2u, 724u, 2u}, {4u, 728u, 2u}, {2u, 736u, 2u}, {4u, 740u, 6u}, {4u, 768u, 6u}, {2u, 792u, 2u}, {4u, 796u, 3u}, {2u, 808u, 2u}, {4u, 812u, 1u}, {4u, 824u, 9u}, {2u, 860u, 2u}, {4u, 864u, 2u}, {2u, 872u, 2u}, {4u, 876u, 5u}, {2u, 896u, 2u}, {4u, 900u, 9u}, {4u, 944u, 5u}, {4u, 972u, 1u}, {4u, 984u, 101u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_unit_initial_weapon[] = { {4u, 0u, 1u}, {4u, 8u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_unit_powered_seat[] = { {4u, 0u, 17u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_unit_seat[] = { {4u, 0u, 1u}, {4u, 68u, 16u}, {4u, 196u, 4u}, {4u, 220u, 1u}, {4u, 232u, 1u}, {2u, 236u, 2u}, {4u, 240u, 3u}, {4u, 256u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_vehicle[] = { {2u, 0u, 4u}, {4u, 8u, 6u}, {2u, 32u, 2u}, {4u, 36u, 5u}, {4u, 64u, 4u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_vehicle_animation[] = { {4u, 0u, 2u}, {2u, 8u, 2u}, {4u, 12u, 2u}, {2u, 20u, 2u}, {4u, 24u, 18u}, {4u, 104u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_vehicle_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {4u, 380u, 1u}, {2u, 384u, 2u}, {4u, 388u, 2u}, {4u, 400u, 2u}, {2u, 408u, 4u}, {4u, 416u, 2u}, {4u, 488u, 4u}, {4u, 512u, 20u}, {4u, 596u, 2u}, {2u, 604u, 2u}, {4u, 608u, 11u}, {4u, 656u, 2u}, {2u, 664u, 2u}, {4u, 668u, 4u}, {4u, 692u, 1u}, {4u, 704u, 1u}, {2u, 708u, 4u}, {4u, 716u, 1u}, {4u, 728u, 1u}, {4u, 740u, 1u}, {4u, 752u, 1u}, {2u, 756u, 2u}, {4u, 760u, 9u}, {2u, 796u, 4u}, {4u, 816u, 2u}, {4u, 832u, 2u}, {4u, 868u, 1u}, {4u, 944u, 1u}, {4u, 952u, 3u}, {4u, 968u, 3u}, {4u, 984u, 3u}, {4u, 1000u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_vehicle_suspension[] = { {2u, 0u, 2u}, {4u, 4u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_vibrate_frequency[] = { {4u, 0u, 2u}, {2u, 8u, 2u}, {4u, 12u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_virtual_keyboard[] = { {4u, 0u, 1u}, {4u, 8u, 3u}, {4u, 24u, 3u}, {4u, 40u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_virtual_keyboard_key[] = { {2u, 0u, 1u}, {4u, 16u, 1u}, {4u, 24u, 3u}, {4u, 40u, 3u}, {4u, 56u, 3u}, {4u, 72u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_water_ripple[] = { {4u, 4u, 1u}, {4u, 40u, 4u}, {2u, 56u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon[] = { {2u, 0u, 4u}, {4u, 8u, 6u}, {2u, 32u, 2u}, {4u, 36u, 5u}, {4u, 64u, 2u}, {2u, 72u, 4u}, {4u, 80u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_ammunition_object[] = { {2u, 0u, 6u}, {4u, 12u, 1u}, {4u, 20u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_definition[] = { {2u, 0u, 2u}, {4u, 4u, 10u}, {4u, 48u, 3u}, {4u, 64u, 13u}, {4u, 120u, 3u}, {4u, 136u, 3u}, {4u, 152u, 3u}, {4u, 168u, 24u}, {2u, 264u, 4u}, {4u, 272u, 11u}, {2u, 316u, 2u}, {4u, 320u, 1u}, {4u, 332u, 1u}, {4u, 344u, 1u}, {4u, 356u, 1u}, {4u, 368u, 1u}, {4u, 380u, 1u}, {2u, 384u, 2u}, {4u, 388u, 1u}, {2u, 392u, 2u}, {4u, 396u, 4u}, {2u, 412u, 4u}, {4u, 420u, 42u}, {4u, 592u, 3u}, {4u, 608u, 35u}, {4u, 752u, 3u}, {4u, 768u, 3u}, {2u, 812u, 6u}, {4u, 824u, 2u}, {4u, 836u, 13u}, {4u, 892u, 3u}, {4u, 908u, 3u}, {4u, 924u, 3u}, {4u, 940u, 5u}, {4u, 964u, 5u}, {2u, 984u, 2u}, {4u, 988u, 8u}, {2u, 1020u, 2u}, {4u, 1024u, 9u}, {4u, 1064u, 3u}, {4u, 1080u, 10u}, {4u, 1124u, 3u}, {4u, 1140u, 4u}, {4u, 1160u, 3u}, {4u, 1176u, 3u}, {4u, 1192u, 3u}, {4u, 1208u, 3u}, {4u, 1228u, 5u}, {2u, 1248u, 2u}, {4u, 1252u, 1u}, {4u, 1264u, 1u}, {4u, 1276u, 1u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_firing_effect[] = { {2u, 0u, 2u}, {4u, 4u, 9u}, {4u, 44u, 3u}, {4u, 60u, 3u}, {4u, 76u, 3u}, {4u, 92u, 3u}, {4u, 108u, 3u}, {4u, 124u, 2u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_hud_crosshair_item[] = { {2u, 0u, 2u}, {4u, 4u, 2u}, {2u, 12u, 2u}, {4u, 16u, 9u}, {2u, 52u, 2u}, {4u, 56u, 3u}, {2u, 68u, 2u}, {4u, 72u, 9u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_hud_crosshairs_element[] = { {2u, 0u, 4u}, {4u, 8u, 8u}, {4u, 44u, 3u}, {4u, 64u, 10u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_hud_element_header[] = { {2u, 0u, 4u}, {4u, 8u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_hud_interface[] = { {4u, 0u, 1u}, {4u, 8u, 2u}, {2u, 16u, 6u}, {4u, 28u, 8u}, {2u, 60u, 2u}, {4u, 64u, 9u}, {4u, 108u, 1u}, {4u, 120u, 1u}, {4u, 132u, 1u}, {4u, 144u, 1u}, {4u, 156u, 2u}, {4u, 172u, 1u}, {4u, 184u, 33u}, {2u, 316u, 4u}, {4u, 324u, 1u}, {2u, 330u, 1u}, {4u, 332u, 12u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_hud_meter_element[] = { {2u, 0u, 4u}, {4u, 8u, 7u}, {2u, 36u, 2u}, {4u, 40u, 2u}, {2u, 48u, 2u}, {4u, 52u, 6u}, {4u, 80u, 6u}, {2u, 106u, 1u}, {2u, 110u, 1u}, {4u, 112u, 4u}, {4u, 136u, 11u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_hud_number_element[] = { {2u, 0u, 4u}, {4u, 8u, 7u}, {2u, 36u, 2u}, {4u, 40u, 2u}, {2u, 48u, 2u}, {4u, 52u, 9u}, {2u, 88u, 2u}, {4u, 92u, 3u}, {4u, 108u, 3u}, {2u, 120u, 2u}, {4u, 124u, 9u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_hud_overlay[] = { {4u, 0u, 1u}, {4u, 8u, 3u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_hud_overlay_item[] = { {2u, 0u, 2u}, {4u, 4u, 2u}, {2u, 12u, 2u}, {4u, 16u, 9u}, {2u, 52u, 2u}, {4u, 56u, 3u}, {2u, 68u, 4u}, {4u, 76u, 15u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_hud_overlays_element[] = { {2u, 0u, 4u}, {4u, 8u, 8u}, {4u, 44u, 3u}, {4u, 64u, 10u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_hud_static_element[] = { {2u, 0u, 4u}, {4u, 8u, 7u}, {2u, 36u, 2u}, {4u, 40u, 2u}, {2u, 48u, 2u}, {4u, 52u, 6u}, {4u, 80u, 6u}, {2u, 104u, 2u}, {4u, 108u, 3u}, {2u, 120u, 2u}, {4u, 124u, 1u}, {4u, 136u, 11u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_magazine[] = { {4u, 0u, 1u}, {2u, 4u, 8u}, {4u, 20u, 1u}, {2u, 24u, 2u}, {4u, 28u, 3u}, {4u, 56u, 1u}, {4u, 64u, 3u}, {4u, 80u, 6u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weapon_trigger[] = { {4u, 0u, 8u}, {2u, 32u, 8u}, {4u, 48u, 8u}, {2u, 80u, 2u}, {4u, 84u, 3u}, {4u, 100u, 2u}, {2u, 108u, 2u}, {4u, 112u, 10u}, {4u, 156u, 28u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weather_particle_system[] = { {4u, 0u, 10u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_weather_particle_type[] = { {4u, 32u, 36u}, {4u, 180u, 57u}, {4u, 412u, 2u}, {2u, 420u, 4u}, {4u, 428u, 7u}, {2u, 456u, 8u}, {4u, 500u, 1u}, {4u, 508u, 2u}, {2u, 516u, 4u}, {4u, 524u, 3u}, {2u, 536u, 2u}, {4u, 540u, 3u}, {2u, 552u, 2u}, {4u, 556u, 7u}, {0u, 0u, 0u} };
static struct forge_loose_bswap_op const s_bswap_wind[] = { {4u, 0u, 16u}, {0u, 0u, 0u} };

static struct forge_loose_bswap_desc const s_forge_loose_bswap_descs[] = {
	{ "actor_definition", 1272u, s_bswap_actor_definition },
	{ "actor_palette", 16u, s_bswap_actor_palette },
	{ "actor_starting_location", 28u, s_bswap_actor_starting_location },
	{ "actor_variant_change_colors", 32u, s_bswap_actor_variant_change_colors },
	{ "actor_variant_definition", 568u, s_bswap_actor_variant_definition },
	{ "ai_animation_reference", 60u, s_bswap_ai_animation_reference },
	{ "ai_command", 32u, s_bswap_ai_command },
	{ "ai_command_list", 96u, s_bswap_ai_command_list },
	{ "ai_command_point", 20u, s_bswap_ai_command_point },
	{ "ai_recording_reference", 40u, s_bswap_ai_recording_reference },
	{ "ai_script_reference", 40u, s_bswap_ai_script_reference },
	{ "animation", 180u, s_bswap_animation },
	{ "animation_graph", 128u, s_bswap_animation_graph },
	{ "animation_graph_device_animations", 96u, s_bswap_animation_graph_device_animations },
	{ "animation_graph_first_person_weapon_animations", 28u, s_bswap_animation_graph_first_person_weapon_animations },
	{ "animation_graph_ik_point", 64u, s_bswap_animation_graph_ik_point },
	{ "animation_graph_node", 64u, s_bswap_animation_graph_node },
	{ "animation_graph_object_overlay", 20u, s_bswap_animation_graph_object_overlay },
	{ "animation_graph_sound_reference", 20u, s_bswap_animation_graph_sound_reference },
	{ "animation_graph_unit_seat", 100u, s_bswap_animation_graph_unit_seat },
	{ "animation_graph_weapon_animations", 28u, s_bswap_animation_graph_weapon_animations },
	{ "animation_graph_weapon_class", 188u, s_bswap_animation_graph_weapon_class },
	{ "animation_graph_weapon_type", 60u, s_bswap_animation_graph_weapon_type },
	{ "animation_index", 2u, s_bswap_animation_index },
	{ "antenna", 208u, s_bswap_antenna },
	{ "antenna_vertex", 128u, s_bswap_antenna_vertex },
	{ "auxilary_meter", 324u, s_bswap_auxilary_meter },
	{ "auxilary_overlay", 132u, s_bswap_auxilary_overlay },
	{ "biped", 120u, s_bswap_biped },
	{ "biped_contact_point", 64u, s_bswap_biped_contact_point },
	{ "biped_definition", 1268u, s_bswap_biped_definition },
	{ "bitmap_data", 48u, s_bswap_bitmap_data },
	{ "bitmap_group", 108u, s_bswap_bitmap_group },
	{ "bitmap_sequence", 64u, s_bswap_bitmap_sequence },
	{ "bitmap_sprite", 32u, s_bswap_bitmap_sprite },
	{ "breakable_surface_particle_effect", 128u, s_bswap_breakable_surface_particle_effect },
	{ "bsp2d_node", 20u, s_bswap_bsp2d_node },
	{ "bsp2d_reference", 8u, s_bswap_bsp2d_reference },
	{ "bsp3d_node", 12u, s_bswap_bsp3d_node },
	{ "bsp_switch_trigger_volume", 8u, s_bswap_bsp_switch_trigger_volume },
	{ "camera_track", 48u, s_bswap_camera_track },
	{ "camera_track_control_point", 60u, s_bswap_camera_track_control_point },
	{ "collision_bsp", 96u, s_bswap_collision_bsp },
	{ "collision_edge", 24u, s_bswap_collision_edge },
	{ "collision_leaf", 8u, s_bswap_collision_leaf },
	{ "collision_model", 664u, s_bswap_collision_model },
	{ "collision_node", 64u, s_bswap_collision_node },
	{ "collision_surface", 12u, s_bswap_collision_surface },
	{ "collision_vertex", 16u, s_bswap_collision_vertex },
	{ "color_table", 12u, s_bswap_color_table },
	{ "color_table_color", 48u, s_bswap_color_table_color },
	{ "continuous_damage_effect", 512u, s_bswap_continuous_damage_effect },
	{ "contrail", 324u, s_bswap_contrail },
	{ "contrail_point_state", 104u, s_bswap_contrail_point_state },
	{ "control", 64u, s_bswap_control },
	{ "conversation", 116u, s_bswap_conversation },
	{ "conversation_line", 124u, s_bswap_conversation_line },
	{ "conversation_participant", 84u, s_bswap_conversation_participant },
	{ "cutscene_camera_point", 104u, s_bswap_cutscene_camera_point },
	{ "cutscene_flag", 92u, s_bswap_cutscene_flag },
	{ "cutscene_title", 96u, s_bswap_cutscene_title },
	{ "damage", 220u, s_bswap_damage },
	{ "damage_effect", 672u, s_bswap_damage_effect },
	{ "damage_permutation", 32u, s_bswap_damage_permutation },
	{ "damage_region", 84u, s_bswap_damage_region },
	{ "damage_resistance", 600u, s_bswap_damage_resistance },
	{ "damage_resistance_material", 72u, s_bswap_damage_resistance_material },
	{ "decal", 268u, s_bswap_decal },
	{ "decal_palette", 16u, s_bswap_decal_palette },
	{ "detail_object", 6u, s_bswap_detail_object },
	{ "detail_object_cell", 32u, s_bswap_detail_object_cell },
	{ "detail_object_collection", 128u, s_bswap_detail_object_collection },
	{ "detail_object_collection_palette", 48u, s_bswap_detail_object_collection_palette },
	{ "detail_object_type", 96u, s_bswap_detail_object_type },
	{ "device", 276u, s_bswap_device },
	{ "device_definition", 656u, s_bswap_device_definition },
	{ "device_group", 52u, s_bswap_device_group },
	{ "dialogue_definition", 4112u, s_bswap_dialogue_definition },
	{ "effect", 64u, s_bswap_effect },
	{ "effect_event", 68u, s_bswap_effect_event },
	{ "effect_location", 32u, s_bswap_effect_location },
	{ "effect_part", 104u, s_bswap_effect_part },
	{ "effect_particles", 232u, s_bswap_effect_particles },
	{ "encounter", 176u, s_bswap_encounter },
	{ "encounter_player_starting_location", 52u, s_bswap_encounter_player_starting_location },
	{ "equipment", 40u, s_bswap_equipment },
	{ "equipment_definition", 800u, s_bswap_equipment_definition },
	{ "firing_position", 24u, s_bswap_firing_position },
	{ "flag", 96u, s_bswap_flag },
	{ "flag_attachment_point", 52u, s_bswap_flag_attachment_point },
	{ "fog", 396u, s_bswap_fog },
	{ "font", 156u, s_bswap_font },
	{ "font_character", 20u, s_bswap_font_character },
	{ "font_character_index", 2u, s_bswap_font_character_index },
	{ "font_character_table", 12u, s_bswap_font_character_table },
	{ "game_globals", 428u, s_bswap_game_globals },
	{ "game_globals_difficulty_information", 644u, s_bswap_game_globals_difficulty_information },
	{ "game_globals_falling_damage", 152u, s_bswap_game_globals_falling_damage },
	{ "game_globals_first_person_interface", 192u, s_bswap_game_globals_first_person_interface },
	{ "game_globals_grenade", 68u, s_bswap_game_globals_grenade },
	{ "game_globals_interface_tag_references", 304u, s_bswap_game_globals_interface_tag_references },
	{ "game_globals_multiplayer_information", 160u, s_bswap_game_globals_multiplayer_information },
	{ "game_globals_player_control", 128u, s_bswap_game_globals_player_control },
	{ "game_globals_player_information", 244u, s_bswap_game_globals_player_information },
	{ "game_globals_rasterizer_data", 428u, s_bswap_game_globals_rasterizer_data },
	{ "game_globals_vehicle", 16u, s_bswap_game_globals_vehicle },
	{ "garbage_definition", 776u, s_bswap_garbage_definition },
	{ "gbxmodel", 232u, s_bswap_gbxmodel },
	{ "gbxmodel_geometry", 48u, s_bswap_gbxmodel_geometry },
	{ "gbxmodel_geometry_part", 132u, s_bswap_gbxmodel_geometry_part },
	{ "glow", 340u, s_bswap_glow },
	{ "grenade_count_panel", 192u, s_bswap_grenade_count_panel },
	{ "grenade_hud_interface", 504u, s_bswap_grenade_hud_interface },
	{ "hs_global", 92u, s_bswap_hs_global },
	{ "hs_reference", 40u, s_bswap_hs_reference },
	{ "hs_script", 92u, s_bswap_hs_script },
	{ "hs_source_file", 52u, s_bswap_hs_source_file },
	{ "hud_absolute_placement", 36u, s_bswap_hud_absolute_placement },
	{ "hud_globals", 1104u, s_bswap_hud_globals },
	{ "hud_message_text", 128u, s_bswap_hud_message_text },
	{ "hud_number", 100u, s_bswap_hud_number },
	{ "hud_screen_effect", 184u, s_bswap_hud_screen_effect },
	{ "hud_sound", 56u, s_bswap_hud_sound },
	{ "hud_state_message", 64u, s_bswap_hud_state_message },
	{ "hud_state_message_element", 2u, s_bswap_hud_state_message_element },
	{ "hud_waypoint_arrow", 104u, s_bswap_hud_waypoint_arrow },
	{ "icon_hud_element", 16u, s_bswap_icon_hud_element },
	{ "item", 396u, s_bswap_item },
	{ "item_collection_definition", 92u, s_bswap_item_collection_definition },
	{ "item_definition", 776u, s_bswap_item_definition },
	{ "item_permutation", 84u, s_bswap_item_permutation },
	{ "leaf_map", 28u, s_bswap_leaf_map },
	{ "leaf_portal", 24u, s_bswap_leaf_portal },
	{ "lens_flare", 240u, s_bswap_lens_flare },
	{ "lens_flare_reflection", 128u, s_bswap_lens_flare_reflection },
	{ "light", 352u, s_bswap_light },
	{ "light_fixture", 88u, s_bswap_light_fixture },
	{ "light_fixture_definition", 656u, s_bswap_light_fixture_definition },
	{ "light_volume", 332u, s_bswap_light_volume },
	{ "light_volume_frame", 176u, s_bswap_light_volume_frame },
	{ "lightning", 264u, s_bswap_lightning },
	{ "lightning_marker", 228u, s_bswap_lightning_marker },
	{ "lightning_shader", 180u, s_bswap_lightning_shader },
	{ "looping_sound", 84u, s_bswap_looping_sound },
	{ "looping_sound_detail", 104u, s_bswap_looping_sound_detail },
	{ "looping_sound_track", 160u, s_bswap_looping_sound_track },
	{ "machine", 64u, s_bswap_machine },
	{ "machine_definition", 804u, s_bswap_machine_definition },
	{ "map_leaf", 24u, s_bswap_map_leaf },
	{ "map_leaf_face", 16u, s_bswap_map_leaf_face },
	{ "mass_point", 128u, s_bswap_mass_point },
	{ "material", 884u, s_bswap_material },
	{ "material_effect", 28u, s_bswap_material_effect },
	{ "material_effect_material", 48u, s_bswap_material_effect_material },
	{ "material_effects", 12u, s_bswap_material_effects },
	{ "meter_hud_element", 104u, s_bswap_meter_hud_element },
	{ "metered_panel", 240u, s_bswap_metered_panel },
	{ "model", 232u, s_bswap_model },
	{ "model_geometry", 48u, s_bswap_model_geometry },
	{ "model_geometry_part", 104u, s_bswap_model_geometry_part },
	{ "model_marker", 64u, s_bswap_model_marker },
	{ "model_marker_instance", 32u, s_bswap_model_marker_instance },
	{ "model_node", 156u, s_bswap_model_node },
	{ "model_region", 76u, s_bswap_model_region },
	{ "model_region_permutation", 88u, s_bswap_model_region_permutation },
	{ "model_region_permutation_marker", 80u, s_bswap_model_region_permutation_marker },
	{ "model_shader_reference", 32u, s_bswap_model_shader_reference },
	{ "model_triangle", 6u, s_bswap_model_triangle },
	{ "model_vertex_compressed", 32u, s_bswap_model_vertex_compressed },
	{ "model_vertex_uncompressed", 68u, s_bswap_model_vertex_uncompressed },
	{ "motion_sensor_panel", 240u, s_bswap_motion_sensor_panel },
	{ "move_position", 80u, s_bswap_move_position },
	{ "multiplayer_scenario_description", 68u, s_bswap_multiplayer_scenario_description },
	{ "multiplayer_scenario_descriptions", 12u, s_bswap_multiplayer_scenario_descriptions },
	{ "multitexture_overlay", 480u, s_bswap_multitexture_overlay },
	{ "multitexture_overlay_effector", 220u, s_bswap_multitexture_overlay_effector },
	{ "netgame_equipment", 144u, s_bswap_netgame_equipment },
	{ "netgame_flag", 148u, s_bswap_netgame_flag },
	{ "object", 380u, s_bswap_object },
	{ "object_attachment", 72u, s_bswap_object_attachment },
	{ "object_change_color", 44u, s_bswap_object_change_color },
	{ "object_change_color_permutation", 28u, s_bswap_object_change_color_permutation },
	{ "object_definition", 380u, s_bswap_object_definition },
	{ "object_function", 360u, s_bswap_object_function },
	{ "object_name", 36u, s_bswap_object_name },
	{ "object_widget", 32u, s_bswap_object_widget },
	{ "optional_meter_hud_element", 104u, s_bswap_optional_meter_hud_element },
	{ "optional_static_hud_element", 104u, s_bswap_optional_static_hud_element },
	{ "particle", 356u, s_bswap_particle },
	{ "particle_system", 104u, s_bswap_particle_system },
	{ "particle_system_particle_state", 376u, s_bswap_particle_system_particle_state },
	{ "particle_system_physics_constant", 4u, s_bswap_particle_system_physics_constant },
	{ "particle_system_type", 128u, s_bswap_particle_system_type },
	{ "particle_system_type_state", 192u, s_bswap_particle_system_type_state },
	{ "pathfinding_sphere", 32u, s_bswap_pathfinding_sphere },
	{ "physics", 128u, s_bswap_physics },
	{ "placeholder_definition", 380u, s_bswap_placeholder_definition },
	{ "platoon", 172u, s_bswap_platoon },
	{ "platoon_rule", 8u, s_bswap_platoon_rule },
	{ "player_starting_location", 52u, s_bswap_player_starting_location },
	{ "point_physics", 64u, s_bswap_point_physics },
	{ "powered_mass_point", 128u, s_bswap_powered_mass_point },
	{ "predicted_resource", 8u, s_bswap_predicted_resource },
	{ "projectile", 208u, s_bswap_projectile },
	{ "projectile_definition", 588u, s_bswap_projectile_definition },
	{ "projectile_material_response", 160u, s_bswap_projectile_material_response },
	{ "recorded_animation", 64u, s_bswap_recorded_animation },
	{ "render_lighting", 116u, s_bswap_render_lighting },
	{ "scenario", 1456u, s_bswap_scenario },
	{ "scenery", 72u, s_bswap_scenery },
	{ "scenery_definition", 380u, s_bswap_scenery_definition },
	{ "shader", 40u, s_bswap_shader },
	{ "shader_definition", 40u, s_bswap_shader_definition },
	{ "shader_effect", 180u, s_bswap_shader_effect },
	{ "shader_environment", 836u, s_bswap_shader_environment },
	{ "shader_layer", 16u, s_bswap_shader_layer },
	{ "shader_model", 440u, s_bswap_shader_model },
	{ "shader_texture_animation", 56u, s_bswap_shader_texture_animation },
	{ "shader_transparent", 56u, s_bswap_shader_transparent },
	{ "shader_transparent_chicago", 108u, s_bswap_shader_transparent_chicago },
	{ "shader_transparent_chicago_extended", 120u, s_bswap_shader_transparent_chicago_extended },
	{ "shader_transparent_chicago_map", 220u, s_bswap_shader_transparent_chicago_map },
	{ "shader_transparent_generic", 108u, s_bswap_shader_transparent_generic },
	{ "shader_transparent_generic_map", 100u, s_bswap_shader_transparent_generic_map },
	{ "shader_transparent_generic_stage", 112u, s_bswap_shader_transparent_generic_stage },
	{ "shader_transparent_glass", 480u, s_bswap_shader_transparent_glass },
	{ "shader_transparent_meter", 260u, s_bswap_shader_transparent_meter },
	{ "shader_transparent_plasma", 332u, s_bswap_shader_transparent_plasma },
	{ "shader_transparent_water", 320u, s_bswap_shader_transparent_water },
	{ "sky", 208u, s_bswap_sky },
	{ "sky_animation", 36u, s_bswap_sky_animation },
	{ "sky_light", 116u, s_bswap_sky_light },
	{ "sky_reference", 16u, s_bswap_sky_reference },
	{ "sky_shader_function", 36u, s_bswap_sky_shader_function },
	{ "sound", 164u, s_bswap_sound },
	{ "sound_environment", 72u, s_bswap_sound_environment },
	{ "sound_permutation", 124u, s_bswap_sound_permutation },
	{ "sound_pitch_range", 72u, s_bswap_sound_pitch_range },
	{ "sound_scenery", 40u, s_bswap_sound_scenery },
	{ "sound_scenery_definition", 380u, s_bswap_sound_scenery_definition },
	{ "squad", 232u, s_bswap_squad },
	{ "starting_equipment", 204u, s_bswap_starting_equipment },
	{ "starting_profile", 104u, s_bswap_starting_profile },
	{ "static_hud_element", 104u, s_bswap_static_hud_element },
	{ "string_list", 12u, s_bswap_string_list },
	{ "string_list_entry", 20u, s_bswap_string_list_entry },
	{ "structure_background_sound_palette_entry", 116u, s_bswap_structure_background_sound_palette_entry },
	{ "structure_breakable_surface", 48u, s_bswap_structure_breakable_surface },
	{ "structure_bsp", 648u, s_bswap_structure_bsp },
	{ "structure_bsp_reference", 32u, s_bswap_structure_bsp_reference },
	{ "structure_cluster", 104u, s_bswap_structure_cluster },
	{ "structure_cluster_portal", 64u, s_bswap_structure_cluster_portal },
	{ "structure_collision_material", 20u, s_bswap_structure_collision_material },
	{ "structure_detail_object_data", 64u, s_bswap_structure_detail_object_data },
	{ "structure_fog_palette_entry", 136u, s_bswap_structure_fog_palette_entry },
	{ "structure_fog_plane", 32u, s_bswap_structure_fog_plane },
	{ "structure_fog_region", 40u, s_bswap_structure_fog_region },
	{ "structure_leaf", 16u, s_bswap_structure_leaf },
	{ "structure_lens_flare", 16u, s_bswap_structure_lens_flare },
	{ "structure_lens_flare_marker", 16u, s_bswap_structure_lens_flare_marker },
	{ "structure_lightmap", 32u, s_bswap_structure_lightmap },
	{ "structure_material", 256u, s_bswap_structure_material },
	{ "structure_mirror", 64u, s_bswap_structure_mirror },
	{ "structure_portal_index", 2u, s_bswap_structure_portal_index },
	{ "structure_runtime_decal", 16u, s_bswap_structure_runtime_decal },
	{ "structure_sound_environment_palette_entry", 80u, s_bswap_structure_sound_environment_palette_entry },
	{ "structure_subcluster", 36u, s_bswap_structure_subcluster },
	{ "structure_surface", 6u, s_bswap_structure_surface },
	{ "structure_surface_reference", 8u, s_bswap_structure_surface_reference },
	{ "structure_weather_palette_entry", 240u, s_bswap_structure_weather_palette_entry },
	{ "structure_weather_polyhedron", 32u, s_bswap_structure_weather_polyhedron },
	{ "tag_reference_camera_track", 16u, s_bswap_tag_reference_camera_track },
	{ "tag_reference_item", 16u, s_bswap_tag_reference_item },
	{ "tag_reference_object", 16u, s_bswap_tag_reference_object },
	{ "tag_reference_sound", 16u, s_bswap_tag_reference_sound },
	{ "trigger_volume", 96u, s_bswap_trigger_volume },
	{ "ui_widget", 1004u, s_bswap_ui_widget },
	{ "ui_widget_child", 80u, s_bswap_ui_widget_child },
	{ "ui_widget_collection", 12u, s_bswap_ui_widget_collection },
	{ "ui_widget_collection_widget", 16u, s_bswap_ui_widget_collection_widget },
	{ "ui_widget_conditional", 80u, s_bswap_ui_widget_conditional },
	{ "ui_widget_event_handler", 72u, s_bswap_ui_widget_event_handler },
	{ "ui_widget_game_data_input", 36u, s_bswap_ui_widget_game_data_input },
	{ "ui_widget_search_and_replace", 34u, s_bswap_ui_widget_search_and_replace },
	{ "unicode_string_list", 12u, s_bswap_unicode_string_list },
	{ "unicode_string_list_entry", 20u, s_bswap_unicode_string_list_entry },
	{ "unit", 372u, s_bswap_unit },
	{ "unit_camera", 88u, s_bswap_unit_camera },
	{ "unit_camera_track", 28u, s_bswap_unit_camera_track },
	{ "unit_definition", 752u, s_bswap_unit_definition },
	{ "unit_dialogue_variant", 24u, s_bswap_unit_dialogue_variant },
	{ "unit_hud", 48u, s_bswap_unit_hud },
	{ "unit_hud_interface", 1388u, s_bswap_unit_hud_interface },
	{ "unit_initial_weapon", 36u, s_bswap_unit_initial_weapon },
	{ "unit_powered_seat", 68u, s_bswap_unit_powered_seat },
	{ "unit_seat", 284u, s_bswap_unit_seat },
	{ "vehicle", 120u, s_bswap_vehicle },
	{ "vehicle_animation", 116u, s_bswap_vehicle_animation },
	{ "vehicle_definition", 1008u, s_bswap_vehicle_definition },
	{ "vehicle_suspension", 20u, s_bswap_vehicle_suspension },
	{ "vibrate_frequency", 20u, s_bswap_vibrate_frequency },
	{ "virtual_keyboard", 60u, s_bswap_virtual_keyboard },
	{ "virtual_keyboard_key", 80u, s_bswap_virtual_keyboard_key },
	{ "water_ripple", 76u, s_bswap_water_ripple },
	{ "weapon", 92u, s_bswap_weapon },
	{ "weapon_ammunition_object", 28u, s_bswap_weapon_ammunition_object },
	{ "weapon_definition", 1288u, s_bswap_weapon_definition },
	{ "weapon_firing_effect", 132u, s_bswap_weapon_firing_effect },
	{ "weapon_hud_crosshair_item", 108u, s_bswap_weapon_hud_crosshair_item },
	{ "weapon_hud_crosshairs_element", 104u, s_bswap_weapon_hud_crosshairs_element },
	{ "weapon_hud_element_header", 36u, s_bswap_weapon_hud_element_header },
	{ "weapon_hud_interface", 380u, s_bswap_weapon_hud_interface },
	{ "weapon_hud_meter_element", 180u, s_bswap_weapon_hud_meter_element },
	{ "weapon_hud_number_element", 160u, s_bswap_weapon_hud_number_element },
	{ "weapon_hud_overlay", 28u, s_bswap_weapon_hud_overlay },
	{ "weapon_hud_overlay_item", 136u, s_bswap_weapon_hud_overlay_item },
	{ "weapon_hud_overlays_element", 104u, s_bswap_weapon_hud_overlays_element },
	{ "weapon_hud_static_element", 180u, s_bswap_weapon_hud_static_element },
	{ "weapon_magazine", 112u, s_bswap_weapon_magazine },
	{ "weapon_trigger", 276u, s_bswap_weapon_trigger },
	{ "weather_particle_system", 48u, s_bswap_weather_particle_system },
	{ "weather_particle_type", 604u, s_bswap_weather_particle_type },
	{ "wind", 64u, s_bswap_wind },
	{ NULL, 0u, NULL }
};
