#include "renderer.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "CHECK failed at line %d: %s\n", __LINE__, #cond); \
            abort();                                                         \
        }                                                                    \
    } while (0)

static void* null_gl_loader(const char* name) {
    (void)name;
    return NULL;
}

static void verify_all_31_symbols_linked(void) {
    const char* (*volatile f01)(void) = rn_last_error;
    rn_ctx* (*volatile f02)(const rn_config*) = rn_create;
    void (*volatile f03)(rn_ctx*) = rn_destroy;
    void (*volatile f04)(rn_ctx*, int32_t, int32_t) = rn_resize;
    void (*volatile f05)(rn_ctx*, const rn_options*) = rn_set_options;
    void (*volatile f06)(rn_ctx*, const rn_block_style*, size_t) = rn_set_blocks;
    void (*volatile f07)(rn_ctx*, rn_tex, const uint8_t[256]) = rn_set_font;
    rn_tex (*volatile f08)(rn_ctx*, const uint8_t*, int32_t, int32_t, bool) = rn_tex_create;
    bool (*volatile f09)(rn_ctx*, rn_tex, int32_t, int32_t, int32_t, int32_t, const uint8_t*) = rn_tex_patch;
    void (*volatile f10)(rn_ctx*, rn_tex) = rn_tex_free;
    bool (*volatile f11)(rn_ctx*, uint8_t*, int32_t, int32_t) = rn_screenshot;
    bool (*volatile f12)(const rn_block_style*, const rn_chunk_view*, bool, bool, rn_mesh*) = rn_build_chunk;
    void (*volatile f13)(rn_mesh*) = rn_free_mesh;
    bool (*volatile f14)(rn_ctx*, int32_t, int32_t, const rn_mesh*) = rn_upload_chunk;
    void (*volatile f15)(rn_ctx*, int32_t, int32_t) = rn_drop_chunk;
    void (*volatile f16)(rn_ctx*) = rn_clear_chunks;
    void (*volatile f17)(rn_ctx*, const rn_camera*, const rn_sky_env*) = rn_frame_begin;
    void (*volatile f18)(rn_ctx*, rn_tex, rn_tex, rn_tex) = rn_draw_sky;
    void (*volatile f19)(rn_ctx*, rn_tex) = rn_draw_world;
    void (*volatile f20)(rn_ctx*, rn_tex, rn_tex, const rn_weather_view*) = rn_draw_weather;
    void (*volatile f21)(rn_ctx*, const rn_aabb*, rn_tex, int32_t) = rn_draw_selection;
    void (*volatile f22)(rn_ctx*, rn_tex, const rn_box*, size_t) = rn_draw_boxes;
    void (*volatile f23)(rn_ctx*, rn_tex, rn_tex, rn_tex, const rn_hand_state*) = rn_draw_hand;
    void (*volatile f24)(rn_ctx*, float) = rn_ui_begin;
    void (*volatile f25)(rn_ctx*, rn_tex, const rn_rect*) = rn_ui_rect;
    void (*volatile f26)(rn_ctx*, rn_tex, uint8_t, uint8_t, float, float, float) = rn_ui_block;
    void (*volatile f27)(rn_ctx*, float, float, const char*, uint32_t, bool) = rn_ui_text;
    void (*volatile f28)(rn_ctx*) = rn_ui_end;
    int32_t (*volatile f29)(const rn_ctx*, const char*) = rn_text_width;
    void (*volatile f30)(rn_ctx*) = rn_frame_end;
    void (*volatile f31)(const rn_ctx*, rn_frame_stats*) = rn_stats;

    CHECK(f01 != NULL);
    CHECK(f02 != NULL);
    CHECK(f03 != NULL);
    CHECK(f04 != NULL);
    CHECK(f05 != NULL);
    CHECK(f06 != NULL);
    CHECK(f07 != NULL);
    CHECK(f08 != NULL);
    CHECK(f09 != NULL);
    CHECK(f10 != NULL);
    CHECK(f11 != NULL);
    CHECK(f12 != NULL);
    CHECK(f13 != NULL);
    CHECK(f14 != NULL);
    CHECK(f15 != NULL);
    CHECK(f16 != NULL);
    CHECK(f17 != NULL);
    CHECK(f18 != NULL);
    CHECK(f19 != NULL);
    CHECK(f20 != NULL);
    CHECK(f21 != NULL);
    CHECK(f22 != NULL);
    CHECK(f23 != NULL);
    CHECK(f24 != NULL);
    CHECK(f25 != NULL);
    CHECK(f26 != NULL);
    CHECK(f27 != NULL);
    CHECK(f28 != NULL);
    CHECK(f29 != NULL);
    CHECK(f30 != NULL);
    CHECK(f31 != NULL);
}

static void verify_create_error_paths(void) {
    rn_ctx* ctx = rn_create(NULL);
    CHECK(ctx == NULL);
    CHECK(rn_last_error() != NULL && strlen(rn_last_error()) > 0);

    rn_config cfg_no_proc;
    memset(&cfg_no_proc, 0, sizeof(cfg_no_proc));
    cfg_no_proc.width = -10;
    cfg_no_proc.height = 0;
    ctx = rn_create(&cfg_no_proc);
    CHECK(ctx == NULL);
    CHECK(rn_last_error() != NULL && strlen(rn_last_error()) > 0);

    rn_config cfg_null_sym;
    memset(&cfg_null_sym, 0, sizeof(cfg_null_sym));
    cfg_null_sym.gl_proc = null_gl_loader;
    cfg_null_sym.width = 640;
    cfg_null_sym.height = 480;
    ctx = rn_create(&cfg_null_sym);
    CHECK(ctx == NULL);
    CHECK(rn_last_error() != NULL && strlen(rn_last_error()) > 0);
}

static void fuzz_null_and_oob_calls(void) {
    rn_options opt = {true, false, 90.0f, 16.0f, 64.0f, 0.5f};
    rn_block_style styles[2];
    uint8_t widths[256];
    uint8_t px[4] = {255, 255, 255, 255};
    rn_mesh mesh;
    rn_camera cam;
    rn_sky_env env;
    rn_weather_view weather;
    rn_aabb aabb = {-1.0f, -1.0f, -1.0f, 2.0f, 2.0f, 2.0f};
    rn_box box;
    rn_hand_state hand;
    rn_rect rect = {0.0f, 0.0f, 10.0f, 10.0f, 0.0f, 0.0f, 1.0f, 1.0f, 0xFFFFFFFFu};
    rn_frame_stats stats;

    memset(styles, 0, sizeof(styles));
    memset(widths, 6, sizeof(widths));
    memset(&mesh, 0, sizeof(mesh));
    memset(&cam, 0, sizeof(cam));
    memset(&env, 0, sizeof(env));
    memset(&weather, 0, sizeof(weather));
    memset(&box, 0, sizeof(box));
    memset(&hand, 0, sizeof(hand));
    memset(&stats, 0xA5, sizeof(stats));

    rn_destroy(NULL);
    rn_resize(NULL, -100, -200);
    rn_resize(NULL, 0, 0);
    rn_set_options(NULL, NULL);
    rn_set_options(NULL, &opt);
    rn_set_blocks(NULL, NULL, 0);
    rn_set_blocks(NULL, styles, 9999);
    rn_set_font(NULL, 0, NULL);
    rn_set_font(NULL, 42, widths);

    CHECK(rn_tex_create(NULL, NULL, -1, -1, false) == 0);
    CHECK(strlen(rn_last_error()) > 0);
    CHECK(rn_tex_create(NULL, px, 0, 1, true) == 0);
    CHECK(!rn_tex_patch(NULL, 0, -1, -1, 0, 0, NULL));
    CHECK(strlen(rn_last_error()) > 0);
    rn_tex_free(NULL, 0);
    rn_tex_free(NULL, 999);
    CHECK(!rn_screenshot(NULL, NULL, -4, 0));
    CHECK(strlen(rn_last_error()) > 0);

    CHECK(!rn_build_chunk(NULL, NULL, false, false, NULL));
    CHECK(strlen(rn_last_error()) > 0);
    CHECK(!rn_build_chunk(styles, NULL, true, true, &mesh));
    rn_free_mesh(NULL);
    rn_free_mesh(&mesh);

    CHECK(!rn_upload_chunk(NULL, -5, 5, NULL));
    CHECK(strlen(rn_last_error()) > 0);
    rn_drop_chunk(NULL, -999, 999);
    rn_clear_chunks(NULL);

    rn_frame_begin(NULL, NULL, NULL);
    rn_frame_begin(NULL, &cam, &env);
    rn_draw_sky(NULL, 0, 0, 0);
    rn_draw_world(NULL, 0);
    rn_draw_weather(NULL, 0, 0, NULL);
    rn_draw_weather(NULL, 0, 0, &weather);
    rn_draw_selection(NULL, NULL, 0, -10);
    rn_draw_selection(NULL, &aabb, 0, 99);
    rn_draw_boxes(NULL, 0, NULL, 0);
    rn_draw_boxes(NULL, 0, &box, 1);
    rn_draw_hand(NULL, 0, 0, 0, NULL);
    rn_draw_hand(NULL, 0, 0, 0, &hand);

    rn_ui_begin(NULL, -2.0f);
    rn_ui_rect(NULL, 0, NULL);
    rn_ui_rect(NULL, 0, &rect);
    rn_ui_block(NULL, 0, 255, 15, -1.0f, -1.0f, 0.0f);
    rn_ui_text(NULL, 0.0f, 0.0f, NULL, 0, false);
    rn_ui_text(NULL, 0.0f, 0.0f, "Beta 1.7.3", 0xFFFFFFFFu, true);
    rn_ui_end(NULL);

    CHECK(rn_text_width(NULL, NULL) == 0);
    CHECK(rn_text_width(NULL, "hello") == 0);
    rn_frame_end(NULL);
    rn_stats(NULL, NULL);
    rn_stats(NULL, &stats);
}

int main(void) {
    verify_all_31_symbols_linked();
    verify_create_error_paths();
    fuzz_null_and_oob_calls();
    printf("test_c_abi: all 31 ABI symbols & fuzz checks passed.\n");
    return 0;
}
