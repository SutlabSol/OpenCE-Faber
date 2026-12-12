/*
 * LOADING_HOLOGRAM_GL.C
 *
 * OpenGL 3.3 Core / OpenGL ES 3.0 renderer for the holographic BSP dot-matrix
 * loading/downloading/cache-building screen and Halo CE stepped blue bar.
 */

#include "loading_hologram.h"
#include "loading_hologram_bar_data.h"
#include "xgpu.h"
#include "sdl_platform.h"
#include "text_hires.h"
#include "zlib_prefixed.h"

#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static struct
{
	int ready;
	GLuint bg_program;
	GLuint pt_program;
	GLuint bar_program;
	GLuint txt_program;

	GLuint fs_vao;
	GLuint fs_vbo;
	GLuint pt_vao;
	GLuint pt_vbo;
	GLuint txt_vao;
	GLuint txt_vbo;

	GLuint bar_track_tex;
	GLuint bar_fill_tex;

	GLuint bot_tex;
	int bot_w;
	int bot_h;
	char bot_text[160];
	char pending_bot_text[160];
	int bot_dirty;

	GLuint top_tex;
	int top_w;
	int top_h;
	char top_text[256];
	char pending_top_text[256];
	int top_dirty;

	struct loading_hologram_particle *particles;
	long particle_count;
	long particle_cap;
	float cloud_radius;
	int camera_mode;
	int bsp_count;
	float last_window_width;

	int morph_active;
	int morph_completed;
	float morph_start_sec;
	float morph_dur_sec;
	float last_assemble;

	int ring_dive_active;
	float ring_dive_start_sec;
	float ring_dive_dur_sec;
	float ring_dive_start_radius;
	float last_render_spin;
	float bsp_spin_base_sec;

	GLint bg_u_res;
	GLint bg_u_time;
	GLint bg_u_fade;

	GLint pt_u_proj;
	GLint pt_u_view;
	GLint pt_u_model;
	GLint pt_u_params; /* x=assemble, y=time, z=pointScale, w=fade */
	GLint pt_u_depth;  /* x=halfDepth, y=isCloseRing, z=isMorphing, w=windowWidth */

	GLint bar_u_res;
	GLint bar_u_params; /* x=progress, y=time, z=fade, w=0 */
	GLint bar_u_track;
	GLint bar_u_fill;

	GLint txt_u_tex;
	GLint txt_u_texel;
	GLint txt_u_fade;
	GLint txt_u_tint;
} s_holo;

#ifdef HALO_GLES
#define HOLO_GLSL_HDR "#version 300 es\nprecision highp float;\n"
#else
#define HOLO_GLSL_HDR "#version 330 core\n"
#endif

static const char *const k_fs_vert =
	HOLO_GLSL_HDR
	"layout(location = 0) in vec2 aCorner;\n"
	"out vec2 vUv;\n"
	"void main() {\n"
	"  vUv = aCorner * 0.5 + 0.5;\n"
	"  gl_Position = vec4(aCorner, 0.0, 1.0);\n"
	"}\n";

static const char *const k_bg_frag =
	HOLO_GLSL_HDR
	"in vec2 vUv;\n"
	"uniform vec2 uResolution;\n"
	"uniform float uTime;\n"
	"uniform float uFade;\n"
	"out vec4 outColor;\n"
	"void main() {\n"
	"  vec2 p = vUv - vec2(0.5, 0.54);\n"
	"  p.x *= uResolution.x / max(uResolution.y, 1.0);\n"
	"  float r = length(p);\n"
	"  float vig = smoothstep(1.22, 0.08, r);\n"
	"  vec3 col = mix(vec3(0.012, 0.036, 0.088), vec3(0.038, 0.112, 0.245), vig);\n"
	"  col += vec3(0.020, 0.068, 0.155) * smoothstep(0.55, 0.0, abs(vUv.y - 0.54));\n"
	"  vec2 cell = abs(fract(p * 18.0) - 0.5);\n"
	"  float grid = smoothstep(0.022, 0.0, min(cell.x, cell.y));\n"
	"  col += vec3(0.065, 0.175, 0.340) * grid * vig * 0.38;\n"
	"  float scan = smoothstep(0.024, 0.0, abs(fract(vUv.y - uTime * 0.055) - 0.5));\n"
	"  col += vec3(0.035, 0.105, 0.220) * scan * vig;\n"
	"  outColor = vec4(col * uFade, 1.0);\n"
	"}\n";

static const char *const k_pt_vert =
	HOLO_GLSL_HDR
	"layout(location = 0) in vec3 aStart;\n"
	"layout(location = 1) in vec4 aTarget;\n"
	"layout(location = 2) in vec3 aSwerve;\n"
	"layout(location = 3) in float aMeta;\n"
	"uniform vec4 uProj[4];\n"
	"uniform vec4 uView[4];\n"
	"uniform vec4 uModel[4];\n"
	"uniform vec4 uParams;\n" /* x=assemble, y=time, z=pointScale, w=fade */
	"uniform vec4 uDepth;\n"  /* x=halfDepth, y=isCloseRing, z=isMorphing, w=windowWidth */
	"out float vAlpha;\n"
	"out float vShade;\n"
	"out float vElev;\n"
	"out float vRingMode;\n"
	"vec4 mul4(vec4 m[4], vec4 v) {\n"
	"  return m[0] * v.x + m[1] * v.y + m[2] * v.z + m[3] * v.w;\n"
	"}\n"
	"void main() {\n"
	"  vec3 pos;\n"
	"  float isDust = aMeta < 0.0 ? 1.0 : 0.0;\n"
	"  if (isDust > 0.5) {\n"
	"    float driftSpan = mix(0.65, 1.80, step(0.5, uDepth.y));\n"
	"    pos = aStart + vec3(\n"
	"      sin(uParams.y * 0.17 + aTarget.w * 41.0),\n"
	"      cos(uParams.y * 0.13 + aTarget.w * 37.0),\n"
	"      sin(uParams.y * 0.11 + aTarget.w * 19.0)\n"
	"    ) * driftSpan;\n"
	"    vAlpha = 0.16 * uParams.w;\n"
	"    vShade = 0.75;\n"
	"    vElev = 0.30;\n"
	"  } else {\n"
	"    float wWidth = clamp(uDepth.w, 0.06, 0.36);\n"
	"    float t = clamp((uParams.x - aTarget.w * (1.0 - wWidth)) / wWidth, 0.0, 1.0);\n"
	"    t = t * t * (3.0 - 2.0 * t);\n"
	"    vec3 legA = mix(aStart, aSwerve, t);\n"
	"    vec3 legB = mix(aSwerve, aTarget.xyz, t);\n"
	"    pos = mix(legA, legB, t);\n"
	"    pos += vec3(sin(uParams.y * 1.1 + aTarget.w * 53.0), cos(uParams.y * 1.3 + aTarget.w * 29.0), 0.0) * 0.004 * t;\n"
	"    float birthAlpha = (uDepth.z > 0.5) ? 1.0 : smoothstep(0.01, 0.24, t);\n"
	"    vAlpha = uParams.w * birthAlpha;\n"
	"    float halfD = max(uDepth.x, 0.001);\n"
	"    vShade = mix(0.46, 1.0, clamp(pos.z / halfD * 0.5 + 0.5, 0.0, 1.0));\n"
	"    vElev = clamp(aMeta, 0.0, 1.0);\n"
	"  }\n"
	"  vRingMode = clamp(uDepth.y, 0.0, 1.0);\n"
	"  vec4 worldPos = mul4(uModel, vec4(pos, 1.0));\n"
	"  vec4 viewPos = mul4(uView, worldPos);\n"
	"  gl_Position = mul4(uProj, viewPos);\n"
	"  float dist = max(-viewPos.z, 0.45);\n"
	"  float kindScale = isDust > 0.5 ? 0.55 : 1.0;\n"
	"  float closeFade = uDepth.y > 0.5 ? smoothstep(22.0, 3.0, dist) * 0.65 + 0.35 : 1.0;\n"
	"  float morphDim = (uDepth.z > 0.5) ? (1.0 - 0.52 * sin(3.1415926 * clamp(uParams.x, 0.0, 1.0))) : 1.0;\n"
	"  float nearClipFade = smoothstep(0.45, 2.20, dist);\n"
	"  vAlpha *= closeFade * morphDim * nearClipFade;\n"
	"  float maxPt = mix(34.0, 20.0, step(0.5, uDepth.z));\n"
	"  gl_PointSize = clamp(uParams.z * kindScale / dist, 1.4, maxPt);\n"
	"}\n";

static const char *const k_pt_frag =
	HOLO_GLSL_HDR
	"in float vAlpha;\n"
	"in float vShade;\n"
	"in float vElev;\n"
	"in float vRingMode;\n"
	"out vec4 outColor;\n"
	"void main() {\n"
	"  vec2 off = gl_PointCoord - 0.5;\n"
	"  float falloff = exp(-dot(off, off) * 9.2);\n"
	"  if (falloff < 0.01) discard;\n"
	"  vec3 lowCol = vec3(0.32, 0.68, 1.00);\n"
	"  vec3 highCol = vec3(0.76, 0.91, 1.00);\n"
	"  vec3 bspCol = mix(lowCol, highCol, vElev * 0.78 + vShade * 0.22);\n"
	"  vec3 rOcean = vec3(0.06, 0.34, 0.94);\n"
	"  vec3 rSteel = vec3(0.16, 0.68, 0.98);\n"
	"  vec3 rLand  = vec3(0.26, 0.90, 0.86);\n"
	"  vec3 rPeak  = vec3(0.86, 0.99, 1.00);\n"
	"  vec3 ringCol = mix(rOcean, rSteel, smoothstep(0.18, 0.38, vElev));\n"
	"  ringCol = mix(ringCol, rLand, smoothstep(0.42, 0.68, vElev));\n"
	"  ringCol = mix(ringCol, rPeak, smoothstep(0.74, 0.96, vElev));\n"
	"  vec3 col = mix(bspCol, ringCol, vRingMode);\n"
	"  outColor = vec4(col * vShade, falloff * vAlpha);\n"
	"}\n";

static const char *const k_bar_frag =
	HOLO_GLSL_HDR
	"in vec2 vUv;\n"
	"uniform vec2 uResolution;\n"
	"uniform vec4 uParams;\n" /* x=progress, y=time, z=fade */
	"uniform sampler2D uTrackTex;\n"
	"uniform sampler2D uFillTex;\n"
	"out vec4 outColor;\n"
	"void main() {\n"
	"  float px = 1.0 / max(uResolution.y, 1.0);\n"
	"  float aspect = max(uResolution.x / max(uResolution.y, 1.0), 0.5);\n"
	"  float yLow = 0.082;\n"
	"  float yHigh = 0.158;\n" /* Flush with top of Halo CE MAP NAME (0.096 + 0.062) */
	"  float stepX0 = 0.805;\n"
	"  float stepX1 = stepX0 + (yHigh - yLow) / aspect * 0.72;\n"
	"  float k = clamp((vUv.x - stepX0) / max(stepX1 - stepX0, 0.001), 0.0, 1.0);\n"
	"  float yTop = mix(yLow, yHigh, k);\n"
	"  float dyDx = ((yHigh - yLow) / max(stepX1 - stepX0, 0.001)) / aspect;\n"
	"  float slopeScale = (vUv.x >= stepX0 && vUv.x <= stepX1) ? sqrt(1.0 + dyDx * dyDx) : 1.0;\n"
	"  float dTop = (vUv.y - yTop) / slopeScale;\n"
	"  float inside = step(vUv.y, yTop);\n"
	"  float prog = clamp(uParams.x, 0.0, 1.0);\n"
	"  float fillCut = (prog > 0.001) ? smoothstep(prog + 0.0020, prog - 0.0020, vUv.x) : 0.0;\n"
	"  float fillMask = inside * fillCut;\n"
	"  float trackMask = inside * (1.0 - fillCut);\n"
	"  float vertNorm = 1.0 - clamp(vUv.y / max(yTop, 0.001), 0.0, 1.0);\n"
	"  vec4 trk = texture(uTrackTex, vec2(fract(vUv.x * 4.0), vertNorm));\n"
	"  vec4 fil = texture(uFillTex, vec2(fract(vUv.x * 2.0 - uParams.y * 0.08), vertNorm));\n"
	"  vec3 fillCol = fil.rgb;\n"
	"  float leadBar = inside * exp(-abs(vUv.x - prog) / max(2.8 * px / aspect, 0.0022)) * step(0.005, prog) * step(prog, 0.995);\n"
	"  fillCol += vec3(0.24, 0.58, 0.96) * (leadBar * 0.45 * (1.0 - vertNorm * 0.6));\n"
	"  vec3 bodyCol = trk.rgb * trackMask + fillCol * fillMask;\n"
	"  float borderThick = max(2.0 * px, 0.0022);\n"
	"  float topLine = smoothstep(borderThick * 1.25, borderThick * 0.25, abs(dTop));\n"
	"  float darkRim = (dTop > 0.0) ? exp(-dTop / max(borderThick * 2.4, 0.003)) * 0.55 : 0.0;\n"
	"  vec3 ceDarkRimCol = mix(vec3(0.145, 0.480, 0.900), vec3(0.085, 0.310, 0.680), clamp((yTop - yLow) / max(yHigh - yLow, 0.001), 0.0, 1.0) * 0.25);\n"
	"  vec3 rgb = mix(vec3(0.008, 0.020, 0.055) * darkRim, bodyCol, inside);\n"
	"  rgb = mix(rgb, ceDarkRimCol, topLine);\n"
	"  float alpha = clamp(max(max(trk.a * trackMask + fil.a * fillMask, topLine), darkRim), 0.0, 1.0);\n"
	"  if (alpha < 0.005) discard;\n"
	"  outColor = vec4(rgb * uParams.z, alpha * uParams.z);\n"
	"}\n";

static const char *const k_txt_vert =
	HOLO_GLSL_HDR
	"layout(location = 0) in vec2 aPos;\n"
	"layout(location = 1) in vec2 aUv;\n"
	"out vec2 vUv;\n"
	"void main() {\n"
	"  vUv = aUv;\n"
	"  gl_Position = vec4(aPos, 0.0, 1.0);\n"
	"}\n";

static const char *const k_txt_frag =
	HOLO_GLSL_HDR
	"in vec2 vUv;\n"
	"uniform sampler2D uTex;\n"
	"uniform vec2 uTexel;\n"
	"uniform float uFade;\n"
	"uniform vec4 uTint;\n" /* xyz=top tint mul, w=intensity */
	"out vec4 outColor;\n"
	"void main() {\n"
	"  float a = texture(uTex, vUv).r;\n"
	"  float sh = texture(uTex, vUv - vec2(uTexel.x * 1.8, uTexel.y * 1.8)).r * 0.55;\n"
	"  float halo = (\n"
	"    texture(uTex, vUv + vec2(uTexel.x * 1.3, 0.0)).r +\n"
	"    texture(uTex, vUv - vec2(uTexel.x * 1.3, 0.0)).r +\n"
	"    texture(uTex, vUv + vec2(0.0, uTexel.y * 1.3)).r +\n"
	"    texture(uTex, vUv - vec2(0.0, uTexel.y * 1.3)).r\n"
	"  ) * 0.25;\n"
	"  float outAlpha = max(a, max(sh, halo * 0.72));\n"
	"  if (outAlpha < 0.02) discard;\n"
	"  vec3 topCol = vec3(0.42, 0.72, 1.00) * uTint.rgb;\n"
	"  vec3 botCol = vec3(0.14, 0.49, 0.92) * uTint.rgb;\n"
	"  vec3 faceCol = mix(topCol, botCol, clamp(vUv.y, 0.0, 1.0)) * uTint.w;\n"
	"  vec3 shadowCol = vec3(0.015, 0.055, 0.16);\n"
	"  vec3 col = mix(shadowCol, faceCol, clamp(a * 1.12, 0.0, 1.0));\n"
	"  outColor = vec4(col * uFade, outAlpha * uFade);\n"
	"}\n";

static void mat4_perspective(float fov_deg, float aspect, float near_z, float far_z, float out[16])
{
	float f = 1.0f / tanf(fov_deg * (float)M_PI / 360.0f);
	float nf = 1.0f / (near_z - far_z);

	memset(out, 0, sizeof(float) * 16);
	out[0] = f / (aspect > 0.01f ? aspect : 1.0f);
	out[5] = f;
	out[10] = (far_z + near_z) * nf;
	out[11] = -1.0f;
	out[14] = 2.0f * far_z * near_z * nf;
}

static void mat4_look_at(const float eye[3], const float center[3], const float up[3], float out[16])
{
	float zx = eye[0] - center[0];
	float zy = eye[1] - center[1];
	float zz = eye[2] - center[2];
	float len = sqrtf(zx * zx + zy * zy + zz * zz);
	float xx, xy, xz, yx, yy, yz;

	if (len < 1e-6f) len = 1.0f;
	zx /= len; zy /= len; zz /= len;

	xx = up[1] * zz - up[2] * zy;
	xy = up[2] * zx - up[0] * zz;
	xz = up[0] * zy - up[1] * zx;
	len = sqrtf(xx * xx + xy * xy + xz * xz);
	if (len < 1e-6f) len = 1.0f;
	xx /= len; xy /= len; xz /= len;

	yx = zy * xz - zz * xy;
	yy = zz * xx - zx * xz;
	yz = zx * xy - zy * xx;

	out[0] = xx; out[1] = yx; out[2] = zx; out[3] = 0.0f;
	out[4] = xy; out[5] = yy; out[6] = zy; out[7] = 0.0f;
	out[8] = xz; out[9] = yz; out[10] = zz; out[11] = 0.0f;
	out[12] = -(xx * eye[0] + xy * eye[1] + xz * eye[2]);
	out[13] = -(yx * eye[0] + yy * eye[1] + yz * eye[2]);
	out[14] = -(zx * eye[0] + zy * eye[1] + zz * eye[2]);
	out[15] = 1.0f;
}

static void mat4_turn_y(float angle, float out[16])
{
	float c = cosf(angle);
	float s = sinf(angle);

	memset(out, 0, sizeof(float) * 16);
	out[0] = c;
	out[2] = s;
	out[5] = 1.0f;
	out[8] = -s;
	out[10] = c;
	out[15] = 1.0f;
}

static GLuint compile_and_link(const char *vert_src, const char *frag_src, const char *label)
{
	GLuint vs = xgpu_compile_shader(GL_VERTEX_SHADER, vert_src, label);
	GLuint fs = xgpu_compile_shader(GL_FRAGMENT_SHADER, frag_src, label);
	GLuint prog = (vs && fs) ? xgpu_link_program(vs, fs, label) : 0;

	if (vs) glDeleteShader(vs);
	if (fs) glDeleteShader(fs);
	return prog;
}

static GLuint upload_rgba_z_texture(unsigned char const *z_data, unsigned long z_size, int w, int h)
{
	unsigned long raw_len = (unsigned long)w * (unsigned long)h * 4u;
	unsigned char *rgba = (unsigned char *)malloc((size_t)raw_len);
	GLuint tex = 0;

	if (!rgba)
		return 0;
	if (uncompress((Bytef *)rgba, (uLongf *)&raw_len, (Bytef const *)z_data, (uLong)z_size) == Z_OK &&
		raw_len == (unsigned long)w * (unsigned long)h * 4u)
	{
		glActiveTexture(GL_TEXTURE0);
		glBindSampler(0, 0);
#ifdef GL_PIXEL_UNPACK_BUFFER
		glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
#endif
		glGenTextures(1, &tex);
		glBindTexture(GL_TEXTURE_2D, tex);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
		glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
		glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	}
	free(rgba);
	return tex;
}

static void update_label_texture(
	char const *new_text,
	int pixel_height,
	int use_ui_font,
	char *cached_text,
	size_t cached_cap,
	GLuint *tex_out,
	int *w_out,
	int *h_out)
{
	unsigned char *alpha;
	int w = 0, h = 0;
	char const *safe = (new_text && new_text[0]) ? new_text : "";

	if (strncmp(cached_text, safe, cached_cap - 1) == 0 && (safe[0] == '\0' ? (*tex_out == 0) : (*tex_out != 0)))
		return;

	if (*tex_out)
	{
		xgpu_gl_texture_deleted(*tex_out);
		glDeleteTextures(1, tex_out);
		*tex_out = 0;
	}
	*w_out = 0;
	*h_out = 0;
	strncpy(cached_text, safe, cached_cap - 1);
	cached_text[cached_cap - 1] = '\0';

	if (!safe[0])
		return;

	alpha = text_hires_rasterize_banner_ex(safe, pixel_height, use_ui_font, &w, &h);
	if (!alpha || w <= 0 || h <= 0)
	{
		free(alpha);
		return;
	}

	glActiveTexture(GL_TEXTURE0);
	glBindSampler(0, 0);
#ifdef GL_PIXEL_UNPACK_BUFFER
	glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
#endif
	glGenTextures(1, tex_out);
	glBindTexture(GL_TEXTURE_2D, *tex_out);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
	glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, w, h, 0, GL_RED, GL_UNSIGNED_BYTE, alpha);
	free(alpha);

	*w_out = w;
	*h_out = h;
}

void loading_hologram_gl_set_labels(char const *bottom_label, char const *top_status)
{
	char const *safe_bot = (bottom_label && bottom_label[0]) ? bottom_label : "";
	char const *safe_top = (top_status && top_status[0]) ? top_status : "";

	if (!s_holo.ready)
		return;

	if (strncmp(s_holo.pending_bot_text, safe_bot, sizeof(s_holo.pending_bot_text) - 1) != 0)
	{
		strncpy(s_holo.pending_bot_text, safe_bot, sizeof(s_holo.pending_bot_text) - 1);
		s_holo.pending_bot_text[sizeof(s_holo.pending_bot_text) - 1] = '\0';
		s_holo.bot_dirty = 1;
	}
	if (strncmp(s_holo.pending_top_text, safe_top, sizeof(s_holo.pending_top_text) - 1) != 0)
	{
		strncpy(s_holo.pending_top_text, safe_top, sizeof(s_holo.pending_top_text) - 1);
		s_holo.pending_top_text[sizeof(s_holo.pending_top_text) - 1] = '\0';
		s_holo.top_dirty = 1;
	}
}

int loading_hologram_gl_begin(
	struct loading_hologram_particle const *particles,
	long particle_count,
	float cloud_radius,
	int camera_mode,
	char const *bottom_label,
	char const *top_status)
{
	static const float fs_verts[6] = { -1.0f, -1.0f, 3.0f, -1.0f, -1.0f, 3.0f };

	if (!xgpu_gl_ready() || !particles || particle_count <= 0)
		return 0;

	loading_hologram_gl_end();
	memset(&s_holo, 0, sizeof(s_holo));

	s_holo.bg_program = compile_and_link(k_fs_vert, k_bg_frag, "hologram bg");
	s_holo.pt_program = compile_and_link(k_pt_vert, k_pt_frag, "hologram particles");
	s_holo.bar_program = compile_and_link(k_fs_vert, k_bar_frag, "hologram bar");
	s_holo.txt_program = compile_and_link(k_txt_vert, k_txt_frag, "hologram label");
	if (!s_holo.bg_program || !s_holo.pt_program || !s_holo.bar_program || !s_holo.txt_program)
	{
		loading_hologram_gl_end();
		return 0;
	}

	s_holo.bar_track_tex = upload_rgba_z_texture(g_holo_bar_track_z, sizeof(g_holo_bar_track_z), HOLO_BAR_TEX_W, HOLO_BAR_TEX_H);
	s_holo.bar_fill_tex = upload_rgba_z_texture(g_holo_bar_fill_z, sizeof(g_holo_bar_fill_z), HOLO_BAR_TEX_W, HOLO_BAR_TEX_H);

	s_holo.bg_u_res = glGetUniformLocation(s_holo.bg_program, "uResolution");
	s_holo.bg_u_time = glGetUniformLocation(s_holo.bg_program, "uTime");
	s_holo.bg_u_fade = glGetUniformLocation(s_holo.bg_program, "uFade");

	s_holo.pt_u_proj = glGetUniformLocation(s_holo.pt_program, "uProj");
	s_holo.pt_u_view = glGetUniformLocation(s_holo.pt_program, "uView");
	s_holo.pt_u_model = glGetUniformLocation(s_holo.pt_program, "uModel");
	s_holo.pt_u_params = glGetUniformLocation(s_holo.pt_program, "uParams");
	s_holo.pt_u_depth = glGetUniformLocation(s_holo.pt_program, "uDepth");

	s_holo.bar_u_res = glGetUniformLocation(s_holo.bar_program, "uResolution");
	s_holo.bar_u_params = glGetUniformLocation(s_holo.bar_program, "uParams");
	s_holo.bar_u_track = glGetUniformLocation(s_holo.bar_program, "uTrackTex");
	s_holo.bar_u_fill = glGetUniformLocation(s_holo.bar_program, "uFillTex");

	s_holo.txt_u_tex = glGetUniformLocation(s_holo.txt_program, "uTex");
	s_holo.txt_u_texel = glGetUniformLocation(s_holo.txt_program, "uTexel");
	s_holo.txt_u_fade = glGetUniformLocation(s_holo.txt_program, "uFade");
	s_holo.txt_u_tint = glGetUniformLocation(s_holo.txt_program, "uTint");

	s_holo.particles = (struct loading_hologram_particle *)malloc((size_t)particle_count * sizeof(*particles));
	if (!s_holo.particles)
	{
		loading_hologram_gl_end();
		return 0;
	}
	memcpy(s_holo.particles, particles, (size_t)particle_count * sizeof(*particles));
	s_holo.particle_count = particle_count;
	s_holo.particle_cap = particle_count;

	glGenVertexArrays(1, &s_holo.fs_vao);
	glBindVertexArray(s_holo.fs_vao);
	glGenBuffers(1, &s_holo.fs_vbo);
	glBindBuffer(GL_ARRAY_BUFFER, s_holo.fs_vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(fs_verts), fs_verts, GL_STATIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (const void *)0);

	glGenVertexArrays(1, &s_holo.pt_vao);
	glBindVertexArray(s_holo.pt_vao);
	glGenBuffers(1, &s_holo.pt_vbo);
	glBindBuffer(GL_ARRAY_BUFFER, s_holo.pt_vbo);
	glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)particle_count * sizeof(*particles)), particles, GL_DYNAMIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(*particles), (const void *)offsetof(struct loading_hologram_particle, start_x));
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(*particles), (const void *)offsetof(struct loading_hologram_particle, target_x));
	glEnableVertexAttribArray(2);
	glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE, sizeof(*particles), (const void *)offsetof(struct loading_hologram_particle, swerve_x));
	glEnableVertexAttribArray(3);
	glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(*particles), (const void *)offsetof(struct loading_hologram_particle, meta));

	glGenVertexArrays(1, &s_holo.txt_vao);
	glBindVertexArray(s_holo.txt_vao);
	glGenBuffers(1, &s_holo.txt_vbo);
	glBindBuffer(GL_ARRAY_BUFFER, s_holo.txt_vbo);
	glBufferData(GL_ARRAY_BUFFER, sizeof(float) * 24, NULL, GL_DYNAMIC_DRAW);
	glEnableVertexAttribArray(0);
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, (const void *)0);
	glEnableVertexAttribArray(1);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(float) * 4, (const void *)(sizeof(float) * 2));

	glBindVertexArray(0);
	glBindBuffer(GL_ARRAY_BUFFER, 0);

	s_holo.cloud_radius = cloud_radius > 0.2f ? cloud_radius : 2.35f;
	s_holo.camera_mode = camera_mode;
	s_holo.bsp_count = 1;
	s_holo.last_window_width = 0.32f;
	s_holo.bsp_spin_base_sec = 0.0f;
	s_holo.last_assemble = 0.0f;
	s_holo.morph_active = 0;
	s_holo.morph_completed = 0;
	s_holo.ready = 1;

	loading_hologram_gl_set_labels(bottom_label, top_status);

#ifndef HALO_GLES
	xgpu_gl_end_external_pass();
#else
	xgpu_gl_state_invalidate();
#endif
	return 1;
}

void loading_hologram_gl_set_bsp_count(int bsp_count)
{
	if (!s_holo.ready)
		return;
	s_holo.bsp_count = (bsp_count > 1) ? bsp_count : 1;
}

void loading_hologram_gl_morph_to(
	struct loading_hologram_particle const *next_particles,
	long next_count,
	float next_radius,
	int next_camera_mode,
	float elapsed_sec,
	float morph_duration_sec)
{
	struct loading_hologram_particle *merged;
	long i;
	long old_count;
	float cur_asm;
	int was_ring;
	float c_sp, s_sp;
	float dur;

	if (!s_holo.ready || !next_particles || next_count <= 0)
		return;

	merged = (struct loading_hologram_particle *)malloc((size_t)next_count * sizeof(*merged));
	if (!merged)
		return;

	old_count = s_holo.particle_count;
	cur_asm = s_holo.last_assemble;
	if (cur_asm < 0.0f) cur_asm = 0.0f;
	if (cur_asm > 1.0f) cur_asm = 1.0f;

	was_ring = (s_holo.camera_mode == LOADING_HOLO_CAM_RING_CLOSEUP &&
		next_camera_mode == LOADING_HOLO_CAM_BSP) ? 1 : 0;
	c_sp = cosf(s_holo.last_render_spin);
	s_sp = sinf(s_holo.last_render_spin);

	for (i = 0; i < next_count; ++i)
	{
		struct loading_hologram_particle const *dst = &next_particles[i];
		struct loading_hologram_particle *out = &merged[i];
		*out = *dst;

		if (s_holo.particles && old_count > 0)
		{
			struct loading_hologram_particle const *src = &s_holo.particles[i % old_count];
			float px, py, pz;

			if (src->meta < 0.0f && dst->meta < 0.0f)
			{
				px = dst->start_x;
				py = dst->start_y;
				pz = dst->start_z;
			}
			else if (src->meta < 0.0f)
			{
				px = src->target_x;
				py = src->target_y;
				pz = src->target_z;
			}
			else
			{
				float w_win = s_holo.last_window_width;
				float t;
				float lax, lay, laz, lbx, lby, lbz;
				if (w_win < 0.06f || w_win > 0.36f) w_win = 0.32f;
				t = (cur_asm - src->wait * (1.0f - w_win)) / w_win;
				if (t < 0.0f) t = 0.0f;
				if (t > 1.0f) t = 1.0f;
				t = t * t * (3.0f - 2.0f * t);
				lax = src->start_x + (src->swerve_x - src->start_x) * t;
				lay = src->start_y + (src->swerve_y - src->start_y) * t;
				laz = src->start_z + (src->swerve_z - src->start_z) * t;
				lbx = src->swerve_x + (src->target_x - src->swerve_x) * t;
				lby = src->swerve_y + (src->target_y - src->swerve_y) * t;
				lbz = src->swerve_z + (src->target_z - src->swerve_z) * t;
				px = lax + (lbx - lax) * t;
				py = lay + (lby - lay) * t;
				pz = laz + (lbz - laz) * t;
			}
			if (was_ring)
			{
				float wx = c_sp * px - s_sp * pz;
				float wz = s_sp * px + c_sp * pz;
				px = wx;
				pz = wz;
			}
			out->start_x = px;
			out->start_y = py;
			out->start_z = pz;

			if (dst->meta >= 0.0f)
			{
				float mx = 0.5f * (px + dst->target_x);
				float my = 0.5f * (py + dst->target_y);
				float mz = 0.5f * (pz + dst->target_z);
				out->swerve_x = mx - (dst->target_z - pz) * 0.42f;
				out->swerve_y = my + 0.35f;
				out->swerve_z = mz + (dst->target_x - px) * 0.42f;
			}
		}
	}

	free(s_holo.particles);
	s_holo.particles = merged;
	s_holo.particle_count = next_count;
	s_holo.particle_cap = next_count;
	dur = morph_duration_sec > 0.25f ? morph_duration_sec : 1.15f;
	if (was_ring)
	{
		s_holo.ring_dive_active = 1;
		s_holo.ring_dive_start_sec = elapsed_sec;
		s_holo.ring_dive_dur_sec = dur;
		s_holo.ring_dive_start_radius = s_holo.cloud_radius;
		s_holo.morph_start_sec = elapsed_sec + dur * 0.36f;
		s_holo.morph_dur_sec = dur * 0.64f;
		s_holo.bsp_spin_base_sec = elapsed_sec + dur * 0.44f;
	}
	else
	{
		s_holo.ring_dive_active = 0;
		s_holo.morph_start_sec = elapsed_sec;
		s_holo.morph_dur_sec = dur;
		s_holo.bsp_spin_base_sec = 0.0f;
	}
	s_holo.cloud_radius = next_radius > 0.2f ? next_radius : 2.35f;
	s_holo.camera_mode = next_camera_mode;
	s_holo.morph_active = 1;
	s_holo.morph_completed = 0;
	s_holo.last_assemble = 0.0f;

	glBindBuffer(GL_ARRAY_BUFFER, s_holo.pt_vbo);
	glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)next_count * sizeof(*merged)), merged, GL_DYNAMIC_DRAW);
	glBindBuffer(GL_ARRAY_BUFFER, 0);
}

static void draw_text_quad(
	GLuint tex,
	int tex_w,
	int tex_h,
	int screen_w,
	int screen_h,
	float x0_uv,
	float y0_uv,
	float uv_w,
	float uv_h,
	float fade,
	float r_tint,
	float g_tint,
	float b_tint,
	float intensity)
{
	float x0_ndc, x1_ndc, y0_ndc, y1_ndc;
	float verts[24];

	if (!tex || !s_holo.txt_vao || tex_w <= 0 || tex_h <= 0)
		return;

	x0_ndc = x0_uv * 2.0f - 1.0f;
	x1_ndc = (x0_uv + uv_w) * 2.0f - 1.0f;
	y0_ndc = y0_uv * 2.0f - 1.0f;
	y1_ndc = (y0_uv + uv_h) * 2.0f - 1.0f;

	verts[0] = x0_ndc; verts[1] = y0_ndc; verts[2] = 0.0f; verts[3] = 1.0f;
	verts[4] = x1_ndc; verts[5] = y0_ndc; verts[6] = 1.0f; verts[7] = 1.0f;
	verts[8] = x1_ndc; verts[9] = y1_ndc; verts[10] = 1.0f; verts[11] = 0.0f;
	verts[12] = x0_ndc; verts[13] = y0_ndc; verts[14] = 0.0f; verts[15] = 1.0f;
	verts[16] = x1_ndc; verts[17] = y1_ndc; verts[18] = 1.0f; verts[19] = 0.0f;
	verts[20] = x0_ndc; verts[21] = y1_ndc; verts[22] = 0.0f; verts[23] = 0.0f;

	glUseProgram(s_holo.txt_program);
	glActiveTexture(GL_TEXTURE0);
	glBindSampler(0, 0);
	glBindTexture(GL_TEXTURE_2D, tex);
	glUniform1i(s_holo.txt_u_tex, 0);
	glUniform2f(s_holo.txt_u_texel, 1.0f / (float)tex_w, 1.0f / (float)tex_h);
	glUniform1f(s_holo.txt_u_fade, fade);
	{
		float tint[4];
		tint[0] = r_tint;
		tint[1] = g_tint;
		tint[2] = b_tint;
		tint[3] = intensity;
		glUniform4fv(s_holo.txt_u_tint, 1, tint);
	}
	glBindVertexArray(s_holo.txt_vao);
	glBindBuffer(GL_ARRAY_BUFFER, s_holo.txt_vbo);
	glBufferSubData(GL_ARRAY_BUFFER, 0, sizeof(verts), verts);
	glDrawArrays(GL_TRIANGLES, 0, 6);
	(void)screen_w;
	(void)screen_h;
}

void loading_hologram_gl_render(
	float elapsed_sec,
	float total_sec,
	float progress_0_to_1,
	int continuous_mode,
	float fade_override)
{
	int width = 0, height = 0;
	float aspect, fade, assemble, spin;
	float proj[16], view[16], model[16];
	float eye[3], center[3], up[3];
	float params[4], depth_u[4], bar_params[4];
	float ring_blend = 0.0f;
	float point_base = 27.0f;
	float half_depth = 1.6f;

	if (!s_holo.ready)
		return;

	platform_video_drawable_size(&width, &height);
	if (width <= 0 || height <= 0)
		return;
	aspect = (float)width / (float)height;

	if (s_holo.bot_dirty)
	{
		update_label_texture(s_holo.pending_bot_text, 96, 0, s_holo.bot_text, sizeof(s_holo.bot_text),
			&s_holo.bot_tex, &s_holo.bot_w, &s_holo.bot_h);
		s_holo.bot_dirty = 0;
	}
	if (s_holo.top_dirty)
	{
		update_label_texture(s_holo.pending_top_text, 52, 1, s_holo.top_text, sizeof(s_holo.top_text),
			&s_holo.top_tex, &s_holo.top_w, &s_holo.top_h);
		s_holo.top_dirty = 0;
	}

	if (total_sec < 1.0f) total_sec = 1.0f;
	if (fade_override >= 0.0f)
	{
		fade = fade_override;
	}
	else if (continuous_mode)
	{
		fade = elapsed_sec / 0.45f;
		if (fade > 1.0f) fade = 1.0f;
	}
	else
	{
		float fade_in = elapsed_sec / 0.35f;
		float fade_out = (total_sec - elapsed_sec) / 0.40f;
		if (fade_in > 1.0f) fade_in = 1.0f;
		if (fade_out > 1.0f) fade_out = 1.0f;
		fade = fade_in < fade_out ? fade_in : fade_out;
	}
	if (fade < 0.0f) fade = 0.0f;
	if (fade > 1.0f) fade = 1.0f;

	/* Assembly curve (or active morph curve) */
	if (s_holo.morph_active)
	{
		assemble = (elapsed_sec - s_holo.morph_start_sec) / s_holo.morph_dur_sec;
		if (assemble >= 1.0f && !s_holo.ring_dive_active)
		{
			s_holo.morph_active = 0;
			s_holo.morph_completed = 1;
		}
	}
	else if (s_holo.morph_completed)
	{
		assemble = 1.0f;
	}
	else if (continuous_mode)
	{
		if (s_holo.camera_mode == LOADING_HOLO_CAM_RING_CLOSEUP)
			assemble = elapsed_sec / 3.8f;
		else
			assemble = elapsed_sec / ((total_sec > 1.0f ? total_sec : 4.0f) * 0.85f);
	}
	else
	{
		assemble = elapsed_sec / (total_sec * 0.85f);
	}
	if (assemble < 0.0f) assemble = 0.0f;
	if (assemble > 1.0f) assemble = 1.0f;
	s_holo.last_assemble = assemble;

	if (s_holo.ring_dive_active)
	{
		float u = (elapsed_sec - s_holo.ring_dive_start_sec) /
			(s_holo.ring_dive_dur_sec > 0.01f ? s_holo.ring_dive_dur_sec : 1.70f);
		if (u < 0.0f) u = 0.0f;
		if (u >= 1.0f)
		{
			s_holo.ring_dive_active = 0;
		}
		else
		{
			float r = s_holo.ring_dive_start_radius > 0.5f ? s_holo.ring_dive_start_radius : 10.50f;
			float bsp_dist = s_holo.cloud_radius * 2.55f + 0.55f;
			float r_eye0[3], r_cen0[3], r_up0[3];
			float dive_eye[3], dive_cen[3], dive_up[3];
			float b_eye[3], b_cen[3], b_up[3];
			float fov_deg;

			r_eye0[0] = r * 0.24f;  r_eye0[1] = r * 0.16f;  r_eye0[2] = r * 0.94f;
			r_cen0[0] = -r * 0.36f; r_cen0[1] = -r * 0.06f; r_cen0[2] = r * 0.38f;
			r_up0[0]  = -0.12f;     r_up0[1]  = 0.99f;      r_up0[2]  = 0.0f;

			dive_eye[0] = -r * 0.28f; dive_eye[1] = r * 0.05f;  dive_eye[2] = r * 0.66f;
			dive_cen[0] = -r * 0.54f; dive_cen[1] = -r * 0.14f; dive_cen[2] = r * 0.78f;
			dive_up[0]  = -0.06f;     dive_up[1]  = 1.0f;       dive_up[2]  = 0.0f;

			b_eye[0] = 0.0f; b_eye[1] = bsp_dist * 0.44f;         b_eye[2] = bsp_dist;
			b_cen[0] = 0.0f; b_cen[1] = -s_holo.cloud_radius * 0.14f; b_cen[2] = 0.0f;
			b_up[0]  = 0.0f; b_up[1]  = 1.0f;                     b_up[2]  = 0.0f;

			if (u < 0.44f)
			{
				float d = u / 0.44f;
				int k;
				d = d * d * (3.0f - 2.0f * d);
				for (k = 0; k < 3; ++k)
				{
					eye[k]    = r_eye0[k] + (dive_eye[k] - r_eye0[k]) * d;
					center[k] = r_cen0[k] + (dive_cen[k] - r_cen0[k]) * d;
					up[k]     = r_up0[k]  + (dive_up[k]  - r_up0[k])  * d;
				}
				fov_deg = 48.0f + 10.0f * d;
				spin = d * 0.06f;
				ring_blend = 1.0f;
				point_base = 26.0f - 2.0f * d;
				half_depth = r * 0.70f;
				mat4_perspective(fov_deg, aspect, 0.2f, 160.0f, proj);
			}
			else
			{
				float m = (u - 0.44f) / 0.56f;
				float rot_t = elapsed_sec / total_sec;
				float bsp_spin;
				int k;
				m = m * m * (3.0f - 2.0f * m);
				if (rot_t < 0.0f) rot_t = 0.0f;
				if (rot_t > 1.0f) rot_t = 1.0f;
				bsp_spin = continuous_mode ? ((elapsed_sec - s_holo.bsp_spin_base_sec) * 0.50f) : (rot_t * (2.0f * (float)M_PI));
				for (k = 0; k < 3; ++k)
				{
					eye[k]    = dive_eye[k] + (b_eye[k] - dive_eye[k]) * m;
					center[k] = dive_cen[k] + (b_cen[k] - dive_cen[k]) * m;
					up[k]     = dive_up[k]  + (b_up[k]  - dive_up[k])  * m;
				}
				fov_deg = 58.0f + (42.0f - 58.0f) * m;
				spin = (1.0f - m) * 0.06f + m * bsp_spin;
				ring_blend = 1.0f - m;
				point_base = 24.0f + 3.0f * m;
				half_depth = (r * 0.70f) * (1.0f - m) + (s_holo.cloud_radius * 0.70f) * m;
				mat4_perspective(fov_deg, aspect, 0.12f, 140.0f, proj);
			}

			mat4_look_at(eye, center, up, view);
			mat4_turn_y(spin, model);
			s_holo.last_render_spin = spin;
		}
	}

	if (!s_holo.ring_dive_active && s_holo.camera_mode == LOADING_HOLO_CAM_RING_CLOSEUP)
	{
		/* Giant Halo Ring close-up: showcase outer patterned hull + curving inner mountains & oceans. */
		float r = s_holo.cloud_radius;
		float glide = elapsed_sec * 0.22f;
		spin = glide;
		s_holo.last_render_spin = spin;

		eye[0] = r * 0.24f;
		eye[1] = r * 0.16f;
		eye[2] = r * 0.94f;
		center[0] = -r * 0.36f;
		center[1] = -r * 0.06f;
		center[2] = r * 0.38f;
		up[0] = -0.12f;
		up[1] = 0.99f;
		up[2] = 0.0f;

		ring_blend = 1.0f;
		point_base = 35.0f;
		half_depth = r * 0.70f;
		mat4_perspective(48.0f, aspect, 0.2f, 160.0f, proj);
		mat4_look_at(eye, center, up, view);
		mat4_turn_y(spin, model);
	}
	else if (!s_holo.ring_dive_active)
	{
		/* Strict single-direction full rotation (never reverses/spins back at the end). */
		float dist = s_holo.cloud_radius * 2.55f + 0.55f;
		if (continuous_mode)
		{
			spin = (elapsed_sec - s_holo.bsp_spin_base_sec) * 0.50f;
		}
		else
		{
			float rot_t = elapsed_sec / total_sec;
			if (rot_t < 0.0f) rot_t = 0.0f;
			if (rot_t > 1.0f) rot_t = 1.0f;
			spin = rot_t * (2.0f * (float)M_PI);
		}
		s_holo.last_render_spin = spin;

		eye[0] = 0.0f;
		eye[1] = dist * 0.44f;
		eye[2] = dist;
		center[0] = 0.0f;
		center[1] = -s_holo.cloud_radius * 0.14f;
		center[2] = 0.0f;
		up[0] = 0.0f;
		up[1] = 1.0f;
		up[2] = 0.0f;

		ring_blend = 0.0f;
		point_base = 27.0f;
		half_depth = s_holo.cloud_radius * 0.70f;
		mat4_perspective(42.0f, aspect, 0.1f, 100.0f, proj);
		mat4_look_at(eye, center, up, view);
		mat4_turn_y(spin, model);
	}

	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glViewport(0, 0, width, height);
	glDisable(GL_SCISSOR_TEST);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_STENCIL_TEST);
	glDisable(GL_CULL_FACE);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
#ifndef HALO_GLES
	glClipControl(GL_LOWER_LEFT, GL_NEGATIVE_ONE_TO_ONE);
	glEnable(GL_PROGRAM_POINT_SIZE);
#endif
	glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
	glClear(GL_COLOR_BUFFER_BIT);

	/* Pass 1: Holographic grid backdrop */
	glDisable(GL_BLEND);
	glUseProgram(s_holo.bg_program);
	glUniform2f(s_holo.bg_u_res, (float)width, (float)height);
	glUniform1f(s_holo.bg_u_time, elapsed_sec);
	glUniform1f(s_holo.bg_u_fade, fade);
	glBindVertexArray(s_holo.fs_vao);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	/* Pass 2: 3D dot-matrix particle cloud */
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE);
	glUseProgram(s_holo.pt_program);
	glUniform4fv(s_holo.pt_u_proj, 4, proj);
	glUniform4fv(s_holo.pt_u_view, 4, view);
	glUniform4fv(s_holo.pt_u_model, 4, model);
	params[0] = assemble;
	params[1] = elapsed_sec;
	params[2] = point_base * ((float)height / 1080.0f);
	params[3] = fade;
	glUniform4fv(s_holo.pt_u_params, 1, params);
	{
		float win_w = 0.32f;
		if (s_holo.camera_mode == LOADING_HOLO_CAM_BSP && s_holo.bsp_count > 1)
		{
			win_w = 0.90f / (float)s_holo.bsp_count;
			if (win_w < 0.08f) win_w = 0.08f;
			if (win_w > 0.28f) win_w = 0.28f;
		}
		s_holo.last_window_width = win_w;
		depth_u[0] = half_depth;
		depth_u[1] = ring_blend;
		depth_u[2] = s_holo.morph_active ? 1.0f : 0.0f;
		depth_u[3] = win_w;
	}
	glUniform4fv(s_holo.pt_u_depth, 1, depth_u);
	glBindVertexArray(s_holo.pt_vao);
	glDrawArrays(GL_POINTS, 0, (GLsizei)s_holo.particle_count);

	/* Pass 3A: Halo CE stepped beveled blue loading bar */
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glUseProgram(s_holo.bar_program);
	glUniform2f(s_holo.bar_u_res, (float)width, (float)height);
	bar_params[0] = progress_0_to_1;
	bar_params[1] = elapsed_sec;
	bar_params[2] = fade;
	bar_params[3] = 0.0f;
	glUniform4fv(s_holo.bar_u_params, 1, bar_params);
	glActiveTexture(GL_TEXTURE0);
	glBindSampler(0, 0);
	glBindTexture(GL_TEXTURE_2D, s_holo.bar_track_tex);
	glUniform1i(s_holo.bar_u_track, 0);
	glActiveTexture(GL_TEXTURE1);
	glBindSampler(1, 0);
	glBindTexture(GL_TEXTURE_2D, s_holo.bar_fill_tex);
	glUniform1i(s_holo.bar_u_fill, 1);
	glActiveTexture(GL_TEXTURE0);
	glBindVertexArray(s_holo.fs_vao);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	/* Pass 3B: Large Halo CE bottom title aligned flush with raised bar shelf */
	if (s_holo.bot_tex && s_holo.bot_w > 0 && s_holo.bot_h > 0)
	{
		float y_text_bot = 0.096f; /* 0.014 gap above yLow (0.082) */
		float target_h_uv = 0.062f; /* yTextBot + 0.062 == 0.158 == yHigh */
		float quad_h_px = target_h_uv * (float)height;
		float quad_w_px = quad_h_px * ((float)s_holo.bot_w / (float)s_holo.bot_h);
		float max_w_px = 0.76f * (float)width;
		float uv_w, uv_h, x0_uv, y0_uv;

		if (quad_w_px > max_w_px && quad_w_px > 1.0f)
		{
			float s = max_w_px / quad_w_px;
			quad_w_px *= s;
			quad_h_px *= s;
		}
		uv_w = quad_w_px / (float)width;
		uv_h = quad_h_px / (float)height;
		x0_uv = 0.788f - uv_w;
		if (x0_uv < 0.025f)
			x0_uv = 0.025f;
		y0_uv = y_text_bot + (target_h_uv - uv_h) * 0.5f;
		draw_text_quad(s_holo.bot_tex, s_holo.bot_w, s_holo.bot_h, width, height,
			x0_uv, y0_uv, uv_w, uv_h, fade, 1.0f, 1.0f, 1.0f, 1.08f);
	}

	/* Pass 3C: Optional centered top Halo CE status line (download / indexing / skip cue) */
	if (s_holo.top_tex && s_holo.top_w > 0 && s_holo.top_h > 0)
	{
		float target_h_uv = 0.032f;
		float quad_h_px = target_h_uv * (float)height;
		float quad_w_px = quad_h_px * ((float)s_holo.top_w / (float)s_holo.top_h);
		float max_w_px = 0.90f * (float)width;
		float uv_w, uv_h, x0_uv, y0_uv;

		if (quad_w_px > max_w_px && quad_w_px > 1.0f)
		{
			float s = max_w_px / quad_w_px;
			quad_w_px *= s;
			quad_h_px *= s;
		}
		uv_w = quad_w_px / (float)width;
		uv_h = quad_h_px / (float)height;
		x0_uv = 0.5f - uv_w * 0.5f;
		y0_uv = 0.916f;
		draw_text_quad(s_holo.top_tex, s_holo.top_w, s_holo.top_h, width, height,
			x0_uv, y0_uv, uv_w, uv_h, fade, 0.92f, 0.98f, 1.0f, 1.02f);
	}

	glDisable(GL_BLEND);
	glBindVertexArray(0);
	glUseProgram(0);
#ifndef HALO_GLES
	glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE);
#endif
}

int loading_hologram_gl_is_ready(void)
{
	return s_holo.ready;
}

void loading_hologram_gl_end(void)
{
	if (xgpu_gl_ready())
	{
		if (s_holo.bar_track_tex)
		{
			xgpu_gl_texture_deleted(s_holo.bar_track_tex);
			glDeleteTextures(1, &s_holo.bar_track_tex);
		}
		if (s_holo.bar_fill_tex)
		{
			xgpu_gl_texture_deleted(s_holo.bar_fill_tex);
			glDeleteTextures(1, &s_holo.bar_fill_tex);
		}
		if (s_holo.bot_tex)
		{
			xgpu_gl_texture_deleted(s_holo.bot_tex);
			glDeleteTextures(1, &s_holo.bot_tex);
		}
		if (s_holo.top_tex)
		{
			xgpu_gl_texture_deleted(s_holo.top_tex);
			glDeleteTextures(1, &s_holo.top_tex);
		}
		if (s_holo.txt_vbo) glDeleteBuffers(1, &s_holo.txt_vbo);
		if (s_holo.txt_vao) glDeleteVertexArrays(1, &s_holo.txt_vao);
		if (s_holo.pt_vbo) glDeleteBuffers(1, &s_holo.pt_vbo);
		if (s_holo.pt_vao) glDeleteVertexArrays(1, &s_holo.pt_vao);
		if (s_holo.fs_vbo) glDeleteBuffers(1, &s_holo.fs_vbo);
		if (s_holo.fs_vao) glDeleteVertexArrays(1, &s_holo.fs_vao);
		if (s_holo.txt_program) glDeleteProgram(s_holo.txt_program);
		if (s_holo.bar_program) glDeleteProgram(s_holo.bar_program);
		if (s_holo.pt_program) glDeleteProgram(s_holo.pt_program);
		if (s_holo.bg_program) glDeleteProgram(s_holo.bg_program);
#ifndef HALO_GLES
		glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE);
		xgpu_gl_end_external_pass();
#else
		glBindVertexArray(0);
		xgpu_gl_state_invalidate();
#endif
	}
	free(s_holo.particles);
	memset(&s_holo, 0, sizeof(s_holo));
}
