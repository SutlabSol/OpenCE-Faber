/*
MANTLE_BITMAP_OVERRIDE.H

Live RGBA8888 GL texture overrides for Mantle Editor Bridge (Protocol v1).
100% dormant (0 GL objects allocated) unless explicitly populated by the bridge.
*/

#ifndef __MANTLE_BITMAP_OVERRIDE_H
#define __MANTLE_BITMAP_OVERRIDE_H

#ifdef __cplusplus
extern "C" {
#endif

void *mantle_bitmap_override_get(void const *bitmap_ptr);
int mantle_bitmap_override_set(
	void const *bitmap_ptr,
	long tag_index,
	short bitmap_index,
	int width,
	int height,
	unsigned char const *rgba,
	unsigned int byte_len);
void mantle_bitmap_override_clear_all(void);

#ifdef __cplusplus
}
#endif

#endif /* __MANTLE_BITMAP_OVERRIDE_H */
