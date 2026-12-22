// SPDX-License-Identifier: GPL-3.0-or-later
#include "czero_window.h"

#include <stdio.h>
#include <string.h>

#include "config.h"

#if CMC_DESKTOP
#include <SDL2/SDL.h>

#include <atomic>
#include <deque>
#include <mutex>
#include <thread>

// The frame is the LCD's size; the window opens at kScale times it and keeps
// the UI at the largest whole multiple that fits when it is resized.
static constexpr int kW = DEVICE_LCD_LANDSCAPE_W;
static constexpr int kH = DEVICE_LCD_LANDSCAPE_H;
static constexpr int kScale = 2;

static uint16_t s_frame[kW * kH];
static std::atomic<uint8_t> s_level{255};
static std::atomic<bool> s_closed{false};
static std::atomic<bool> s_escDown{false};
static std::mutex s_keyMx;
static std::deque<KeyEvent> s_keys;

uint16_t *czeroWindowFrame() { return s_frame; }
void czeroWindowSetLevel(uint8_t level) { s_level = level; }
bool czeroWindowClosed() { return s_closed; }
bool czeroWindowEscDown() { return s_escDown; }

bool czeroWindowTakeKey(KeyEvent &out) {
    std::lock_guard<std::mutex> lock(s_keyMx);
    if (s_keys.empty()) return false;
    out = std::move(s_keys.front());
    s_keys.pop_front();
    return true;
}

static void pushKey(Key k, const char *text = nullptr) {
    KeyEvent e;
    e.key = k;
    if (text) e.text = text;
    std::lock_guard<std::mutex> lock(s_keyMx);
    s_keys.push_back(std::move(e));
}

static void onKeyDown(const SDL_KeyboardEvent &k) {
    if (k.keysym.sym == SDLK_ESCAPE) {
        // Released or held, as on the keypad: keys_linux.cpp decides.
        if (!k.repeat) {
            s_escDown = true;
            pushKey(Key::Esc);
        }
        return;
    }
    switch (k.keysym.sym) {
        case SDLK_RETURN: case SDLK_KP_ENTER: pushKey(Key::Enter); break;
        case SDLK_BACKSPACE: pushKey(Key::Backspace); break;
        case SDLK_DELETE: pushKey(Key::Delete); break;
        case SDLK_TAB: pushKey(Key::Tab); break;
        case SDLK_UP: pushKey(Key::Up); break;
        case SDLK_DOWN: pushKey(Key::Down); break;
        case SDLK_LEFT: pushKey(Key::Left); break;
        case SDLK_RIGHT: pushKey(Key::Right); break;
        case SDLK_PAGEUP: pushKey(Key::PageUp); break;
        case SDLK_PAGEDOWN: pushKey(Key::PageDown); break;
        case SDLK_HOME: pushKey(Key::Home); break;
        case SDLK_END: pushKey(Key::End); break;
        default: break;
    }
}

static void windowThread(SDL_Window *win, SDL_Renderer *ren) {
    static uint16_t shown[kW * kH];
    SDL_Texture *tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, kW, kH);
    uint8_t shownLevel = 0;
    bool first = true;
    SDL_StartTextInput();
    while (!s_closed) {
        SDL_Event ev;
        if (SDL_WaitEventTimeout(&ev, 33)) {
            do {
                switch (ev.type) {
                    case SDL_QUIT: s_closed = true; break;
                    case SDL_KEYDOWN: onKeyDown(ev.key); break;
                    case SDL_KEYUP:
                        if (ev.key.keysym.sym == SDLK_ESCAPE) s_escDown = false;
                        break;
                    case SDL_TEXTINPUT: pushKey(Key::Char, ev.text.text); break;
                    case SDL_WINDOWEVENT:
                        // No key-up arrives for one let go in another window.
                        if (ev.window.event == SDL_WINDOWEVENT_FOCUS_LOST) s_escDown = false;
                        first = true;  // exposed or resized: draw again
                        break;
                    default: break;
                }
            } while (SDL_PollEvent(&ev));
        }
        if (!tex) continue;
        const uint8_t level = s_level;
        if (!first && level == shownLevel && memcmp(shown, s_frame, sizeof shown) == 0) continue;
        memcpy(shown, s_frame, sizeof shown);
        shownLevel = level;
        first = false;
        SDL_UpdateTexture(tex, nullptr, shown, kW * 2);
        SDL_SetTextureColorMod(tex, level, level, level);
        SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
        SDL_RenderClear(ren);
        // The logical size and integer scaling below do the enlarging.
        SDL_RenderCopy(ren, tex, nullptr, nullptr);
        SDL_RenderPresent(ren);
    }
    (void)win;
}

bool czeroWindowOpen() {
    // SDL is wholly owned by its thread; this one waits for the outcome.
    std::atomic<int> ok{0};
    std::thread([&ok] {
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
        // The X11 class (and Wayland app_id) that ties the window to the menu
        // entry's StartupWMClass and icon.
        SDL_SetHint("SDL_VIDEO_X11_WMCLASS", "camillia-mc");
        SDL_SetHint("SDL_VIDEO_WAYLAND_WMCLASS", "camillia-mc");
        SDL_Window *win = nullptr;
        SDL_Renderer *ren = nullptr;
        if (SDL_Init(SDL_INIT_VIDEO) == 0
            && (win = SDL_CreateWindow("Camillia for Meshcore", SDL_WINDOWPOS_CENTERED,
                                       SDL_WINDOWPOS_CENTERED, kW * kScale, kH * kScale,
                                       SDL_WINDOW_RESIZABLE))
            && (ren = SDL_CreateRenderer(win, -1, 0))) {
            SDL_SetWindowMinimumSize(win, kW, kH);
            SDL_RenderSetLogicalSize(ren, kW, kH);
            SDL_RenderSetIntegerScale(ren, SDL_TRUE);
            ok = 1;
            windowThread(win, ren);
            return;
        }
        fprintf(stderr, "[app] window: %s\n", SDL_GetError());
        ok = -1;
    }).detach();
    while (ok == 0) SDL_Delay(5);
    return ok > 0;
}

#else  // the LCD build: no window

uint16_t *czeroWindowFrame() { return nullptr; }
bool czeroWindowOpen() { return false; }
void czeroWindowSetLevel(uint8_t) {}
bool czeroWindowClosed() { return false; }
bool czeroWindowTakeKey(KeyEvent &) { return false; }
bool czeroWindowEscDown() { return false; }

#endif  // CMC_DESKTOP
