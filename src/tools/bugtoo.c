#include "core/cdimage.h"
#include "core/game_state.h"
#include "core/identity.h"
#include "core/level_catalog.h"
#include "core/upscale.h"
#include "platform/config.h"
#include "platform/host_audio.h"
#include "platform/host_input.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <direct.h>
#endif

#define BT_VERSION "1.0.0"

typedef struct {
    cdimage *cd;
    bt_host_audio *active_stream;
    int muted;
} host_audio_ctx;

static void game_audio_cb(const bt_audio_cmd *cmd, void *user) {
    host_audio_ctx *ctx = (host_audio_ctx *)user;
    if (!ctx || ctx->muted) return;
    switch (cmd->kind) {
        case BT_AUDIO_STOP:
            bt_audio_stop(ctx->active_stream);
            ctx->active_stream = NULL;
            bt_audio_clear_sfx();
            break;
        case BT_AUDIO_CDDA:
            bt_audio_stop(ctx->active_stream);
            bt_audio_clear_sfx();
            ctx->active_stream = bt_audio_start_cdda(ctx->cd, cmd->track);
            break;
        case BT_AUDIO_AVI_PCM16:
            bt_audio_stop(ctx->active_stream);
            bt_audio_clear_sfx();
            ctx->active_stream = bt_audio_start_pcm16(cmd->pcm16, cmd->length, cmd->rate, cmd->channels);
            break;
        case BT_AUDIO_SFX_PCM8:
            bt_audio_play_pcm8(cmd->pcm8, cmd->length, cmd->rate);
            break;
        default:
            break;
    }
}

static int file_exists(const char *path) {
    if (!path || !path[0]) return 0;
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;
    fclose(fp);
    return 1;
}

static int save_bmp_rgba(const char *path, const uint8_t *rgba, unsigned w, unsigned h) {
    if (!path || !rgba || w == 0 || h == 0) return -1;
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    unsigned row_bytes = (w * 3u + 3u) & ~3u;
    unsigned img_bytes = row_bytes * h;
    unsigned file_size = 54u + img_bytes;
    uint8_t hdr[54];
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    hdr[2] = (uint8_t)(file_size & 0xFFu);
    hdr[3] = (uint8_t)((file_size >> 8) & 0xFFu);
    hdr[4] = (uint8_t)((file_size >> 16) & 0xFFu);
    hdr[5] = (uint8_t)((file_size >> 24) & 0xFFu);
    hdr[10] = 54u;
    hdr[14] = 40u;
    hdr[18] = (uint8_t)(w & 0xFFu); hdr[19] = (uint8_t)((w >> 8) & 0xFFu);
    hdr[22] = (uint8_t)(h & 0xFFu); hdr[23] = (uint8_t)((h >> 8) & 0xFFu);
    hdr[26] = 1u;
    hdr[28] = 24u;
    fwrite(hdr, 1, 54u, fp);

    uint8_t *row = (uint8_t *)calloc(row_bytes, 1u);
    if (row) {
        for (int y = (int)h - 1; y >= 0; --y) {
            for (unsigned x = 0; x < w; ++x) {
                const uint8_t *s = rgba + ((size_t)y * w + x) * 4u;
                row[x * 3u + 0u] = s[2];
                row[x * 3u + 1u] = s[1];
                row[x * 3u + 2u] = s[0];
            }
            fwrite(row, 1, row_bytes, fp);
        }
        free(row);
    }
    fclose(fp);
    return 0;
}

static void auto_locate_file(const char *exe_path, const char *rel, char *out, size_t n) {
    if (file_exists(rel)) {
        snprintf(out, n, "%s", rel);
        return;
    }
    const char *sep1 = strrchr(exe_path, '\\');
    const char *sep2 = strrchr(exe_path, '/');
    const char *sep = sep1 > sep2 ? sep1 : sep2;
    if (sep) {
        size_t dlen = (size_t)(sep - exe_path);
        char cand[1024];
        snprintf(cand, sizeof(cand), "%.*s\\%s", (int)dlen, exe_path, rel);
        if (file_exists(cand)) { snprintf(out, n, "%s", cand); return; }
        snprintf(cand, sizeof(cand), "%.*s\\..\\%s", (int)dlen, exe_path, rel);
        if (file_exists(cand)) { snprintf(out, n, "%s", cand); return; }
    }
    snprintf(out, n, "%s", rel);
}

#ifdef _WIN32
typedef struct {
    bt_game *game;
    bt_upscale_mode upscale;
    unsigned scale;
    int fullscreen;
    int quit;
    WINDOWPLACEMENT prev_wp;
    uint8_t *up_rgba;
    uint8_t *bgra;
    unsigned up_w, up_h;
} win_ctx;

static void ensure_scale_buffers(win_ctx *wc) {
    unsigned f = bt_upscale_factor(wc->upscale, wc->scale);
    unsigned w = BT_FB_W * f;
    unsigned h = BT_FB_H * f;
    if (wc->up_w == w && wc->up_h == h && wc->up_rgba && wc->bgra) return;
    free(wc->up_rgba);
    free(wc->bgra);
    wc->up_rgba = (uint8_t *)malloc((size_t)w * h * 4u);
    wc->bgra    = (uint8_t *)malloc((size_t)w * h * 4u);
    wc->up_w = w;
    wc->up_h = h;
}

static void toggle_fullscreen(HWND hwnd, win_ctx *wc) {
    DWORD style = (DWORD)GetWindowLongA(hwnd, GWL_STYLE);
    if (!wc->fullscreen) {
        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        wc->prev_wp.length = sizeof(wc->prev_wp);
        if (GetWindowPlacement(hwnd, &wc->prev_wp) &&
            GetMonitorInfoA(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongA(hwnd, GWL_STYLE, (LONG)(style & ~WS_OVERLAPPEDWINDOW));
            SetWindowPos(hwnd, HWND_TOP,
                         mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            wc->fullscreen = 1;
        }
    } else {
        SetWindowLongA(hwnd, GWL_STYLE, (LONG)(style | WS_OVERLAPPEDWINDOW));
        SetWindowPlacement(hwnd, &wc->prev_wp);
        SetWindowPos(hwnd, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        wc->fullscreen = 0;
    }
}

static LRESULT CALLBACK bt_wndproc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    win_ctx *wc = (win_ctx *)(void *)GetWindowLongPtrA(hwnd, GWLP_USERDATA);
    switch (msg) {
        case WM_DESTROY:
            if (wc) wc->quit = 1;
            PostQuitMessage(0);
            return 0;
        case WM_INPUT:
            bt_host_input_process_wm_input((void *)lp);
            break;
        case WM_INPUT_DEVICE_CHANGE:
            bt_host_input_refresh_devices();
            return 0;
        case WM_KEYDOWN:
            if (!wc) break;
            if (wp == VK_ESCAPE) {
                if (wc->game->mode == BT_MODE_PLAYING) {
                    bt_game_load_level(wc->game, 18);
                } else {
                    wc->quit = 1;
                    PostQuitMessage(0);
                }
                return 0;
            } else if (wp == VK_F2) {
                bt_game_load_level(wc->game, 0);
                return 0;
            } else if (wp == VK_F5) {
                wc->upscale = (bt_upscale_mode)(((int)wc->upscale + 1) % 5);
                ensure_scale_buffers(wc);
                char title[128];
                snprintf(title, sizeof(title), "Bug Too! PC Port v%s [%s %ux%u]",
                         BT_VERSION, bt_upscale_name(wc->upscale), wc->up_w, wc->up_h);
                SetWindowTextA(hwnd, title);
                return 0;
            } else if (wp == VK_F6) {
                wc->game->wireframe = !wc->game->wireframe;
                return 0;
            } else if (wp == VK_F11) {
                toggle_fullscreen(hwnd, wc);
                return 0;
            }
            break;
        default:
            break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static void present_window(HWND hwnd, win_ctx *wc) {
    ensure_scale_buffers(wc);
    if (!wc->up_rgba || !wc->bgra) return;
    unsigned f = bt_upscale_factor(wc->upscale, wc->scale);
    bt_upscale_rgba(wc->game->fb, BT_FB_W, BT_FB_H, wc->up_rgba, f, wc->upscale);

    size_t npix = (size_t)wc->up_w * wc->up_h;
    for (size_t i = 0; i < npix; ++i) {
        wc->bgra[i * 4u + 0u] = wc->up_rgba[i * 4u + 2u];
        wc->bgra[i * 4u + 1u] = wc->up_rgba[i * 4u + 1u];
        wc->bgra[i * 4u + 2u] = wc->up_rgba[i * 4u + 0u];
        wc->bgra[i * 4u + 3u] = 255u;
    }

    RECT rc;
    GetClientRect(hwnd, &rc);
    int cw = rc.right - rc.left;
    int ch = rc.bottom - rc.top;
    if (cw <= 0 || ch <= 0) return;

    int dst_x = 0, dst_y = 0, dst_w = cw, dst_h = ch;
    if (cw * 3 > ch * 4) {
        dst_h = ch;
        dst_w = (ch * 4) / 3;
        dst_x = (cw - dst_w) / 2;
    } else if (cw * 3 < ch * 4) {
        dst_w = cw;
        dst_h = (cw * 3) / 4;
        dst_y = (ch - dst_h) / 2;
    }

    HDC hdc = GetDC(hwnd);
    HBRUSH black = (HBRUSH)GetStockObject(BLACK_BRUSH);
    if (dst_x > 0) {
        RECT left_bar  = { 0, 0, dst_x, ch };
        RECT right_bar = { dst_x + dst_w, 0, cw, ch };
        FillRect(hdc, &left_bar, black);
        FillRect(hdc, &right_bar, black);
    }
    if (dst_y > 0) {
        RECT top_bar = { 0, 0, cw, dst_y };
        RECT bot_bar = { 0, dst_y + dst_h, cw, ch };
        FillRect(hdc, &top_bar, black);
        FillRect(hdc, &bot_bar, black);
    }

    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = (LONG)wc->up_w;
    bmi.bmiHeader.biHeight = -(LONG)wc->up_h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    SetStretchBltMode(hdc, COLORONCOLOR);
    StretchDIBits(hdc, dst_x, dst_y, dst_w, dst_h,
                  0, 0, (int)wc->up_w, (int)wc->up_h,
                  wc->bgra, &bmi, DIB_RGB_COLORS, SRCCOPY);
    ReleaseDC(hwnd, hdc);
}
#endif

int main(int argc, char **argv) {
    bt_config cfg;
    bt_config_load(&cfg, NULL);

    int check_mode = 0;
    int autoplay = 0;
    int mute = 0;
    int start_stage = -1;
    int start_avi = -1;
    bt_upscale_mode upscale = BT_UPSCALE_XBR3X;
    unsigned scale = 3u;
    char disc_arg[1024] = {0};
    char manifest_arg[1024] = {0};
    char capture_dir[1024] = {0};

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--version") == 0) {
            printf("bugtoo %s (Native Windows x64 C port of Bug Too! USA MK-81040 V1.000)\n", BT_VERSION);
            return 0;
        } else if (strcmp(argv[i], "--help") == 0) {
            printf("Usage: bugtoo [disc.cue] [manifest.txt] [options]\n"
                   "  --check             Run headless verification and exit\n"
                   "  --autoplay          Enable deterministic autoplay\n"
                   "  --mute              Mute audio output\n"
                   "  --stage <0..72>     Jump directly to level table index\n"
                   "  --avi <0..9>        Play AVI cutscene directly\n"
                   "  --upscale <mode>    nearest|scale2x|scale3x|xbr2x|xbr3x (default xbr3x)\n"
                   "  --scale <1..4>      Nearest scale factor\n"
                   "  --save-dir <dir>    Override save directory\n"
                   "  --capture-dir <dir> Save BMP screenshots during --check\n");
            return 0;
        } else if (strcmp(argv[i], "--check") == 0) {
            check_mode = 1;
        } else if (strcmp(argv[i], "--autoplay") == 0) {
            autoplay = 1;
        } else if (strcmp(argv[i], "--mute") == 0) {
            mute = 1;
        } else if (strcmp(argv[i], "--stage") == 0 && i + 1 < argc) {
            start_stage = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--avi") == 0 && i + 1 < argc) {
            start_avi = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--upscale") == 0 && i + 1 < argc) {
            bt_upscale_parse(argv[++i], &upscale);
        } else if (strcmp(argv[i], "--scale") == 0 && i + 1 < argc) {
            scale = (unsigned)atoi(argv[++i]);
        } else if (strcmp(argv[i], "--save-dir") == 0 && i + 1 < argc) {
            snprintf(cfg.save_dir, sizeof(cfg.save_dir), "%s", argv[++i]);
        } else if (strcmp(argv[i], "--capture-dir") == 0 && i + 1 < argc) {
            snprintf(capture_dir, sizeof(capture_dir), "%s", argv[++i]);
        } else if (argv[i][0] != '-') {
            if (!disc_arg[0]) snprintf(disc_arg, sizeof(disc_arg), "%s", argv[i]);
            else if (!manifest_arg[0]) snprintf(manifest_arg, sizeof(manifest_arg), "%s", argv[i]);
        }
    }

    if (disc_arg[0])     snprintf(cfg.disc, sizeof(cfg.disc), "%s", disc_arg);
    if (manifest_arg[0]) snprintf(cfg.manifest, sizeof(cfg.manifest), "%s", manifest_arg);

    if (!cfg.disc[0]) auto_locate_file(argv[0], "Bug Too! (USA).cue", cfg.disc, sizeof(cfg.disc));
    if (!cfg.manifest[0]) auto_locate_file(argv[0], "manifest\\versions.txt", cfg.manifest, sizeof(cfg.manifest));

    cdimage cd;
    char err[256] = {0};
    if (cd_open(&cd, cfg.disc, err, sizeof(err)) != 0) {
        fprintf(stderr, "bugtoo: failed to open disc '%s': %s\n", cfg.disc, err);
        return 1;
    }

    if (file_exists(cfg.manifest)) {
        bt_verify_report rep;
        if (bt_verify_manifest(&cd, cfg.manifest, 1, &rep) != 0) {
            fprintf(stderr, "bugtoo: manifest warning: %s\n", rep.summary);
        }
    }

#ifdef _WIN32
    _mkdir(cfg.save_dir);
#endif
    char save_path[1100];
    snprintf(save_path, sizeof(save_path), "%s\\bug_too_sav.bin", cfg.save_dir);

    host_audio_ctx actx;
    memset(&actx, 0, sizeof(actx));
    actx.cd = &cd;
    actx.muted = mute || check_mode;
    bt_audio_set_muted(actx.muted);
    bt_audio_set_stereo(cfg.stereo_on);
    bt_audio_set_volume(cfg.volume);

    bt_game *game = (bt_game *)calloc(1u, sizeof(bt_game));
    if (!game) {
        cd_close(&cd);
        return 1;
    }
    if (bt_game_init(game, &cd, save_path, game_audio_cb, &actx) != 0) {
        fprintf(stderr, "bugtoo: bt_game_init failed\n");
        free(game);
        cd_close(&cd);
        return 1;
    }
    game->autoplay = autoplay;
    game->music_on = cfg.music_on;
    game->stereo_on = cfg.stereo_on;
    game->volume = cfg.volume;

    if (start_avi >= 0) {
        bt_game_start_avi(game, start_avi, BT_MODE_TITLE, 18);
    } else if (start_stage >= 0) {
        bt_game_load_level(game, start_stage);
    }

    if (check_mode) {
        /* Headless deterministic verification pass (LEGALS -> INTRO2.AVI -> TITLE -> RUINS.AVI -> DESERT1 -> CLEAR) */
        bt_save_defaults(&game->save);
        game->current_campaign_idx = 0;
        game->autoplay = 1;
        int cap_seen[13] = {0};
        if (capture_dir[0]) {
#ifdef _WIN32
            _mkdir(capture_dir);
#endif
        }
        unsigned max_frames = 600u;
        for (unsigned f = 0; f < max_frames; ++f) {
            bt_game_step(game, 0u);
            bt_game_render(game);
            if (capture_dir[0] && (int)game->mode >= 0 && (int)game->mode < 13 && !cap_seen[(int)game->mode]) {
                cap_seen[(int)game->mode] = 1;
                char bpath[1152];
                snprintf(bpath, sizeof(bpath), "%s\\mode_%02d_f%03u.bmp",
                         capture_dir, (int)game->mode, game->total_frames);
                save_bmp_rgba(bpath, game->fb, BT_FB_W, BT_FB_H);
            }
            if (game->stages_cleared >= 1u) break;
        }
        printf("bugtoo --check: frames=%u mode=%d stages_loaded=%u stages_cleared=%u "
               "avis=%u prgbs=%u backs=%u bmaps=%u sprites=%u sfx=%u duckplay=%d apc=%d actr=%d score=%u\n",
               game->total_frames, (int)game->mode,
               game->stages_loaded, game->stages_cleared,
               game->avis_played, game->prgbs_decoded, game->backs_decoded,
               game->bmaps_decoded, game->sprites_decoded, game->sfx_triggered,
               game->duck_tables.from_duckplay, game->used_apc_spawns, game->actr_count,
               game->save.score);
        int ok = (game->stages_loaded >= 3u && game->stages_cleared >= 1u &&
                  game->avis_played >= 1u && game->bmaps_decoded >= 1u &&
                  game->sprites_decoded >= 10u && game->duck_tables.from_duckplay == 1);
        if (ok && capture_dir[0]) {
            static const struct { int id; const char *slug; } k_worlds[6] = {
                {  1, "world1_desert"  },
                { 10, "world2_haunted" },
                { 27, "world3_karniv"  },
                { 34, "world4_water"   },
                { 15, "world5_space"   },
                { 47, "world6_psych"   }
            };
            game->autoplay = 0;
            for (int wi = 0; wi < 6; ++wi) {
                if (bt_game_load_level(game, k_worlds[wi].id) != 0) {
                    ok = 0;
                    break;
                }
                for (int sf = 0; sf < 48; ++sf) {
                    bt_game_step(game, (sf == 1) ? BT_PAD_A : 0u);
                    bt_game_render(game);
                    if (game->mode == BT_MODE_PLAYING && sf >= 12) break;
                }
                char wpath[1152];
                snprintf(wpath, sizeof(wpath), "%s\\%s.bmp", capture_dir, k_worlds[wi].slug);
                save_bmp_rgba(wpath, game->fb, BT_FB_W, BT_FB_H);
            }
        }
        bt_game_shutdown(game);
        bt_audio_stop(actx.active_stream);
        bt_audio_shutdown_sfx();
        free(game);
        cd_close(&cd);
        return ok ? 0 : 1;
    }

#ifdef _WIN32
    win_ctx wc;
    memset(&wc, 0, sizeof(wc));
    wc.game = game;
    wc.upscale = upscale;
    wc.scale = scale;
    ensure_scale_buffers(&wc);

    WNDCLASSA cls;
    memset(&cls, 0, sizeof(cls));
    cls.lpfnWndProc = bt_wndproc;
    cls.hInstance = GetModuleHandleA(NULL);
    cls.lpszClassName = "BugTooPortWindow";
    cls.hIcon = LoadIconA(cls.hInstance, MAKEINTRESOURCEA(101));
    cls.hCursor = LoadCursorA(NULL, IDC_ARROW);
    RegisterClassA(&cls);

    RECT wr = { 0, 0, (LONG)wc.up_w, (LONG)wc.up_h };
    AdjustWindowRect(&wr, WS_OVERLAPPEDWINDOW, FALSE);
    char title[128];
    snprintf(title, sizeof(title), "Bug Too! PC Port v%s [%s %ux%u]",
             BT_VERSION, bt_upscale_name(wc.upscale), wc.up_w, wc.up_h);
    HWND hwnd = CreateWindowExA(0, cls.lpszClassName, title, WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                                CW_USEDEFAULT, CW_USEDEFAULT,
                                wr.right - wr.left, wr.bottom - wr.top,
                                NULL, NULL, cls.hInstance, NULL);
    SetWindowLongPtrA(hwnd, GWLP_USERDATA, (LONG_PTR)&wc);
    bt_host_input_init(hwnd);

    timeBeginPeriod(1);
    LARGE_INTEGER freq, t_prev, t_now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t_prev);
    const double frame_sec = 1.0 / 60.0;

    MSG msg;
    while (!wc.quit) {
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) wc.quit = 1;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (wc.quit) break;

        uint32_t pad = bt_host_input_keyboard_buttons() | bt_host_input_joystick_buttons();
        bt_game_step(game, pad);
        if (!actx.muted) {
            bt_audio_set_volume(game->volume);
            bt_audio_set_stereo(game->stereo_on);
        }
        bt_game_render(game);
        present_window(hwnd, &wc);

        QueryPerformanceCounter(&t_now);
        double elapsed = (double)(t_now.QuadPart - t_prev.QuadPart) / (double)freq.QuadPart;
        if (elapsed < frame_sec) {
            DWORD wait_ms = (DWORD)((frame_sec - elapsed) * 1000.0);
            if (wait_ms > 0) Sleep(wait_ms);
        }
        QueryPerformanceCounter(&t_prev);
    }
    timeEndPeriod(1);

    bt_host_input_shutdown();
    free(wc.up_rgba);
    free(wc.bgra);
    cfg.music_on = game->music_on;
    cfg.stereo_on = game->stereo_on;
    cfg.volume = game->volume;
    bt_config_save_ini(&cfg, cfg.config_path);
#endif

    bt_game_shutdown(game);
    bt_audio_stop(actx.active_stream);
    bt_audio_shutdown_sfx();
    free(game);
    cd_close(&cd);
    return 0;
}
