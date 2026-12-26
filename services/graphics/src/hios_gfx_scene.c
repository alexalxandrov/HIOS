/* HIOS fixed-capacity window scene model. SPDX-License-Identifier: MIT. */
#include "hios_gfx_scene.h"

#include <limits.h>
#include <string.h>

#define HIOS_GFX_SCENE_TOKEN_GENERATION_MAX UINT32_C(0x7fffffff)
#define HIOS_GFX_SCENE_LAYER_TAG UINT32_C(0x80000000)

static int ranges_overlap(
    const void *a_ptr, size_t a_bytes, const void *b_ptr, size_t b_bytes)
{
    const uintptr_t a = (uintptr_t)a_ptr;
    const uintptr_t b = (uintptr_t)b_ptr;
    if (a_bytes > UINTPTR_MAX - a || b_bytes > UINTPTR_MAX - b) return 1;
    return a < b + b_bytes && b < a + a_bytes;
}

static int scene_valid(const hios_gfx_scene_t *scene)
{
    return scene != NULL && scene->magic == HIOS_GFX_SCENE_MAGIC &&
        scene->compositor != NULL && scene->damage != NULL &&
        scene->compositor->target != NULL &&
        scene->compositor->layer_count <= HIOS_GFX_MAX_LAYERS &&
        scene->damage->magic == HIOS_GFX_DAMAGE_MAGIC &&
        scene->damage->width == scene->compositor->target->width &&
        scene->damage->height == scene->compositor->target->height;
}

static uint64_t make_window_token(uint32_t generation, uint32_t slot)
{
    return ((uint64_t)generation << 32) | (uint64_t)(slot + 1u);
}

static int split_window_token(
    uint64_t token, uint32_t *generation_out, uint32_t *slot_out)
{
    const uint32_t encoded_slot = (uint32_t)token;
    const uint32_t generation = (uint32_t)(token >> 32);
    if (token == 0u || encoded_slot == 0u ||
        encoded_slot > HIOS_GFX_SCENE_MAX_WINDOWS ||
        generation == 0u || generation > HIOS_GFX_SCENE_TOKEN_GENERATION_MAX ||
        generation_out == NULL || slot_out == NULL)
        return 0;
    *generation_out = generation;
    *slot_out = encoded_slot - 1u;
    return 1;
}

static hios_gfx_status_t find_window_mutable(
    hios_gfx_scene_t *scene, hios_gfx_window_t token,
    uint32_t *slot_out, hios_gfx_scene_window_slot_t **window_out)
{
    uint32_t generation, slot;
    if (!split_window_token(token, &generation, &slot))
        return HIOS_GFX_NOT_FOUND;
    hios_gfx_scene_window_slot_t *window = &scene->windows[slot];
    if (!window->active || window->generation != generation)
        return HIOS_GFX_NOT_FOUND;
    if (slot_out != NULL) *slot_out = slot;
    if (window_out != NULL) *window_out = window;
    return HIOS_GFX_OK;
}

static hios_gfx_status_t find_window_const(
    const hios_gfx_scene_t *scene, hios_gfx_window_t token,
    const hios_gfx_scene_window_slot_t **window_out)
{
    uint32_t generation, slot;
    if (!split_window_token(token, &generation, &slot))
        return HIOS_GFX_NOT_FOUND;
    const hios_gfx_scene_window_slot_t *window = &scene->windows[slot];
    if (!window->active || window->generation != generation)
        return HIOS_GFX_NOT_FOUND;
    *window_out = window;
    return HIOS_GFX_OK;
}

static int decode_title_utf8(
    const char *title, size_t length,
    uint32_t codepoints[HIOS_GFX_SCENE_TITLE_BYTES], size_t *count_out)
{
    if ((length != 0u && title == NULL) ||
        length >= HIOS_GFX_SCENE_TITLE_BYTES || count_out == NULL)
        return 0;
    size_t input = 0u, count = 0u;
    while (input < length) {
        const uint8_t first = (uint8_t)title[input];
        uint32_t codepoint;
        size_t sequence_length;
        if (first <= 0x7fu) {
            codepoint = first;
            sequence_length = 1u;
        } else if (first >= 0xc2u && first <= 0xdfu) {
            codepoint = (uint32_t)(first & 0x1fu);
            sequence_length = 2u;
        } else if (first >= 0xe0u && first <= 0xefu) {
            codepoint = (uint32_t)(first & 0x0fu);
            sequence_length = 3u;
        } else if (first >= 0xf0u && first <= 0xf4u) {
            codepoint = (uint32_t)(first & 0x07u);
            sequence_length = 4u;
        } else {
            return 0;
        }
        if (sequence_length > length - input) return 0;
        for (size_t j = 1u; j < sequence_length; ++j) {
            const uint8_t continuation = (uint8_t)title[input + j];
            if ((continuation & 0xc0u) != 0x80u) return 0;
            if (j == 1u) {
                if (first == 0xe0u && continuation < 0xa0u) return 0;
                if (first == 0xedu && continuation > 0x9fu) return 0;
                if (first == 0xf0u && continuation < 0x90u) return 0;
                if (first == 0xf4u && continuation > 0x8fu) return 0;
            }
            codepoint = (codepoint << 6) | (uint32_t)(continuation & 0x3fu);
        }
        if (codepoint == 0u || codepoint < 0x20u || codepoint == 0x7fu ||
            codepoint > 0x10ffffu ||
            (codepoint >= 0xd800u && codepoint <= 0xdfffu))
            return 0;
        codepoints[count++] = codepoint;
        input += sequence_length;
    }
    *count_out = count;
    return 1;
}

static hios_gfx_status_t preflight_title_glyphs(
    const hios_gfx_font_t *font, const uint32_t *codepoints,
    size_t count, uint32_t color)
{
    if (count == 0u) return HIOS_GFX_OK;
    uint32_t scratch_pixel = 0u;
    hios_gfx_surface_t scratch_surface;
    hios_gfx_status_t status = hios_gfx_surface_init(
        &scratch_surface, 1u, 1u, 1u,
        HIOS_GFX_ARGB8888_PREMULTIPLIED,
        &scratch_pixel, sizeof(scratch_pixel));
    if (status != HIOS_GFX_OK) return status;
    int32_t final_x = 0, final_y = 0;
    return hios_gfx_draw_text(
        &scratch_surface, font, codepoints, count,
        100000, 100000, color, &final_x, &final_y);
}

static hios_gfx_status_t preflight_scene_font_storage(
    const hios_gfx_surface_t *surface, const hios_gfx_font_t *font)
{
    if (font == NULL || font->glyphs == NULL ||
        font->glyph_count == 0u || font->glyph_count > HIOS_GFX_MAX_GLYPHS)
        return HIOS_GFX_INVALID_FONT;
    const size_t surface_bytes =
        (size_t)surface->stride_pixels * surface->height * sizeof(uint32_t);
    if (ranges_overlap(surface->pixels, surface_bytes,
                       font->glyphs,
                       (size_t)font->glyph_count * sizeof(font->glyphs[0])))
        return HIOS_GFX_BAD_ARGUMENT;
    for (uint32_t i = 0u; i < font->glyph_count; ++i) {
        const hios_gfx_glyph_t *glyph = &font->glyphs[i];
        if (glyph->bitmap != NULL &&
            ranges_overlap(surface->pixels, surface_bytes,
                           glyph->bitmap, glyph->bitmap_bytes))
            return HIOS_GFX_BAD_ARGUMENT;
    }
    return HIOS_GFX_OK;
}

static hios_gfx_status_t damage_window(
    hios_gfx_scene_t *scene, const hios_gfx_scene_window_slot_t *window)
{
    return hios_gfx_damage_add(
        scene->damage, window->x, window->y,
        (int32_t)window->surface->width,
        (int32_t)window->surface->height);
}

hios_gfx_status_t hios_gfx_scene_init(
    hios_gfx_scene_t *scene, hios_gfx_compositor_t *compositor,
    hios_gfx_damage_t *damage)
{
    if (scene == NULL || compositor == NULL || damage == NULL ||
        compositor->target == NULL ||
        compositor->layer_count > HIOS_GFX_MAX_LAYERS ||
        damage->magic != HIOS_GFX_DAMAGE_MAGIC ||
        damage->width != compositor->target->width ||
        damage->height != compositor->target->height ||
        ranges_overlap(scene, sizeof(*scene), compositor, sizeof(*compositor)) ||
        ranges_overlap(scene, sizeof(*scene), damage, sizeof(*damage)) ||
        ranges_overlap(compositor, sizeof(*compositor), damage, sizeof(*damage)))
        return HIOS_GFX_BAD_ARGUMENT;
    memset(scene, 0, sizeof(*scene));
    scene->magic = HIOS_GFX_SCENE_MAGIC;
    scene->compositor = compositor;
    scene->damage = damage;
    for (uint32_t i = 0u; i < HIOS_GFX_SCENE_MAX_WINDOWS; ++i)
        scene->windows[i].generation = 1u;
    const hios_gfx_status_t initial_damage = hios_gfx_damage_add(
        damage, 0, 0, (int32_t)compositor->target->width,
        (int32_t)compositor->target->height);
    if (initial_damage != HIOS_GFX_OK) {
        memset(scene, 0, sizeof(*scene));
        return initial_damage;
    }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_scene_create_window(
    hios_gfx_scene_t *scene, hios_gfx_surface_t *surface,
    int32_t x, int32_t y, int32_t z, uint32_t flags,
    const char *title, size_t title_length, hios_gfx_window_t *window_out)
{
    if (!scene_valid(scene) || surface == NULL || window_out == NULL ||
        (flags & ~(HIOS_GFX_SCENE_WINDOW_VISIBLE |
                   HIOS_GFX_SCENE_WINDOW_FOCUSABLE)) != 0u ||
        (flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) == 0u ||
        title_length >= HIOS_GFX_SCENE_TITLE_BYTES ||
        (title_length != 0u && title == NULL) ||
        ranges_overlap(scene, sizeof(*scene), surface, sizeof(*surface)) ||
        ranges_overlap(scene, sizeof(*scene), window_out, sizeof(*window_out)) ||
        ranges_overlap(window_out, sizeof(*window_out), surface, sizeof(*surface)) ||
        ranges_overlap(window_out, sizeof(*window_out), scene->compositor,
                       sizeof(*scene->compositor)) ||
        ranges_overlap(window_out, sizeof(*window_out), scene->damage,
                       sizeof(*scene->damage)) ||
        (title_length != 0u &&
         ranges_overlap(scene, sizeof(*scene), title, title_length)))
        return HIOS_GFX_BAD_ARGUMENT;
    uint32_t title_codepoints[HIOS_GFX_SCENE_TITLE_BYTES];
    size_t title_codepoint_count = 0u;
    if (!decode_title_utf8(title, title_length, title_codepoints,
                           &title_codepoint_count))
        return HIOS_GFX_BAD_ARGUMENT;

    uint32_t slot = HIOS_GFX_SCENE_MAX_WINDOWS;
    for (uint32_t i = 0u; i < HIOS_GFX_SCENE_MAX_WINDOWS; ++i) {
        if (!scene->windows[i].active && !scene->windows[i].retired) {
            slot = i;
            break;
        }
    }
    if (slot == HIOS_GFX_SCENE_MAX_WINDOWS) return HIOS_GFX_LAYER_LIMIT;

    hios_gfx_scene_window_slot_t *window = &scene->windows[slot];
    const uint32_t layer_id = HIOS_GFX_SCENE_LAYER_TAG | (slot + 1u);
    hios_gfx_status_t status = hios_gfx_compositor_add(
        scene->compositor, layer_id, surface, x, y, z);
    if (status != HIOS_GFX_OK) return status;

    status = hios_gfx_damage_add(
        scene->damage, x, y, (int32_t)surface->width, (int32_t)surface->height);
    if (status != HIOS_GFX_OK) {
        (void)hios_gfx_compositor_remove(scene->compositor, layer_id);
        return status;
    }

    window->surface = surface;
    window->layer_id = layer_id;
    window->flags = flags;
    window->x = x;
    window->y = y;
    window->z = z;
    window->title_length = (uint16_t)title_length;
    if (title_length != 0u) memcpy(window->title, title, title_length);
    window->title[title_length] = '\0';
    window->active = 1u;
    *window_out = make_window_token(window->generation, slot);
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_scene_set_title(
    hios_gfx_scene_t *scene, hios_gfx_window_t token,
    const char *title, size_t title_length)
{
    if (!scene_valid(scene) ||
        ranges_overlap(scene, sizeof(*scene), title, title_length))
        return HIOS_GFX_BAD_ARGUMENT;
    uint32_t codepoints[HIOS_GFX_SCENE_TITLE_BYTES];
    size_t codepoint_count = 0u;
    if (!decode_title_utf8(title, title_length, codepoints, &codepoint_count))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_scene_window_slot_t *window;
    hios_gfx_status_t status =
        find_window_mutable(scene, token, NULL, &window);
    if (status != HIOS_GFX_OK) return status;
    status = damage_window(scene, window);
    if (status != HIOS_GFX_OK) return status;
    memset(window->title, 0, sizeof(window->title));
    if (title_length != 0u) memcpy(window->title, title, title_length);
    window->title_length = (uint16_t)title_length;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_scene_render_chrome(
    hios_gfx_scene_t *scene, const hios_gfx_font_t *font,
    const hios_gfx_window_chrome_style_t *active_style,
    const hios_gfx_window_chrome_style_t *inactive_style,
    void *workspace, size_t workspace_bytes)
{
    if (!scene_valid(scene) || active_style == NULL || inactive_style == NULL)
        return HIOS_GFX_BAD_ARGUMENT;

    if (scene->focused_window != 0u) {
        const hios_gfx_scene_window_slot_t *focused = NULL;
        if (find_window_const(scene, scene->focused_window, &focused) !=
                HIOS_GFX_OK ||
            (focused->flags & (HIOS_GFX_SCENE_WINDOW_VISIBLE |
                               HIOS_GFX_SCENE_WINDOW_FOCUSABLE)) !=
                (HIOS_GFX_SCENE_WINDOW_VISIBLE |
                 HIOS_GFX_SCENE_WINDOW_FOCUSABLE))
            return HIOS_GFX_CORRUPT_STATE;
    }

    hios_gfx_damage_rect_t existing_damage[HIOS_GFX_DAMAGE_MAX_RECTS];
    size_t existing_damage_count = 0u;
    hios_gfx_status_t status = hios_gfx_damage_snapshot(
        scene->damage, existing_damage, HIOS_GFX_DAMAGE_MAX_RECTS,
        &existing_damage_count);
    if (status != HIOS_GFX_OK) return status;
    (void)existing_damage_count;

    size_t required_workspace = 0u;
    int needs_font = 0;
    /* First pass validates every title/font and computes shared workspace. */
    for (uint32_t i = 0u; i < HIOS_GFX_SCENE_MAX_WINDOWS; ++i) {
        const hios_gfx_scene_window_slot_t *window = &scene->windows[i];
        if (!window->active ||
            (window->flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) == 0u)
            continue;

        const hios_gfx_window_t token =
            make_window_token(window->generation, i);
        const hios_gfx_window_chrome_style_t *window_style =
            scene->focused_window == token ? active_style : inactive_style;

        uint32_t codepoints[HIOS_GFX_SCENE_TITLE_BYTES];
        size_t codepoint_count = 0u;
        if (!decode_title_utf8(window->title, window->title_length,
                               codepoints, &codepoint_count))
            return HIOS_GFX_CORRUPT_STATE;
        if (codepoint_count != 0u) {
            needs_font = 1;
            status = preflight_title_glyphs(
                font, codepoints, codepoint_count, window_style->title_color);
            if (status != HIOS_GFX_OK) return status;
            status = preflight_scene_font_storage(window->surface, font);
            if (status != HIOS_GFX_OK) return status;
        }

        const size_t required = hios_gfx_window_chrome_workspace_bytes(
            window->surface, 0, 0,
            (int32_t)window->surface->width,
            (int32_t)window->surface->height, window_style);
        if (required == 0u) return HIOS_GFX_BAD_GEOMETRY;
        if (required > required_workspace) required_workspace = required;
    }

    if (required_workspace == 0u) return HIOS_GFX_OK;
    if (workspace == NULL || workspace_bytes < required_workspace)
        return HIOS_GFX_BUFFER_TOO_SMALL;
    if (((uintptr_t)workspace % _Alignof(uint32_t)) != 0u ||
        ranges_overlap(workspace, required_workspace, scene, sizeof(*scene)) ||
        ranges_overlap(workspace, required_workspace,
                       scene->compositor, sizeof(*scene->compositor)) ||
        ranges_overlap(workspace, required_workspace,
                       scene->damage, sizeof(*scene->damage)))
        return HIOS_GFX_BAD_ARGUMENT;

    /* Workspace must be disjoint from every visible window surface. */
    for (uint32_t i = 0u; i < HIOS_GFX_SCENE_MAX_WINDOWS; ++i) {
        const hios_gfx_scene_window_slot_t *window = &scene->windows[i];
        if (!window->active ||
            (window->flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) == 0u)
            continue;
        const size_t surface_bytes =
            (size_t)window->surface->stride_pixels *
            window->surface->height * sizeof(uint32_t);
        if (ranges_overlap(workspace, required_workspace,
                           window->surface->pixels, surface_bytes))
            return HIOS_GFX_BAD_ARGUMENT;
    }
    if (needs_font != 0) {
        if (font == NULL || ranges_overlap(workspace, required_workspace,
                           font, sizeof(*font)) ||
            ranges_overlap(workspace, required_workspace, font->glyphs,
                           (size_t)font->glyph_count * sizeof(font->glyphs[0])))
            return HIOS_GFX_BAD_ARGUMENT;
        for (uint32_t i = 0u; i < font->glyph_count; ++i) {
            const hios_gfx_glyph_t *glyph = &font->glyphs[i];
            if (glyph->bitmap != NULL &&
                ranges_overlap(workspace, required_workspace,
                               glyph->bitmap, glyph->bitmap_bytes))
                return HIOS_GFX_BAD_ARGUMENT;
        }
    }

    /* Register invalidation before drawing so failures still repaint safely. */
    for (uint32_t i = 0u; i < HIOS_GFX_SCENE_MAX_WINDOWS; ++i) {
        hios_gfx_scene_window_slot_t *window = &scene->windows[i];
        if (window->active &&
            (window->flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) != 0u) {
            status = damage_window(scene, window);
            if (status != HIOS_GFX_OK) return status;
        }
    }

    /* Second pass renders only after all titles, surfaces and buffers validate. */
    for (uint32_t i = 0u; i < HIOS_GFX_SCENE_MAX_WINDOWS; ++i) {
        hios_gfx_scene_window_slot_t *window = &scene->windows[i];
        if (!window->active ||
            (window->flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) == 0u)
            continue;
        const hios_gfx_window_t token =
            make_window_token(window->generation, i);
        const hios_gfx_window_chrome_style_t *window_style =
            scene->focused_window == token ? active_style : inactive_style;
        uint32_t codepoints[HIOS_GFX_SCENE_TITLE_BYTES];
        size_t codepoint_count = 0u;
        if (!decode_title_utf8(window->title, window->title_length,
                               codepoints, &codepoint_count))
            return HIOS_GFX_CORRUPT_STATE;
        status = hios_gfx_draw_window_chrome(
            window->surface, 0, 0,
            (int32_t)window->surface->width,
            (int32_t)window->surface->height,
            font, codepoints, codepoint_count, window_style,
            workspace, workspace_bytes);
        if (status != HIOS_GFX_OK) return status;
    }
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_scene_destroy_window(
    hios_gfx_scene_t *scene, hios_gfx_window_t token)
{
    if (!scene_valid(scene)) return HIOS_GFX_BAD_ARGUMENT;
    uint32_t slot;
    hios_gfx_scene_window_slot_t *window;
    hios_gfx_status_t status = find_window_mutable(scene, token, &slot, &window);
    if (status != HIOS_GFX_OK) return status;
    if ((window->flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) != 0u) {
        status = damage_window(scene, window);
        if (status != HIOS_GFX_OK) return status;
        status = hios_gfx_compositor_remove(scene->compositor, window->layer_id);
        if (status != HIOS_GFX_OK) return status;
    }
    if (scene->focused_window == token) scene->focused_window = 0u;
    window->surface = NULL;
    window->layer_id = 0u;
    window->flags = 0u;
    window->title_length = 0u;
    memset(window->title, 0, sizeof(window->title));
    window->active = 0u;
    if (window->generation == HIOS_GFX_SCENE_TOKEN_GENERATION_MAX)
        window->retired = 1u;
    else
        ++window->generation;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_scene_move_window(
    hios_gfx_scene_t *scene, hios_gfx_window_t token,
    int32_t x, int32_t y)
{
    if (!scene_valid(scene)) return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_scene_window_slot_t *window;
    hios_gfx_status_t status = find_window_mutable(scene, token, NULL, &window);
    if (status != HIOS_GFX_OK) return status;
    if ((window->flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) != 0u) {
        status = damage_window(scene, window);
        if (status != HIOS_GFX_OK) return status;
        status = hios_gfx_compositor_set_layer(
            scene->compositor, window->layer_id, x, y, window->z);
        if (status != HIOS_GFX_OK) return status;
    }
    window->x = x;
    window->y = y;
    if ((window->flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) != 0u)
        return damage_window(scene, window);
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_scene_set_z(
    hios_gfx_scene_t *scene, hios_gfx_window_t token, int32_t z)
{
    if (!scene_valid(scene)) return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_scene_window_slot_t *window;
    hios_gfx_status_t status = find_window_mutable(scene, token, NULL, &window);
    if (status != HIOS_GFX_OK) return status;
    if ((window->flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) != 0u) {
        status = damage_window(scene, window);
        if (status != HIOS_GFX_OK) return status;
        status = hios_gfx_compositor_set_layer(
            scene->compositor, window->layer_id, window->x, window->y, z);
        if (status != HIOS_GFX_OK) return status;
    }
    window->z = z;
    if ((window->flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) != 0u)
        return damage_window(scene, window);
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_scene_set_visible(
    hios_gfx_scene_t *scene, hios_gfx_window_t token, int visible)
{
    if (!scene_valid(scene) || (visible != 0 && visible != 1))
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_scene_window_slot_t *window;
    hios_gfx_status_t status = find_window_mutable(scene, token, NULL, &window);
    if (status != HIOS_GFX_OK) return status;
    const int currently_visible =
        (window->flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) != 0u;
    if (currently_visible == visible) return HIOS_GFX_OK;

    if (!visible) {
        status = damage_window(scene, window);
        if (status != HIOS_GFX_OK) return status;
        status = hios_gfx_compositor_remove(scene->compositor, window->layer_id);
        if (status != HIOS_GFX_OK) return status;
        window->flags &= ~HIOS_GFX_SCENE_WINDOW_VISIBLE;
        if (scene->focused_window == token) scene->focused_window = 0u;
        return HIOS_GFX_OK;
    }

    status = hios_gfx_compositor_add(
        scene->compositor, window->layer_id, window->surface,
        window->x, window->y, window->z);
    if (status != HIOS_GFX_OK) return status;
    status = damage_window(scene, window);
    if (status != HIOS_GFX_OK) {
        (void)hios_gfx_compositor_remove(scene->compositor, window->layer_id);
        return status;
    }
    window->flags |= HIOS_GFX_SCENE_WINDOW_VISIBLE;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_scene_hit_test(
    const hios_gfx_scene_t *scene, int32_t screen_x, int32_t screen_y,
    hios_gfx_window_t *window_out)
{
    if (!scene_valid(scene) || window_out == NULL ||
        ranges_overlap(scene, sizeof(*scene), window_out, sizeof(*window_out)) ||
        ranges_overlap(scene->compositor, sizeof(*scene->compositor),
                       window_out, sizeof(*window_out)) ||
        ranges_overlap(scene->damage, sizeof(*scene->damage),
                       window_out, sizeof(*window_out)))
        return HIOS_GFX_BAD_ARGUMENT;
    *window_out = 0u;
    for (uint32_t i = scene->compositor->layer_count; i > 0u; --i) {
        const hios_gfx_layer_t *layer = &scene->compositor->layers[i - 1u];
        for (uint32_t slot = 0u; slot < HIOS_GFX_SCENE_MAX_WINDOWS; ++slot) {
            const hios_gfx_scene_window_slot_t *window = &scene->windows[slot];
            if (!window->active ||
                (window->flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) == 0u ||
                window->layer_id != layer->id)
                continue;
            const int64_t right = (int64_t)layer->x + layer->surface->width;
            const int64_t bottom = (int64_t)layer->y + layer->surface->height;
            if ((int64_t)screen_x >= layer->x && (int64_t)screen_x < right &&
                (int64_t)screen_y >= layer->y && (int64_t)screen_y < bottom) {
                *window_out = make_window_token(window->generation, slot);
                return HIOS_GFX_OK;
            }
        }
    }
    return HIOS_GFX_NOT_FOUND;
}

hios_gfx_status_t hios_gfx_scene_focus(
    hios_gfx_scene_t *scene, hios_gfx_window_t token)
{
    if (!scene_valid(scene)) return HIOS_GFX_BAD_ARGUMENT;
    if (scene->focused_window == token) return HIOS_GFX_OK;

    hios_gfx_scene_window_slot_t *new_window = NULL;
    if (token != 0u) {
        hios_gfx_status_t status =
            find_window_mutable(scene, token, NULL, &new_window);
        if (status != HIOS_GFX_OK) return status;
        if ((new_window->flags & (HIOS_GFX_SCENE_WINDOW_VISIBLE |
                                  HIOS_GFX_SCENE_WINDOW_FOCUSABLE)) !=
            (HIOS_GFX_SCENE_WINDOW_VISIBLE |
             HIOS_GFX_SCENE_WINDOW_FOCUSABLE))
            return HIOS_GFX_BAD_ARGUMENT;
    }

    hios_gfx_scene_window_slot_t *old_window = NULL;
    if (scene->focused_window != 0u) {
        hios_gfx_status_t status = find_window_mutable(
            scene, scene->focused_window, NULL, &old_window);
        if (status != HIOS_GFX_OK ||
            (old_window->flags & (HIOS_GFX_SCENE_WINDOW_VISIBLE |
                                  HIOS_GFX_SCENE_WINDOW_FOCUSABLE)) !=
                (HIOS_GFX_SCENE_WINDOW_VISIBLE |
                 HIOS_GFX_SCENE_WINDOW_FOCUSABLE))
            return HIOS_GFX_CORRUPT_STATE;
    }

    /* Invalidate both visual states before publishing the focus transition. */
    if (old_window != NULL) {
        hios_gfx_status_t status = damage_window(scene, old_window);
        if (status != HIOS_GFX_OK) return status;
    }
    if (new_window != NULL) {
        hios_gfx_status_t status = damage_window(scene, new_window);
        if (status != HIOS_GFX_OK) return status;
    }

    scene->focused_window = token;
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_scene_cycle_focus(
    hios_gfx_scene_t *scene, int reverse, hios_gfx_window_t *window_out)
{
    if (!scene_valid(scene) || window_out == NULL ||
        (reverse != 0 && reverse != 1) ||
        ranges_overlap(scene, sizeof(*scene), window_out, sizeof(*window_out)))
        return HIOS_GFX_BAD_ARGUMENT;

    int32_t current_slot = -1;
    if (scene->focused_window != 0u) {
        const hios_gfx_scene_window_slot_t *focused = NULL;
        uint32_t generation = 0u, slot = 0u;
        if (!split_window_token(scene->focused_window, &generation, &slot) ||
            find_window_const(scene, scene->focused_window, &focused) != HIOS_GFX_OK)
            return HIOS_GFX_CORRUPT_STATE;
        current_slot = (int32_t)slot;
    }

    for (uint32_t step = 1u; step <= HIOS_GFX_SCENE_MAX_WINDOWS; ++step) {
        uint32_t slot;
        if (reverse != 0) {
            const uint32_t base = current_slot < 0
                ? 0u : (uint32_t)current_slot;
            slot = (base + HIOS_GFX_SCENE_MAX_WINDOWS -
                    (step % HIOS_GFX_SCENE_MAX_WINDOWS)) %
                HIOS_GFX_SCENE_MAX_WINDOWS;
        } else {
            const int32_t base = current_slot < 0 ? -1 : current_slot;
            slot = (uint32_t)(base + (int32_t)step) %
                HIOS_GFX_SCENE_MAX_WINDOWS;
        }

        const hios_gfx_scene_window_slot_t *candidate = &scene->windows[slot];
        if (!candidate->active ||
            (candidate->flags & (HIOS_GFX_SCENE_WINDOW_VISIBLE |
                                 HIOS_GFX_SCENE_WINDOW_FOCUSABLE)) !=
                (HIOS_GFX_SCENE_WINDOW_VISIBLE |
                 HIOS_GFX_SCENE_WINDOW_FOCUSABLE))
            continue;

        const hios_gfx_window_t token =
            make_window_token(candidate->generation, slot);
        hios_gfx_status_t status = hios_gfx_scene_focus(scene, token);
        if (status != HIOS_GFX_OK) return status;
        *window_out = token;
        return HIOS_GFX_OK;
    }
    return HIOS_GFX_NOT_FOUND;
}

hios_gfx_status_t hios_gfx_scene_invalidate(
    hios_gfx_scene_t *scene, hios_gfx_window_t token,
    int32_t local_x, int32_t local_y, int32_t width, int32_t height)
{
    if (!scene_valid(scene) || width < 0 || height < 0)
        return HIOS_GFX_BAD_ARGUMENT;
    hios_gfx_scene_window_slot_t *window;
    hios_gfx_status_t status = find_window_mutable(scene, token, NULL, &window);
    if (status != HIOS_GFX_OK) return status;
    if ((window->flags & HIOS_GFX_SCENE_WINDOW_VISIBLE) == 0u)
        return HIOS_GFX_OK;
    const int64_t x = (int64_t)window->x + local_x;
    const int64_t y = (int64_t)window->y + local_y;
    if (x < INT32_MIN || x > INT32_MAX ||
        y < INT32_MIN || y > INT32_MAX)
        return HIOS_GFX_BAD_GEOMETRY;
    return hios_gfx_damage_add(
        scene->damage, (int32_t)x, (int32_t)y, width, height);
}

hios_gfx_status_t hios_gfx_scene_get_info(
    const hios_gfx_scene_t *scene, hios_gfx_window_t token,
    hios_gfx_scene_window_info_t *info)
{
    if (!scene_valid(scene) || info == NULL ||
        ranges_overlap(scene, sizeof(*scene), info, sizeof(*info)) ||
        ranges_overlap(scene->compositor, sizeof(*scene->compositor),
                       info, sizeof(*info)) ||
        ranges_overlap(scene->damage, sizeof(*scene->damage),
                       info, sizeof(*info)))
        return HIOS_GFX_BAD_ARGUMENT;
    const hios_gfx_scene_window_slot_t *window;
    hios_gfx_status_t status = find_window_const(scene, token, &window);
    if (status != HIOS_GFX_OK) return status;
    memset(info, 0, sizeof(*info));
    info->flags = window->flags;
    info->width = window->surface->width;
    info->height = window->surface->height;
    info->x = window->x;
    info->y = window->y;
    info->z = window->z;
    info->title_length = window->title_length;
    info->focused = scene->focused_window == token;
    memcpy(info->title, window->title, window->title_length);
    info->title[window->title_length] = '\0';
    return HIOS_GFX_OK;
}

hios_gfx_status_t hios_gfx_scene_compose_damage(
    hios_gfx_scene_t *scene, uint32_t background)
{
    if (!scene_valid(scene)) return HIOS_GFX_BAD_ARGUMENT;
    return hios_gfx_compositor_compose_damage(
        scene->compositor, scene->damage, background);
}

hios_gfx_status_t hios_gfx_scene_clear_damage(hios_gfx_scene_t *scene)
{
    if (!scene_valid(scene)) return HIOS_GFX_BAD_ARGUMENT;
    return hios_gfx_damage_clear(scene->damage);
}

hios_gfx_status_t hios_gfx_scene_compose_damage_with_background(
    hios_gfx_scene_t *scene,
    const hios_gfx_surface_t *background_surface)
{
    if (!scene_valid(scene) || background_surface == NULL)
        return HIOS_GFX_BAD_ARGUMENT;
    return hios_gfx_compositor_compose_damage_with_background(
        scene->compositor, scene->damage, background_surface);
}
