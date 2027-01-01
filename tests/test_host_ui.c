/* Synthetic host/UI contract tests. No cartridge data or title recordings. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#endif
#include "config.h"
#include "save_location.h"
#include "launcher_settings.h"
#include "frame_rate.h"
#include "runtime_ui.h"
#include "runtime_ui_imgui.h"
#include "presentation.h"
#include "screenshot.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "third_party/stb_image.h"

#define CHECK(expr) do { if (!(expr)) { \
  fprintf(stderr, "%s:%d: %s failed (%s)\n", __FILE__, __LINE__, #expr, SDL_GetError()); \
  exit(1); } } while (0)

static void Write(const char *path, const char *text) {
  FILE *f = fopen(path, "wb"); CHECK(f);
  CHECK(fwrite(text, 1, strlen(text), f) == strlen(text));
  CHECK(fclose(f) == 0);
}
static char *Read(const char *path) {
  FILE *f = fopen(path, "rb"); CHECK(f);
  CHECK(fseek(f, 0, SEEK_END) == 0);
  long size = ftell(f); CHECK(size >= 0);
  rewind(f);
  char *text = calloc((size_t)size + 1, 1); CHECK(text);
  CHECK(fread(text, 1, (size_t)size, f) == (size_t)size);
  fclose(f); return text;
}
static void TestSettings(void) {
  FZeroSettings first_boot; FZeroSettingsInitDefault(&first_boot);
  remove("first-boot.ini");
  FZeroSettingsLoad("first-boot.ini", &first_boot);
  CHECK(first_boot.fullscreen && first_boot.ignore_aspect && first_boot.widescreen);
  CHECK(first_boot.visual_style == 1);
  Write("first-boot.ini", "[Settings]\nFullscreen = 0\nIgnoreAspect = 0\n"
        "Widescreen = 0\nVisualStyle = 0\n");
  FZeroSettingsLoad("first-boot.ini", &first_boot);
  CHECK(!first_boot.fullscreen && !first_boot.ignore_aspect && !first_boot.widescreen);
  CHECK(first_boot.visual_style == 0);
  const char *other = "[KeyMap]\n  # Keep this comment and its spaces.\nPause = P\n";
  Write("config.ini", "# user file\n[Settings]\nVolume = 20\nVolume = 99\n"
        "CustomKey = retained\n[KeyMap]\n  # Keep this comment and its spaces.\nPause = P\n");
  FZeroSettings s; FZeroSettingsInitDefault(&s);
  s.widescreen = 1; s.volume = 35; s.window_scale = 4; s.linear_filter = 1; s.show_fps = 1; s.visual_style = 3;
  FZeroSettingsSave("config.ini", &s);
  char *text = Read("config.ini");
  CHECK(strstr(text, other)); CHECK(strstr(text, "CustomKey = retained\n"));
  CHECK(!strstr(text, "Volume = 99")); free(text);
  FZeroSettings loaded; FZeroSettingsInitDefault(&loaded);
  FZeroSettingsLoad("config.ini", &loaded);
  CHECK(loaded.volume == 35 && loaded.window_scale == 4 && loaded.linear_filter == 1);
  CHECK(loaded.show_fps == 1 && loaded.visual_style == 3 && loaded.widescreen == 1);
  char *cwd = SDL_GetCurrentDirectory(); CHECK(cwd);
  char save_folder[FZERO_SAVE_PATH_CAPACITY], folder_error[256];
  SDL_snprintf(save_folder, sizeof(save_folder), "%s/host-ui-saves", cwd);
  SDL_free(cwd);
  CHECK(SDL_CreateDirectory(save_folder));
  CHECK(FZeroSaveLocationSelect(save_folder, folder_error, sizeof(folder_error)));
  FZeroSettingsSave("config.ini", &loaded);
  CHECK(FZeroSaveLocationLoad(folder_error, sizeof(folder_error)));
  CHECK(!SDL_strcmp(FZeroSaveDirectory(), save_folder));
  CHECK(FZeroSaveLocationSelect("", folder_error, sizeof(folder_error)));
  const char *windows_other = "[KeyMap]\r\n# Windows line endings\r\nPause = P\r\n";
  Write("windows.ini", "[Settings]\r\nVolume = 20\r\n[KeyMap]\r\n# Windows line endings\r\nPause = P\r\n");
  FZeroSettingsSave("windows.ini", &s);
  text = Read("windows.ini"); CHECK(strstr(text, windows_other)); free(text);
  Write("invalid.ini", "[Settings]\nVolume = -99\nWindowScale = 9000\n"
        "AudioFreq = 12345\nPlayer1Source = 10\nDeadzone1 = -5\n"
        "LinearFilter = junk\nSkipLauncher = 999999999999999999999999999999\n");
  FZeroSettingsInitDefault(&loaded); FZeroSettingsLoad("invalid.ini", &loaded);
  CHECK(loaded.volume == 0 && loaded.window_scale == 8);
  CHECK(loaded.audio_freq == 32000 && loaded.player_src[0] == 2);
  CHECK(loaded.deadzone[0] == 0 && loaded.skip_launcher == 0 && loaded.linear_filter == 0);
}
static void TestLauncherSettings(void) {
  FZeroSettings source; FZeroSettingsInitDefault(&source);
  source.fullscreen = 1; source.widescreen = 1; source.ignore_aspect = 1;
  source.visual_style = 3; source.show_fps = 1;
  source.window_scale = 8; source.volume = 65;
  source.player_src[0] = 2; source.deadzone[0] = 35;
  RecompLauncherCSettings launcher;
  FZeroLauncherSettingsBegin(&source, &launcher);
  CHECK(launcher.fullscreen && launcher.widescreen && launcher.ignore_aspect);
  CHECK(launcher.window_scale == 8 && launcher.volume == 65);
  CHECK(FZeroLauncherExtraSettings()->visual_style == 3);
  CHECK(FZeroLauncherExtraSettings()->show_fps == 1);
  launcher.widescreen = 0; launcher.ignore_aspect = 0; launcher.window_scale = 7;
  launcher.linear_filter = 1; launcher.volume = 40;
  launcher.player_src[0] = 1; launcher.deadzone[0] = 20;
  FZeroLauncherExtraSettings()->visual_style = 2;
  FZeroLauncherExtraSettings()->show_fps = 0;
  /* Launcher edits do not affect the running/saved settings until Play. */
  CHECK(source.widescreen == 1 && source.visual_style == 3 && source.show_fps == 1);
  FZeroLauncherSettingsAccept(&source, &launcher);
  FZeroSettingsSave("launcher-roundtrip.ini", &source);
  FZeroSettings loaded; FZeroSettingsInitDefault(&loaded);
  FZeroSettingsLoad("launcher-roundtrip.ini", &loaded);
  CHECK(loaded.fullscreen && !loaded.widescreen && !loaded.ignore_aspect);
  CHECK(loaded.visual_style == 2 && loaded.show_fps == 0);
  CHECK(loaded.window_scale == 7 && loaded.linear_filter == 1 && loaded.volume == 40);
  CHECK(loaded.player_src[0] == 1 && loaded.deadzone[0] == 20);
  /* Reopening also discards any cancelled extra-field edits. */
  FZeroLauncherExtraSettings()->visual_style = 0;
  FZeroLauncherSettingsBegin(&loaded, &launcher);
  CHECK(FZeroLauncherExtraSettings()->visual_style == 2);
  loaded.widescreen = 2;
  FZeroLauncherSettingsBegin(&loaded, &launcher);
  CHECK(launcher.widescreen == 1 && FZeroLauncherExtraSettings()->aspect_ratio == 2);
  FZeroLauncherSettingsAccept(&source, &launcher);
  FZeroSettingsSave("launcher-roundtrip.ini", &source);
  FZeroSettingsLoad("launcher-roundtrip.ini", &loaded);
  CHECK(source.widescreen == 2 && loaded.widescreen == 2);
  FZeroLauncherExtraSettings()->aspect_ratio = 0;
  FZeroLauncherSettingsBegin(&loaded, &launcher);
  CHECK(FZeroLauncherExtraSettings()->aspect_ratio == 2);
}

static void TestBindings(void) {
  uint32_t map[SDL_NUM_SCANCODES];
  FZeroKeyBindsDefaults(map, SDL_NUM_SCANCODES);
  Write("keybinds.ini", "[player1]\nb = None\na = C\nstart = C\n"
        "up = InvalidScancode\n[player2]\na = V\n");
  FZeroKeyBindsLoad("keybinds.ini", map, SDL_NUM_SCANCODES);
  CHECK(map[SDL_SCANCODE_Z] == 0 && map[SDL_SCANCODE_X] == 0);
  CHECK(map[SDL_SCANCODE_RETURN] == 0);
  CHECK(map[SDL_SCANCODE_C] == (0x100 | 0x008));
  CHECK(map[SDL_SCANCODE_V] == 0 && map[SDL_SCANCODE_UP] == 0x010);
}
static void TestSaveMigration(void) {
  remove("saves/save.srm"); /* Only this test target's isolated synthetic save. */
  Write("legacy.srm", "synthetic save data");
  FZeroMigrateLegacySave("legacy.srm");
  char *text = Read("saves/save.srm"); CHECK(!strcmp(text, "synthetic save data")); free(text);
  Write("legacy.srm", "different data");
  FZeroMigrateLegacySave("legacy.srm");
  text = Read("saves/save.srm"); CHECK(!strcmp(text, "synthetic save data")); free(text);
  text = Read("legacy.srm"); CHECK(!strcmp(text, "different data")); free(text);
}
static int Key(FZeroRuntimeUi *rt, SDL_Scancode key, int down) {
  SDL_Event e = {0}; e.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
  e.key.scancode = key;
  e.key.key = SDL_GetKeyFromName(SDL_GetScancodeName(key));
  return FZeroRuntimeUiHandleEvent(rt, &e);
}
static int Button(FZeroRuntimeUi *rt, int button, int down) {
  SDL_Event e = {0}; e.type = down ? SDL_EVENT_GAMEPAD_BUTTON_DOWN : SDL_EVENT_GAMEPAD_BUTTON_UP;
  e.gbutton.button = (Uint8)button;
  return FZeroRuntimeUiHandleEvent(rt, &e);
}
/* Unlike the game loop, these tests do not poll events each frame. Settle
 * native window changes and let the GPU swapchain catch up before readback. */
static void SettleWindow(SDL_Window *window, SDL_Renderer *renderer) {
  CHECK(SDL_SyncWindow(window));
  SDL_PumpEvents();
  CHECK(SDL_RenderPresent(renderer));
}

static void TestGuideMenu(FZeroSettings *settings, SDL_Window *window,
                          SDL_Renderer *renderer, SDL_Texture *texture) {
  FZeroRuntimeUi *rt = FZeroRuntimeUiCreate(settings, window, renderer, texture, NULL);
  CHECK(rt);
  /* View and Menu alone still pass through for SNES Select and Start. */
  CHECK(!Button(rt, SDL_GAMEPAD_BUTTON_BACK, 1));
  CHECK(!Button(rt, SDL_GAMEPAD_BUTTON_BACK, 0));
  CHECK(!Button(rt, SDL_GAMEPAD_BUTTON_START, 1));
  CHECK(!Button(rt, SDL_GAMEPAD_BUTTON_START, 0));
  CHECK(!FZeroRuntimeUiIsOpen(rt));
  CHECK(Button(rt, SDL_GAMEPAD_BUTTON_GUIDE, 0)); CHECK(!FZeroRuntimeUiIsOpen(rt));
  CHECK(Button(rt, SDL_GAMEPAD_BUTTON_GUIDE, 1)); CHECK(FZeroRuntimeUiIsOpen(rt));
  CHECK(Button(rt, SDL_GAMEPAD_BUTTON_GUIDE, 1)); CHECK(FZeroRuntimeUiIsOpen(rt));
  CHECK(Button(rt, SDL_GAMEPAD_BUTTON_GUIDE, 0)); CHECK(FZeroRuntimeUiIsOpen(rt));
  Key(rt, SDL_SCANCODE_RETURN, 1); /* Guide also resumes from a settings page. */
  CHECK(Button(rt, SDL_GAMEPAD_BUTTON_GUIDE, 1)); CHECK(!FZeroRuntimeUiIsOpen(rt));
  CHECK(Button(rt, SDL_GAMEPAD_BUTTON_GUIDE, 1)); CHECK(!FZeroRuntimeUiIsOpen(rt));
  CHECK(Button(rt, SDL_GAMEPAD_BUTTON_GUIDE, 0)); CHECK(!FZeroRuntimeUiIsOpen(rt));
  Key(rt, SDL_SCANCODE_F1, 1);
  CHECK(Button(rt, SDL_GAMEPAD_BUTTON_GUIDE, 1)); CHECK(!FZeroRuntimeUiIsOpen(rt));
  FZeroRuntimeUiResetPad(rt); /* Disconnection/focus loss must not latch Guide. */
  CHECK(Button(rt, SDL_GAMEPAD_BUTTON_GUIDE, 1)); CHECK(FZeroRuntimeUiIsOpen(rt));
  CHECK(Button(rt, SDL_GAMEPAD_BUTTON_GUIDE, 0)); CHECK(FZeroRuntimeUiIsOpen(rt));
  CHECK(!FZeroRuntimeUiQuitRequested(rt));
  FZeroRuntimeUiDestroy(rt);
}

static Uint8 MenuRed(SDL_Surface *pixels, int x, int y) {
  Uint8 r, g, b, a;
  CHECK(SDL_ReadSurfacePixel(pixels, x, y, &r, &g, &b, &a));
  return r;
}

static void TestMenuScaling(FZeroRuntimeUi *rt, SDL_Window *window,
                           SDL_Renderer *renderer, FZeroImGui *ig) {
  /* Real desktops can constrain large windows. Use the headless SDL renderer
   * to resize the same open menu across the full range in both directions. */
  if (strcmp(SDL_GetCurrentVideoDriver(), "dummy")) return;
  static const struct { int w, h, panel_w, panel_h; } cases[] = {
    {1920, 1080, 1170, 1008}, {3840, 2160, 2340, 2016},
    {1280, 720, 780, 672}, {5120, 1440, 1560, 1344},
    {2560, 2304, 2340, 2040}, {1920, 1080, 1170, 1008},
  };
  int old_w, old_h;
  CHECK(SDL_GetWindowSize(window, &old_w, &old_h));
  for (size_t i = 0; i < SDL_arraysize(cases); ++i) {
    int w = cases[i].w, h = cases[i].h;
    int left = (w - cases[i].panel_w) / 2, top = (h - cases[i].panel_h) / 2;
    float scale = cases[i].panel_w / 780.0f;
    CHECK(SDL_SetWindowSize(window, w, h));
    SettleWindow(window, renderer);
    /* Establish the pointer at (0, 0) and settle the new layout. */
    SDL_Event mouse = {0};
    mouse.type = SDL_EVENT_MOUSE_MOTION;
    mouse.motion.windowID = SDL_GetWindowID(window);
    fzero_imgui_process_event(ig, &mouse);
    fzero_imgui_render_overlay(ig, rt, renderer, 0, 0);
    CHECK(SDL_RenderPresent(renderer));
    FZeroRuntimeUiSelectQuit(rt, 0);
    mouse.motion.x = (float)(left + cases[i].panel_w / 10);
    mouse.motion.y = top + 300.0f * scale; /* Inside the Quit row. */
    fzero_imgui_process_event(ig, &mouse);
    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    SDL_RenderClear(renderer);
    fzero_imgui_render_overlay(ig, rt, renderer, 0, 0);
    CHECK(!SDL_RenderViewportSet(renderer));
    CHECK(SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED));
    SDL_Surface *pixels = SDL_RenderReadPixels(renderer, NULL); CHECK(pixels);
    CHECK(pixels->w == w && pixels->h == h);
    /* The dark panel must start and end at the expected margins. */
    Uint8 outside = MenuRed(pixels, 0, 0);
    CHECK(MenuRed(pixels, left - 4, h/2) == outside);
    CHECK(MenuRed(pixels, left + 4, h/2) < outside);
    CHECK(MenuRed(pixels, w - left - 4, h/2) < outside);
    CHECK(MenuRed(pixels, w - left + 4, h/2) == outside);
    CHECK(MenuRed(pixels, w/2, top - 4) == outside);
    CHECK(MenuRed(pixels, w/2, top + 4) < outside);
    CHECK(MenuRed(pixels, w/2, h - top - 4) < outside);
    CHECK(MenuRed(pixels, w/2, h - top + 4) == outside);
    /* Count rows of ink in the title. Allow for both Lato and the fallback. */
    int title_rows = 0;
    for (int y = top + (int)(22 * scale); y < top + 46 * scale; ++y) {
      for (int x = left + (int)(24 * scale); x < left + 90 * scale; ++x) {
        if (MenuRed(pixels, x, y) > 80) {
          ++title_rows;
          break;
        }
      }
    }
    CHECK(title_rows >= 9 * scale && title_rows <= 18 * scale);
#if SDL_VERSION_ATLEAST(3, 4, 0)
    if (w == 3840) CHECK(SDL_SavePNG(pixels, "sidebar-4k.png"));
    if (i == 0) CHECK(SDL_SavePNG(pixels, "sidebar-1080p.png"));
#endif
    SDL_DestroySurface(pixels);
    FZeroRuntimeUiRestoreRendererState(rt, renderer);
    CHECK(SDL_RenderPresent(renderer));
    CHECK(FZeroRuntimeUiQuitIsSelected(rt) && !FZeroRuntimeUiQuitRequested(rt));
  }
  FZeroRuntimeUiSelectQuit(rt, 0);
  CHECK(SDL_SetWindowSize(window, old_w, old_h));
  SettleWindow(window, renderer);
}

static void TestSidebarQuit(FZeroSettings *settings, SDL_Window *window,
                            SDL_Renderer *renderer, SDL_Texture *texture,
                            FZeroImGui *ig) {
  FZeroRuntimeUi *rt = FZeroRuntimeUiCreate(settings, window, renderer, texture, NULL);
  CHECK(rt);
  FZeroRuntimeUiRequestQuit(rt); CHECK(!FZeroRuntimeUiQuitRequested(rt));
  CHECK(Key(rt, SDL_SCANCODE_ESCAPE, 1)); CHECK(FZeroRuntimeUiIsOpen(rt));
  CHECK(Key(rt, SDL_SCANCODE_ESCAPE, 0)); CHECK(FZeroRuntimeUiIsOpen(rt));
  CHECK(!FZeroRuntimeUiQuitIsSelected(rt) && !FZeroRuntimeUiQuitRequested(rt));
  SDL_Event repeat = {0}; repeat.type = SDL_EVENT_KEY_DOWN; repeat.key.repeat = true;
  repeat.key.scancode = SDL_SCANCODE_ESCAPE;
  CHECK(FZeroRuntimeUiHandleEvent(rt, &repeat)); CHECK(FZeroRuntimeUiIsOpen(rt));
  Key(rt, SDL_SCANCODE_RETURN, 1); /* Enter the existing Display settings. */
  Key(rt, SDL_SCANCODE_BACKSPACE, 1); /* Return to the sidebar. */
  Key(rt, SDL_SCANCODE_ESCAPE, 1); CHECK(!FZeroRuntimeUiIsOpen(rt));
  Key(rt, SDL_SCANCODE_F1, 1); CHECK(FZeroRuntimeUiIsOpen(rt));
  /* Capture the shared settings menu at wide and compact window sizes. */
  for (int compact = 0; compact < 2; ++compact) {
    CHECK(SDL_SetWindowSize(window, compact ? 398 : 800, compact ? 448 : 700));
    SettleWindow(window, renderer);
    for (int frame = 0; frame < 2; ++frame) {
      SDL_SetRenderDrawColor(renderer, 20, 40, 60, 255);
      SDL_RenderClear(renderer);
      fzero_imgui_render_overlay(ig, rt, renderer, 0, 0);
      CHECK(FZeroRuntimeUiIsOpen(rt) && !FZeroRuntimeUiQuitRequested(rt));
      CHECK(!SDL_RenderViewportSet(renderer));
      if (frame == 1) {
        CHECK(SDL_SetRenderLogicalPresentation(renderer, 0, 0,
            SDL_LOGICAL_PRESENTATION_DISABLED));
        SDL_Surface *pixels = SDL_RenderReadPixels(renderer, NULL); CHECK(pixels);
        CHECK(SDL_SaveBMP(pixels, compact ? "sidebar-small.bmp" : "sidebar-normal.bmp"));
        SDL_DestroySurface(pixels);
        FZeroRuntimeUiRestoreRendererState(rt, renderer);
      }
      CHECK(SDL_RenderPresent(renderer));
    }
  }
  /* Quit follows the four settings sections. Merely selecting it is harmless. */
  for (int i = 0; i < 4; ++i) Key(rt, SDL_SCANCODE_DOWN, 1);
  CHECK(FZeroRuntimeUiQuitIsSelected(rt) && !FZeroRuntimeUiQuitRequested(rt));
  repeat.key.scancode = SDL_SCANCODE_RETURN;
  CHECK(FZeroRuntimeUiHandleEvent(rt, &repeat)); CHECK(!FZeroRuntimeUiQuitRequested(rt));
  CHECK(Key(rt, SDL_SCANCODE_RETURN, 0)); CHECK(!FZeroRuntimeUiQuitRequested(rt));
  Key(rt, SDL_SCANCODE_UP, 1); CHECK(!FZeroRuntimeUiQuitIsSelected(rt)); /* System. */
  Key(rt, SDL_SCANCODE_DOWN, 1); CHECK(FZeroRuntimeUiQuitIsSelected(rt));
  Key(rt, SDL_SCANCODE_DOWN, 1); CHECK(!FZeroRuntimeUiQuitIsSelected(rt)); /* Display. */
  Key(rt, SDL_SCANCODE_UP, 1); CHECK(FZeroRuntimeUiQuitIsSelected(rt));
  Key(rt, SDL_SCANCODE_ESCAPE, 1); CHECK(!FZeroRuntimeUiIsOpen(rt));
  Key(rt, SDL_SCANCODE_F1, 1); CHECK(!FZeroRuntimeUiQuitIsSelected(rt));
  Key(rt, SDL_SCANCODE_UP, 1); Key(rt, SDL_SCANCODE_RETURN, 1);
  CHECK(FZeroRuntimeUiQuitRequested(rt)); /* No confirmation or second activation. */
  FZeroRuntimeUiDestroy(rt);

  rt = FZeroRuntimeUiCreate(settings, window, renderer, texture, NULL); CHECK(rt);
  CHECK(!Button(rt, SDL_GAMEPAD_BUTTON_BACK, 1));
  Button(rt, SDL_GAMEPAD_BUTTON_START, 1); CHECK(FZeroRuntimeUiIsOpen(rt));
  Button(rt, SDL_GAMEPAD_BUTTON_START, 0); Button(rt, SDL_GAMEPAD_BUTTON_BACK, 0);
  Button(rt, SDL_GAMEPAD_BUTTON_SOUTH, 1); /* Display. */
  Button(rt, SDL_GAMEPAD_BUTTON_EAST, 1); /* Sidebar. */
  for (int i = 0; i < 4; ++i) Button(rt, SDL_GAMEPAD_BUTTON_DPAD_DOWN, 1);
  CHECK(FZeroRuntimeUiQuitIsSelected(rt));
  Button(rt, SDL_GAMEPAD_BUTTON_SOUTH, 1); CHECK(FZeroRuntimeUiQuitRequested(rt));
  FZeroRuntimeUiDestroy(rt);

  /* Mouse focus and click use the same host action as keyboard and gamepad. */
  rt = FZeroRuntimeUiCreate(settings, window, renderer, texture, NULL); CHECK(rt);
  FZeroRuntimeUiOpen(rt);
  FZeroRuntimeUiSelectQuit(rt, 1);
  CHECK(FZeroRuntimeUiQuitIsSelected(rt) && !FZeroRuntimeUiQuitRequested(rt));
  FZeroRuntimeUiSelectQuit(rt, 0); CHECK(!FZeroRuntimeUiQuitIsSelected(rt));
  FZeroRuntimeUiRequestQuit(rt); CHECK(FZeroRuntimeUiQuitRequested(rt));
  FZeroRuntimeUiDestroy(rt);

  /* Exercise the patched renderer with real ImGui mouse events. Coordinates
   * are inside the Quit row at the fixed 800x700 sidebar layout above. */
  rt = FZeroRuntimeUiCreate(settings, window, renderer, texture, NULL); CHECK(rt);
  FZeroRuntimeUiOpen(rt);
  CHECK(SDL_SetWindowSize(window, 800, 700)); SettleWindow(window, renderer);
  for (int frame = 0; frame < 2; ++frame) {
    SDL_RenderClear(renderer);
    fzero_imgui_render_overlay(ig, rt, renderer, 0, 0);
    CHECK(SDL_RenderPresent(renderer));
  }
  SDL_Event mouse = {0}; mouse.type = SDL_EVENT_MOUSE_MOTION;
  mouse.motion.windowID = SDL_GetWindowID(window);
  /* The first valid position establishes ImGui's pointer history. */
  for (int y = 324; y <= 325; ++y) {
    mouse.motion.x = 100; mouse.motion.y = y;
    fzero_imgui_process_event(ig, &mouse);
    SDL_RenderClear(renderer);
    fzero_imgui_render_overlay(ig, rt, renderer, 0, 0);
    CHECK(SDL_RenderPresent(renderer));
  }
  CHECK(FZeroRuntimeUiQuitIsSelected(rt) && !FZeroRuntimeUiQuitRequested(rt));
  Key(rt, SDL_SCANCODE_UP, 1); /* A stationary pointer must not steal focus. */
  SDL_RenderClear(renderer);
  fzero_imgui_render_overlay(ig, rt, renderer, 0, 0);
  CHECK(!FZeroRuntimeUiQuitIsSelected(rt) && !FZeroRuntimeUiQuitRequested(rt));
  CHECK(SDL_RenderPresent(renderer));
  Key(rt, SDL_SCANCODE_DOWN, 1); CHECK(FZeroRuntimeUiQuitIsSelected(rt));
  for (int down = 1; down >= 0; --down) {
    mouse.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    mouse.button.windowID = SDL_GetWindowID(window);
    mouse.button.button = SDL_BUTTON_LEFT; mouse.button.down = down;
    mouse.button.x = 100; mouse.button.y = 325;
    fzero_imgui_process_event(ig, &mouse);
    SDL_RenderClear(renderer);
    fzero_imgui_render_overlay(ig, rt, renderer, 0, 0);
    CHECK(SDL_RenderPresent(renderer));
  }
  CHECK(FZeroRuntimeUiQuitRequested(rt));
  FZeroRuntimeUiDestroy(rt);
}

/* Both fonts must leave clear space between the hint or status and Resume. */
static void CheckMenuFooter(SDL_Surface *pixels, int top, int gap_x) {
  int left = 0, right = 0;
  for (int y = top; y < top + 18; ++y) {
    for (int x = 0; x < pixels->w; ++x) {
      if (MenuRed(pixels, x, y) <= 80) continue;
      if (x < gap_x) ++left;
      else if (x >= gap_x + 8) ++right;
      else CHECK(0 && "text overlaps the gap before Resume");
    }
  }
  CHECK(left > 0 && right > 0);
}

static void MenuFrame(FZeroImGui *ig, FZeroRuntimeUi *rt, SDL_Renderer *renderer,
                      const char *capture) {
  SDL_SetRenderDrawColor(renderer, 20, 40, 60, 255);
  SDL_RenderClear(renderer);
  fzero_imgui_render_overlay(ig, rt, renderer, 1, 60.0);
  if (capture) {
    CHECK(SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED));
    SDL_Surface *pixels = SDL_RenderReadPixels(renderer, NULL); CHECK(pixels);
    CHECK(SDL_SaveBMP(pixels, capture));
    if (pixels->w == 256 && pixels->h == 224) CheckMenuFooter(pixels, 196, 174);
    if (pixels->w == 398 && pixels->h == 448) CheckMenuFooter(pixels, 409, 301);
    SDL_DestroySurface(pixels);
    FZeroRuntimeUiRestoreRendererState(rt, renderer);
  }
  CHECK(SDL_RenderPresent(renderer));
}

static void MenuClick(FZeroImGui *ig, FZeroRuntimeUi *rt, SDL_Window *window,
                      SDL_Renderer *renderer, float x, float y) {
  SDL_Event e = {0};
  e.type = SDL_EVENT_MOUSE_MOTION;
  e.motion.windowID = SDL_GetWindowID(window);
  e.motion.x = x; e.motion.y = y;
  fzero_imgui_process_event(ig, &e);
  MenuFrame(ig, rt, renderer, NULL);
  for (int down = 1; down >= 0; --down) {
    e.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    e.button.windowID = SDL_GetWindowID(window);
    e.button.button = SDL_BUTTON_LEFT; e.button.down = down;
    e.button.x = x; e.button.y = y;
    fzero_imgui_process_event(ig, &e);
    MenuFrame(ig, rt, renderer, NULL);
  }
}

static void TestSmallWindows(SDL_Window *window, SDL_Renderer *renderer,
                             SDL_Texture *texture) {
  FZeroImGui *ig = fzero_imgui_create(window, renderer); CHECK(ig);
  const char *captures[] = {"menu-original.bmp", "menu-wide.bmp", "menu-ultra.bmp"};
  for (int aspect = 0; aspect < 3; ++aspect) {
    FZeroSettings s; FZeroSettingsInitDefault(&s);
    s.fullscreen = 0; s.window_scale = 1; s.widescreen = aspect;
    int width = FZeroDisplayWidth(aspect);
    CHECK(SDL_SetWindowSize(window, width, 224)); SettleWindow(window, renderer);
    FZeroRuntimeUi *rt = FZeroRuntimeUiCreate(&s, window, renderer, texture, NULL); CHECK(rt);
    FZeroRuntimeUiOpen(rt);
    MenuFrame(ig, rt, renderer, NULL);
    MenuFrame(ig, rt, renderer, aspect == 0 ? "menu-sections.bmp" : NULL);
    CHECK(Button(rt, SDL_GAMEPAD_BUTTON_SOUTH, 1));
    MenuFrame(ig, rt, renderer, NULL);
    CHECK(Button(rt, SDL_GAMEPAD_BUTTON_DPAD_UP, 1)); /* Wrap to FPS Readout. */
    MenuFrame(ig, rt, renderer, NULL);
    MenuFrame(ig, rt, renderer, captures[aspect]);
    CHECK(Key(rt, SDL_SCANCODE_RIGHT, 1)); CHECK(s.show_fps);
    MenuFrame(ig, rt, renderer, aspect == 0 ? "menu-saved.bmp" : NULL);
    /* A mouse can turn the last setting off and increase Window Scale. */
    MenuClick(ig, rt, window, renderer, width - 50.0f, 175);
    CHECK(!s.show_fps);
    MenuClick(ig, rt, window, renderer, width - 28.0f, 87);
    CHECK(s.window_scale == 2);
    SettleWindow(window, renderer);
    MenuFrame(ig, rt, renderer, NULL);
    MenuFrame(ig, rt, renderer, aspect == 1 ? "menu-double.bmp" : NULL);
    if (aspect == 1) {
      /* At 796x448 the sidebar stays put while the items scroll. */
      for (int i = 0; i < 4; ++i) CHECK(Key(rt, SDL_SCANCODE_DOWN, 1));
      MenuFrame(ig, rt, renderer, NULL);
      MenuFrame(ig, rt, renderer, "menu-scrolled.bmp");
      /* This point was on Linear Filter before the selected row scrolled up. */
      MenuClick(ig, rt, window, renderer, 275, 354);
      CHECK(s.show_fps);
      for (int i = 0; i < 4; ++i) CHECK(Key(rt, SDL_SCANCODE_UP, 1));
    }
    CHECK(Key(rt, SDL_SCANCODE_LEFT, 1)); CHECK(s.window_scale == 1);
    SettleWindow(window, renderer);
    MenuFrame(ig, rt, renderer, NULL);
    MenuFrame(ig, rt, renderer, aspect == 0 ? "menu-return.bmp" : NULL);
    if (!aspect) {
      MenuClick(ig, rt, window, renderer, 30, 15); /* Back */
      MenuFrame(ig, rt, renderer, NULL);
      MenuClick(ig, rt, window, renderer, 35, 44); /* Display */
      MenuFrame(ig, rt, renderer, NULL);
      CHECK(Button(rt, SDL_GAMEPAD_BUTTON_DPAD_UP, 1));
      CHECK(Button(rt, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, 1));
      CHECK(s.show_fps);
    }
    MenuClick(ig, rt, window, renderer, width - 35.0f, 206);
    CHECK(!FZeroRuntimeUiIsOpen(rt) && !FZeroRuntimeUiQuitRequested(rt));
    FZeroRuntimeUiDestroy(rt);
  }
  /* Reproduce the original overlap with both a hint and a notification.
   * Clicking Resume must still work with the message on screen. */
  FZeroSettings s; FZeroSettingsInitDefault(&s);
  s.fullscreen = 0;
  FZeroRuntimeUi *rt = FZeroRuntimeUiCreate(&s, window, renderer, texture, NULL); CHECK(rt);
  FZeroRuntimeUiOpen(rt);
  CHECK(SDL_SetWindowSize(window, 398, 448)); SettleWindow(window, renderer);
  MenuFrame(ig, rt, renderer, NULL);
  MenuFrame(ig, rt, renderer, "menu-compact.bmp");
  CHECK(Key(rt, SDL_SCANCODE_RETURN, 1));
  CHECK(Key(rt, SDL_SCANCODE_UP, 1));
  MenuFrame(ig, rt, renderer, NULL);
  MenuFrame(ig, rt, renderer, NULL);
  MenuFrame(ig, rt, renderer, "menu-compact-items.bmp");
  fzero_imgui_notify_screenshot(ig, 1);
  MenuFrame(ig, rt, renderer, "menu-compact-notice.bmp");
  MenuClick(ig, rt, window, renderer, 345, 417);
  CHECK(!FZeroRuntimeUiIsOpen(rt));
  CHECK(SDL_SetWindowSize(window, 256, 224)); SettleWindow(window, renderer);
  FZeroRuntimeUiOpen(rt);
  fzero_imgui_notify_screenshot(ig, 0);
  MenuFrame(ig, rt, renderer, NULL);
  MenuFrame(ig, rt, renderer, "menu-original-notice.bmp");
  MenuClick(ig, rt, window, renderer, 220, 206);
  CHECK(!FZeroRuntimeUiIsOpen(rt));
  FZeroRuntimeUiDestroy(rt);
  fzero_imgui_destroy(ig);
}

static void TestMenu(void) {
  Write("config.ini", "[KeyMap]\nDisplayPerf = F\n");
  FZeroSettings s; FZeroSettingsInitDefault(&s);
  /* These transition checks start from the native, unfiltered view. */
  s.fullscreen = s.ignore_aspect = s.widescreen = s.visual_style = 0;
  /* With keyboard focus, ImGui polls the desktop pointer and overwrites the
   * synthetic mouse positions in TestSidebarQuit. */
  SDL_Window *window = SDL_CreateWindow("Synthetic UI test", 768, 672,
      getenv("FZERO_TEST_GPU") ? SDL_WINDOW_NOT_FOCUSABLE : SDL_WINDOW_HIDDEN);
  CHECK(window);
  /* Exercise the same renderer selection as the game, including GPU runs. */
  FZeroPresentation *presentation = FZeroPresentationCreate(window, false); CHECK(presentation);
  SDL_Renderer *renderer = FZeroPresentationRenderer(presentation); CHECK(renderer);
  SettleWindow(window, renderer);
  SDL_Texture *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
      SDL_TEXTUREACCESS_STREAMING, 256, 224); CHECK(texture);
  FZeroRuntimeUi *rt = FZeroRuntimeUiCreate(&s, window, renderer, texture, NULL); CHECK(rt);
  FZeroImGui *ig = fzero_imgui_create(window, renderer); CHECK(ig);
  CHECK(!FZeroRuntimeUiTakeScreenshotRequest(rt));
  CHECK(Key(rt, SDL_SCANCODE_F12, 1));
  CHECK(FZeroRuntimeUiTakeScreenshotRequest(rt));
  CHECK(!FZeroRuntimeUiTakeScreenshotRequest(rt));
  CHECK(Key(rt, SDL_SCANCODE_F12, 0));
  SDL_Event shot_repeat = {0}; shot_repeat.type = SDL_EVENT_KEY_DOWN;
  shot_repeat.key.scancode = SDL_SCANCODE_F12; shot_repeat.key.repeat = true;
  CHECK(FZeroRuntimeUiHandleEvent(rt, &shot_repeat));
  CHECK(!FZeroRuntimeUiTakeScreenshotRequest(rt));
  shot_repeat.key.repeat = false; shot_repeat.key.mod = SDL_KMOD_SHIFT;
  CHECK(FZeroRuntimeUiHandleEvent(rt, &shot_repeat));
  CHECK(!FZeroRuntimeUiTakeScreenshotRequest(rt));
  CHECK(Key(rt, SDL_SCANCODE_F, 1)); CHECK(s.show_fps);
  CHECK(Key(rt, SDL_SCANCODE_F, 0)); CHECK(s.show_fps);
  SDL_Event repeat = {0}; repeat.type = SDL_EVENT_KEY_DOWN;
  repeat.key.scancode = SDL_SCANCODE_F; repeat.key.key = SDLK_F;
  repeat.key.repeat = true;
  CHECK(FZeroRuntimeUiHandleEvent(rt, &repeat)); CHECK(s.show_fps);
  FZeroSettings saved; FZeroSettingsInitDefault(&saved);
  FZeroSettingsLoad("config.ini", &saved); CHECK(saved.show_fps);
  CHECK(Key(rt, SDL_SCANCODE_F, 1)); CHECK(!s.show_fps);
  /* The counter must draw with the menu closed, then disappear completely. */
  for (int show = 1; show >= 0; --show) {
    FZeroRuntimeUiReapplyLogicalPresentation(renderer, &s);
    SDL_SetRenderDrawColor(renderer, 20, 40, 60, 255);
    SDL_RenderClear(renderer);
    fzero_imgui_render_overlay(ig, rt, renderer, show, 60.0);
    CHECK(!FZeroRuntimeUiIsOpen(rt));
    CHECK(!SDL_RenderViewportSet(renderer));
    SDL_Surface *raw = SDL_RenderReadPixels(renderer, NULL); CHECK(raw);
    SDL_Surface *pixels = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888); CHECK(pixels);
    int changed = 0;
    for (int y = 8; y < 40; ++y) {
      Uint32 *row = (Uint32 *)((Uint8 *)pixels->pixels + y * pixels->pitch);
      for (int x = 8; x < 150; ++x)
        if ((row[x] & 0xffffff) != 0x14283c) ++changed;
    }
    CHECK(show ? changed > 100 : changed == 0);
    SDL_DestroySurface(pixels); SDL_DestroySurface(raw);
    CHECK(SDL_RenderPresent(renderer));
  }
  CHECK(!Key(rt, SDL_SCANCODE_RETURN, 1));
  CHECK(!Key(rt, SDL_SCANCODE_UP, 1));
  CHECK(!Button(rt, SDL_GAMEPAD_BUTTON_START, 1));
  CHECK(!Button(rt, SDL_GAMEPAD_BUTTON_START, 0));
  CHECK(Key(rt, SDL_SCANCODE_F1, 1)); CHECK(FZeroRuntimeUiIsOpen(rt));
  CHECK(Key(rt, SDL_SCANCODE_F12, 1));
  CHECK(FZeroRuntimeUiTakeScreenshotRequest(rt));
  CHECK(FZeroRuntimeUiIsOpen(rt));
  CHECK(Key(rt, SDL_SCANCODE_Z, 1)); CHECK(Key(rt, SDL_SCANCODE_Z, 0));
  CHECK(Key(rt, SDL_SCANCODE_F1, 0));
  for (int i = 0; i < 3; ++i) {
    FZeroRuntimeUiReapplyLogicalPresentation(renderer, &s);
    SDL_SetRenderDrawColor(renderer, 20, 40, 60, 255);
    SDL_RenderClear(renderer);
    fzero_imgui_render_overlay(ig, rt, renderer, 1, 60.0);
    int w, h; SDL_RendererLogicalPresentation mode;
    CHECK(SDL_GetRenderLogicalPresentation(renderer, &w, &h, &mode));
    CHECK(w == 256 && h == 224 && mode == SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    CHECK(!SDL_RenderViewportSet(renderer));
    SDL_Surface *pixels = SDL_RenderReadPixels(renderer, NULL); CHECK(pixels);
    SDL_DestroySurface(pixels);
    CHECK(SDL_RenderPresent(renderer));
  }
  TestMenuScaling(rt, window, renderer, ig);
  CHECK(Key(rt, SDL_SCANCODE_F1, 1)); CHECK(!FZeroRuntimeUiIsOpen(rt));
  /* Display menu toggle applies and persists through the normal callbacks. */
  Key(rt, SDL_SCANCODE_F1, 1);
  Key(rt, SDL_SCANCODE_RETURN, 1);
  for (int i = 0; i < 6; ++i) Key(rt, SDL_SCANCODE_DOWN, 1);
  Key(rt, SDL_SCANCODE_RIGHT, 1);
  CHECK(s.show_fps);
  FZeroSettingsLoad("config.ini", &saved); CHECK(saved.show_fps);
  Key(rt, SDL_SCANCODE_UP, 1); Key(rt, SDL_SCANCODE_UP, 1);
  Key(rt, SDL_SCANCODE_RIGHT, 1); CHECK(s.visual_style == 0); /* no shader */
  FZeroRuntimeUiSetEnhancedAvailable(rt, 1);
  Key(rt, SDL_SCANCODE_RIGHT, 1); CHECK(s.visual_style == 1);
  FZeroSettingsLoad("config.ini", &saved); CHECK(saved.visual_style == 1);
  Key(rt, SDL_SCANCODE_RIGHT, 1); CHECK(s.visual_style == 2);
  FZeroSettingsLoad("config.ini", &saved); CHECK(saved.visual_style == 2);
  Key(rt, SDL_SCANCODE_RIGHT, 1); CHECK(s.visual_style == 3);
  FZeroSettingsLoad("config.ini", &saved); CHECK(saved.visual_style == 3);
  Key(rt, SDL_SCANCODE_LEFT, 1); CHECK(s.visual_style == 2);
  Key(rt, SDL_SCANCODE_LEFT, 1); CHECK(s.visual_style == 1);
  Key(rt, SDL_SCANCODE_LEFT, 1); CHECK(s.visual_style == 0);
  FZeroSettingsLoad("config.ini", &saved); CHECK(saved.visual_style == 0);
  for (int i = 0; i < 3; ++i) Key(rt, SDL_SCANCODE_UP, 1);
  Key(rt, SDL_SCANCODE_RIGHT, 1); CHECK(s.widescreen);
  FZeroSettingsLoad("config.ini", &saved); CHECK(saved.widescreen);
  int wide_w,wide_h; SDL_RendererLogicalPresentation wide_mode;
  CHECK(SDL_GetRenderLogicalPresentation(renderer,&wide_w,&wide_h,&wide_mode));
  CHECK(wide_w==FZERO_WIDE_WIDTH && wide_h==224);
  SettleWindow(window, renderer);
  fzero_imgui_render_overlay(ig, rt, renderer, 1, 60.0);
  CHECK(SDL_GetRenderLogicalPresentation(renderer,&wide_w,&wide_h,&wide_mode));
  CHECK(wide_w==FZERO_WIDE_WIDTH && !SDL_RenderViewportSet(renderer));
  Key(rt, SDL_SCANCODE_RIGHT, 1); CHECK(s.widescreen == 2);
  FZeroSettingsLoad("config.ini", &saved); CHECK(saved.widescreen == 2);
  CHECK(SDL_GetRenderLogicalPresentation(renderer,&wide_w,&wide_h,&wide_mode));
  CHECK(wide_w == FZERO_ULTRA_WIDTH && wide_h == 224);
  SettleWindow(window, renderer);
  fzero_imgui_render_overlay(ig, rt, renderer, 1, 60.0);
  CHECK(SDL_GetRenderLogicalPresentation(renderer,&wide_w,&wide_h,&wide_mode));
  CHECK(wide_w == FZERO_ULTRA_WIDTH && !SDL_RenderViewportSet(renderer));
  Key(rt, SDL_SCANCODE_LEFT, 1); CHECK(s.widescreen == 1);
  Key(rt, SDL_SCANCODE_LEFT, 1); CHECK(!s.widescreen);
  SettleWindow(window, renderer);
  FZeroSettingsLoad("config.ini", &saved); CHECK(!saved.widescreen);
  CHECK(SDL_GetRenderLogicalPresentation(renderer,&wide_w,&wide_h,&wide_mode)); CHECK(wide_w==256);
  Key(rt, SDL_SCANCODE_F1, 1); CHECK(!FZeroRuntimeUiIsOpen(rt));
  CHECK(!Button(rt, SDL_GAMEPAD_BUTTON_BACK, 1));
  CHECK(Button(rt, SDL_GAMEPAD_BUTTON_START, 1)); CHECK(FZeroRuntimeUiIsOpen(rt));
  Key(rt, SDL_SCANCODE_F1, 1); CHECK(!FZeroRuntimeUiIsOpen(rt));
  FZeroRuntimeUiResetPad(rt);
  CHECK(!Button(rt, SDL_GAMEPAD_BUTTON_START, 1)); CHECK(!FZeroRuntimeUiIsOpen(rt));
  /* Use a fresh menu to exercise the public gamepad route to System/capture. */
  FZeroRuntimeUiDestroy(rt);
  rt = FZeroRuntimeUiCreate(&s, window, renderer, texture, NULL); CHECK(rt);
  FZeroRuntimeUiOpen(rt);
  for (int i = 0; i < 3; ++i) Button(rt, SDL_GAMEPAD_BUTTON_DPAD_DOWN, 1);
  Button(rt, SDL_GAMEPAD_BUTTON_SOUTH, 1);
  Button(rt, SDL_GAMEPAD_BUTTON_DPAD_DOWN, 1);
  Button(rt, SDL_GAMEPAD_BUTTON_SOUTH, 1);
  CHECK(FZeroRuntimeUiTakeScreenshotRequest(rt));
  CHECK(!FZeroRuntimeUiTakeScreenshotRequest(rt));
  CHECK(FZeroRuntimeUiIsOpen(rt));
  Key(rt, SDL_SCANCODE_F1, 1);
  CHECK(!fzero_imgui_has_notification(ig));
  fzero_imgui_notify_screenshot(ig, 1);
  CHECK(fzero_imgui_has_notification(ig));
  SDL_SetRenderDrawColor(renderer, 20, 40, 60, 255);
  SDL_RenderClear(renderer);
  fzero_imgui_render_overlay(ig, rt, renderer, 0, 0);
  SDL_Surface *notice_raw = SDL_RenderReadPixels(renderer, NULL); CHECK(notice_raw);
  SDL_Surface *notice = SDL_ConvertSurface(notice_raw, SDL_PIXELFORMAT_ARGB8888); CHECK(notice);
  int notice_changed = 0;
  for (int y = notice->h - 40; y < notice->h - 10; ++y) {
    Uint32 *row = (Uint32 *)((Uint8 *)notice->pixels + y * notice->pitch);
    for (int x = 8; x < 150; ++x) notice_changed += (row[x] & 0xffffff) != 0x14283c;
  }
  CHECK(notice_changed > 100);
  SDL_DestroySurface(notice); SDL_DestroySurface(notice_raw);
  CHECK(SDL_RenderPresent(renderer));
  FZeroRuntimeUiDestroy(rt);
  TestGuideMenu(&s, window, renderer, texture);
  TestSidebarQuit(&s, window, renderer, texture, ig);
  fzero_imgui_destroy(ig);
  TestSmallWindows(window, renderer, texture);
  SDL_DestroyTexture(texture); FZeroPresentationDestroy(presentation); SDL_DestroyWindow(window);
}
static void TestFps(void) {
  FZeroFrameRate rate; FZeroFrameRateInit(&rate, 1000000000);
  CHECK(rate.fps < 0);
  for (int i = 1; i <= 30; ++i)
    FZeroFrameRatePresent(&rate, 1000000000 + (uint64_t)i * 500000000 / 30);
  CHECK(rate.fps == 60.0);
  for (int i = 1; i <= 15; ++i)
    FZeroFrameRatePresent(&rate, 1500000000 + (uint64_t)i * 500000000 / 15);
  CHECK(rate.fps == 30.0);
  Write("fps-bind.ini", "[Settings]\nDisplayPerf = X\n");
  FZeroFpsHotkey hotkey = FZeroFpsHotkeyLoad("fps-bind.ini");
  CHECK(hotkey.key == SDLK_F && !hotkey.modifiers);
  Write("fps-bind.ini", "[KeyMap]\nDisplayPerf = Ctrl+Alt+Shift+F10 # saved by launcher\n");
  hotkey = FZeroFpsHotkeyLoad("fps-bind.ini");
  CHECK(hotkey.key == SDLK_F10);
  CHECK(hotkey.modifiers == (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_SHIFT));
  Write("config.ini", "[KeyMap]\nDisplayPerf = Ctrl+F10\n");
  FZeroSettings s; FZeroSettingsInitDefault(&s);
  FZeroRuntimeUi *rt = FZeroRuntimeUiCreate(&s, NULL, NULL, NULL, NULL); CHECK(rt);
  SDL_Event event = {0}; event.type = SDL_EVENT_KEY_DOWN;
  event.key.scancode = SDL_SCANCODE_F10; event.key.key = SDLK_F10;
  CHECK(!FZeroRuntimeUiHandleEvent(rt, &event)); CHECK(!s.show_fps);
  event.key.mod = SDL_KMOD_RCTRL | SDL_KMOD_CAPS;
  CHECK(FZeroRuntimeUiHandleEvent(rt, &event)); CHECK(s.show_fps);
  FZeroRuntimeUiDestroy(rt);
  Write("fps-bind.ini", "[KeyMap]\nDisplayPerf = \n");
  CHECK(!FZeroFpsHotkeyLoad("fps-bind.ini").key);
}

static void CheckScreenshot(FZeroPresentation *video) {
  SDL_Renderer *renderer = FZeroPresentationRenderer(video);
  int width, height, logical_w, logical_h;
  SDL_RendererLogicalPresentation mode;
  CHECK(SDL_GetRenderOutputSize(renderer, &width, &height));
  CHECK(SDL_GetRenderLogicalPresentation(renderer, &logical_w, &logical_h, &mode));
  char first[256], second[256];
  CHECK(FZeroScreenshotSave(renderer, "screenshots", first, sizeof(first)));
  CHECK(FZeroScreenshotSave(renderer, "screenshots", second, sizeof(second)));
  CHECK(strcmp(first, second));
  int restored_w, restored_h;
  SDL_RendererLogicalPresentation restored_mode;
  CHECK(SDL_GetRenderLogicalPresentation(renderer, &restored_w, &restored_h, &restored_mode));
  CHECK(restored_w == logical_w && restored_h == logical_h && restored_mode == mode);
  CHECK(!SDL_RenderViewportSet(renderer));
  CHECK(SDL_SetRenderLogicalPresentation(renderer, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED));
  SDL_Surface *raw = SDL_RenderReadPixels(renderer, NULL); CHECK(raw);
  CHECK(SDL_SetRenderLogicalPresentation(renderer, logical_w, logical_h, mode));
  SDL_Surface *rgb = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGB24); CHECK(rgb);
  CHECK(rgb->w == width && rgb->h == height);
  for (int i = 0; i < 2; ++i) {
    int w, h, channels;
    unsigned char *png = stbi_load(i ? second : first, &w, &h, &channels, 3);
    CHECK(png && w == width && h == height && channels == 3);
    for (int y = 0; y < h; ++y)
      CHECK(!memcmp(png + y * w * 3, (Uint8 *)rgb->pixels + y * rgb->pitch, (size_t)w * 3));
    stbi_image_free(png);
  }
  CHECK(!SDL_GetRenderTarget(FZeroPresentationRenderer(video)));
  SDL_DestroySurface(rgb); SDL_DestroySurface(raw);
  CHECK(remove(first) == 0); CHECK(remove(second) == 0);
  Write("screenshot-blocked", "a file, not a directory");
  CHECK(!FZeroScreenshotSave(renderer, "screenshot-blocked", first, sizeof(first)));
  CHECK(!first[0] && SDL_GetError()[0]);
  CHECK(remove("screenshot-blocked") == 0);
  CHECK(!FZeroScreenshotSave(renderer, "screenshots", first, 4));
  CHECK(!first[0]);
}

static void CheckShaderColours(FZeroPresentation *video) {
  /* Literal flat-colour references for Original, Enhanced, Vivid and B&W.
   * These catch channel swaps, wrong style uniforms and incorrect grading.
   * Sample inside each stripe so Enhanced's neighbours have the same RGB.
   * Allow one output level for floating-point/UNORM rounding across GPUs. */
  static const Uint32 colours[][4] = {
    {0x000000, 0x000000, 0x000000, 0x000000},
    {0xffffff, 0xffffff, 0xffffff, 0xffffff},
    {0x808080, 0x7f8081, 0x808080, 0x808080},
    {0x2060a0, 0x145fab, 0x0047a7, 0x575757},
    {0xc08040, 0xd08438, 0xcb5900, 0x898989},
    {0xff0000, 0xff0000, 0xff0000, 0x363636},
    {0x00ff00, 0x00ff00, 0x00ff00, 0xb6b6b6},
    {0x0000ff, 0x0000ff, 0x0000ff, 0x121212},
  };
  static Uint32 world[224][256], hud[224][256];
  for (int y = 0; y < 224; ++y) for (int x = 0; x < 256; ++x)
    world[y][x] = colours[x / 32][0];
  CHECK(SDL_SetTextureScaleMode(FZeroPresentationTexture(video), SDL_SCALEMODE_NEAREST));
  CHECK(FZeroPresentationUpload(video, world, hud));
  for (int style = 0; style < 4; ++style) {
    FZeroPresentationSetStyle(video, (FZeroVisualStyle)style);
    CHECK(FZeroPresentationDraw(video));
    SDL_Surface *raw = FZeroPresentationReadComposite(video); CHECK(raw);
    SDL_Surface *pixels = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888); CHECK(pixels);
    Uint32 *row = (Uint32 *)((Uint8 *)pixels->pixels + 112 * pixels->pitch);
    for (int stripe = 0; stripe < 8; ++stripe) {
      Uint32 expected = colours[stripe][FZeroPresentationHasShader(video) ? style : 0];
      for (int shift = 0; shift <= 16; shift += 8) {
        int actual = (row[stripe * 32 + 16] >> shift) & 255;
        int want = (expected >> shift) & 255;
        if (abs(actual - want) > (style ? 1 : 0))
          fprintf(stderr, "style %d stripe %d channel %d: %d != %d\n",
                  style, stripe, shift, actual, want);
        CHECK(abs(actual - want) <= (style ? 1 : 0));
      }
    }
    SDL_DestroySurface(pixels); SDL_DestroySurface(raw);
  }
  FZeroPresentationSetStyle(video, FZERO_VISUAL_ORIGINAL);
}

static void TestPresentation(void) {
  SDL_Window *window = SDL_CreateWindow("Synthetic presentation", 768, 672, getenv("FZERO_TEST_GPU") ? 0 : SDL_WINDOW_HIDDEN);
  CHECK(window);
  FZeroPresentation *video = FZeroPresentationCreate(window, false); CHECK(video);
  if (getenv("FZERO_TEST_GPU")) CHECK(FZeroPresentationHasShader(video));
  if (getenv("FZERO_TEST_FALLBACK")) CHECK(!FZeroPresentationHasShader(video));
  SDL_Renderer *renderer = FZeroPresentationRenderer(video);
  SettleWindow(window, renderer);
  CheckShaderColours(video);
  SDL_Texture *texture = FZeroPresentationTexture(video);
  static Uint32 world[224][256], hud[224][256], expected[224][256];
  for (int y = 0; y < 224; ++y) for (int x = 0; x < 256; ++x) {
    world[y][x] = ((x * 17 % 256) << 16) | ((y * 13 % 256) << 8) | ((x + y) % 256);
    hud[y][x] = y < 48 && x % 7 < 3 ? 0xffffa020 : 0;
    expected[y][x] = hud[y][x] ? hud[y][x] : world[y][x];
  }
  CHECK(FZeroPresentationUpload(video, world, hud));
  SDL_Texture *reference = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
      SDL_TEXTUREACCESS_STREAMING, 256, 224); CHECK(reference);
  CHECK(SDL_SetTextureBlendMode(reference, SDL_BLENDMODE_NONE));
  CHECK(SDL_UpdateTexture(reference, NULL, expected, sizeof(expected[0])));
  /* Repeated frames, both filters, and the menu exercise target and state
   * restoration. Compare the actual GPU composite with synthetic colours. */
  FZeroSettings settings; FZeroSettingsInitDefault(&settings);
  settings.fullscreen = settings.widescreen = settings.visual_style = 0;
  FZeroRuntimeUi *rt = FZeroRuntimeUiCreate(&settings, window, renderer, texture, NULL); CHECK(rt);
  FZeroImGui *ig = fzero_imgui_create(window, renderer); CHECK(ig);
  for (int i = 0; i < 4; ++i) {
    if (i == 2) {
      CHECK(SDL_SetWindowSize(window, 1001, 733));
      SettleWindow(window, renderer);
    }
    settings.ignore_aspect = i == 3; /* 3x, letterboxed resize, then stretch. */
    CHECK(SDL_SetTextureScaleMode(texture, i & 1 ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST));
    CHECK(SDL_SetTextureScaleMode(reference, i & 1 ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST));
    FZeroRuntimeUiReapplyLogicalPresentation(renderer, &settings);
    SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
    CHECK(SDL_RenderClear(renderer));
    CHECK(FZeroPresentationDraw(video));
    CHECK(FZeroPresentationMatches(video, expected));
    CheckScreenshot(video);
    CHECK(SDL_GetRenderTarget(renderer) == NULL);
    SDL_Surface *raw = FZeroPresentationReadComposite(video); CHECK(raw);
    SDL_Surface *pixels = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888); CHECK(pixels);
    CHECK(pixels->w == 256 && pixels->h == 224);
    for (int y = 0; y < 224; ++y) {
      Uint32 *row = (Uint32 *)((Uint8 *)pixels->pixels + y * pixels->pitch);
      for (int x = 0; x < 256; ++x) CHECK((row[x] & 0xffffff) == (expected[y][x] & 0xffffff));
    }
    SDL_DestroySurface(pixels); SDL_DestroySurface(raw);
    /* Compare final scaling with the original single-texture path, including
     * non-integer stretch and linear filtering at the HUD boundary. */
    SDL_Surface *composed = SDL_RenderReadPixels(renderer, NULL); CHECK(composed);
    CHECK(SDL_RenderClear(renderer));
    CHECK(SDL_RenderTexture(renderer, reference, NULL, NULL));
    SDL_Surface *direct = SDL_RenderReadPixels(renderer, NULL); CHECK(direct);
    CHECK(composed->w == direct->w && composed->h == direct->h && composed->format == direct->format);
    SDL_Surface *a = SDL_ConvertSurface(composed, SDL_PIXELFORMAT_ARGB8888); CHECK(a);
    SDL_Surface *b = SDL_ConvertSurface(direct, SDL_PIXELFORMAT_ARGB8888); CHECK(b);
    for (int y = 0; y < b->h; ++y) {
      Uint32 *arow = (Uint32 *)((Uint8 *)a->pixels + y * a->pitch);
      Uint32 *brow = (Uint32 *)((Uint8 *)b->pixels + y * b->pitch);
      for (int x = 0; x < b->w; ++x) {
        if ((arow[x] & 0xffffff) != (brow[x] & 0xffffff))
          fprintf(stderr, "scaled frame %d at %d,%d: %08x != %08x\n", i, x, y, arow[x], brow[x]);
        CHECK((arow[x] & 0xffffff) == (brow[x] & 0xffffff));
      }
    }
    SDL_DestroySurface(a); SDL_DestroySurface(b);
    SDL_DestroySurface(composed); SDL_DestroySurface(direct);
    if (i == 1) FZeroRuntimeUiOpen(rt);
    fzero_imgui_render_overlay(ig, rt, renderer, 1, 60.0);
    CHECK(SDL_GetRenderTarget(renderer) == NULL);
    CHECK(!SDL_RenderViewportSet(renderer));
    CHECK(SDL_RenderPresent(renderer));
  }
  /* Actual GPU effects must change scene RGB, preserve the HUD exactly,
   * restore Original immediately, and retain black in a completely dark frame. */
  for (int style = 1; style <= FZERO_VISUAL_HUD_DIAGNOSTIC; ++style) {
    FZeroPresentationSetStyle(video, (FZeroVisualStyle)style);
    CHECK(FZeroPresentationDraw(video));
    CHECK(FZeroPresentationMatchesMasked(video, expected, hud));
    SDL_Surface *raw = FZeroPresentationReadComposite(video); CHECK(raw);
    SDL_Surface *pixels = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888); CHECK(pixels);
    int changed = 0;
    for (int y = 0; y < 224; ++y) {
      Uint32 *row = (Uint32 *)((Uint8 *)pixels->pixels + y * pixels->pitch);
      for (int x = 0; x < 256; ++x) if (!hud[y][x]) {
        changed += (row[x] & 0xffffff) != (world[y][x] & 0xffffff);
        if ((style == FZERO_VISUAL_BLACK_AND_WHITE || style == FZERO_VISUAL_HUD_DIAGNOSTIC) &&
            FZeroPresentationHasShader(video))
          CHECK(((row[x] >> 16) & 255) == ((row[x] >> 8) & 255) &&
                ((row[x] >> 8) & 255) == (row[x] & 255));
      }
    }
    CHECK(FZeroPresentationHasShader(video) ? changed > 20000 : changed == 0);
    SDL_DestroySurface(pixels); SDL_DestroySurface(raw);
    FZeroPresentationSetStyle(video, FZERO_VISUAL_ORIGINAL);
    CHECK(FZeroPresentationDraw(video)); CHECK(FZeroPresentationMatches(video, expected));
  }
  /* Widen a synthetic scene with bright, distinct sides. Every centre pixel
   * must match the native composite, even where Enhanced samples neighbours.
   * Switch both ways without uploading another frame, as a paused menu does. */
  static Uint32 wide_world[224][FZERO_WIDE_WIDTH], wide_hud[224][FZERO_WIDE_WIDTH];
  static Uint32 native_composite[224][256];
  for (int y = 0; y < 224; ++y) {
    for (int x = 0; x < FZERO_WIDE_WIDTH; ++x)
      wide_world[y][x] = x < FZERO_WIDE_MARGIN ? 0xff0000 : 0x00ff00;
    memcpy(wide_world[y] + FZERO_WIDE_MARGIN, world[y], sizeof(world[y]));
    memcpy(wide_hud[y] + FZERO_WIDE_MARGIN, hud[y], sizeof(hud[y]));
  }
  CHECK(FZeroPresentationUploadWide(video, wide_world, wide_hud));
  for (int filter = 0; filter < 2; ++filter) for (int style = 0; style <= FZERO_VISUAL_HUD_DIAGNOSTIC; ++style) {
    CHECK(SDL_SetTextureScaleMode(texture, filter ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST));
    FZeroPresentationSetWidescreen(video, false);
    settings.widescreen = 0;
    FZeroRuntimeUiReapplyLogicalPresentation(renderer, &settings);
    FZeroPresentationSetStyle(video, (FZeroVisualStyle)style);
    CHECK(FZeroPresentationDraw(video));
    CheckScreenshot(video);
    SDL_Surface *raw = FZeroPresentationReadComposite(video); CHECK(raw);
    SDL_Surface *pixels = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888); CHECK(pixels);
    for (int y = 0; y < 224; ++y)
      memcpy(native_composite[y], (Uint8 *)pixels->pixels + y * pixels->pitch, sizeof(native_composite[y]));
    SDL_DestroySurface(pixels); SDL_DestroySurface(raw);
    FZeroPresentationSetWidescreen(video, true);
    settings.widescreen = 1;
    FZeroRuntimeUiReapplyLogicalPresentation(renderer, &settings);
    CHECK(FZeroPresentationDraw(video));
    CHECK(FZeroPresentationMatches(video, native_composite));
    CHECK(FZeroPresentationMatchesMasked(video, expected, hud));
    CHECK(FZeroPresentationMatchesWide(video, wide_world, wide_hud, style != 0));
    raw = FZeroPresentationReadComposite(video); CHECK(raw);
    pixels = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888); CHECK(pixels);
    CHECK(pixels->w == FZERO_WIDE_WIDTH && pixels->h == 224);
    if (style == 0) for (int y = 0; y < 224; ++y) {
      Uint32 *row = (Uint32 *)((Uint8 *)pixels->pixels + y * pixels->pitch);
      for (int x = 0; x < FZERO_WIDE_WIDTH; ++x)
        if (x < FZERO_WIDE_MARGIN || x >= FZERO_WIDE_MARGIN + 256)
          CHECK((row[x] & 0xffffff) == wide_world[y][x]);
    }
    SDL_DestroySurface(pixels); SDL_DestroySurface(raw);
    /* Match the host order: capture the scaled game before any overlay. */
    CheckScreenshot(video);
    fzero_imgui_render_overlay(ig, rt, renderer, 1, 60.0);
    int w, h; SDL_RendererLogicalPresentation mode;
    CHECK(SDL_GetRenderLogicalPresentation(renderer, &w, &h, &mode));
    CHECK(w == FZERO_WIDE_WIDTH && h == 224);
    CHECK(!SDL_GetRenderTarget(renderer) && !SDL_RenderViewportSet(renderer));
    CHECK(SDL_RenderPresent(renderer));
    FZeroPresentationSetWidescreen(video, false);
    settings.widescreen = 0;
    FZeroRuntimeUiReapplyLogicalPresentation(renderer, &settings);
    CHECK(FZeroPresentationDraw(video));
    CHECK(FZeroPresentationMatches(video, native_composite));
  }
  /* Widen a synthetic scene with bright, distinct sides. Every centre pixel
   * must match the native composite, even where Enhanced samples neighbours.
   * Switch both ways without uploading another frame, as a paused menu does. */
  static Uint32 ultra_world[224][FZERO_ULTRA_WIDTH], ultra_hud[224][FZERO_ULTRA_WIDTH];
  static Uint32 ultra_native_composite[224][256];
  for (int y = 0; y < 224; ++y) {
    for (int x = 0; x < FZERO_ULTRA_WIDTH; ++x)
      ultra_world[y][x] = x < FZERO_ULTRA_MARGIN ? 0xff0000 : 0x00ff00;
    memcpy(ultra_world[y] + FZERO_ULTRA_MARGIN, world[y], sizeof(world[y]));
    memcpy(ultra_hud[y] + FZERO_ULTRA_MARGIN, hud[y], sizeof(hud[y]));
  }
  CHECK(FZeroPresentationUploadUltra(video, ultra_world, ultra_hud));
  for (int filter = 0; filter < 2; ++filter) for (int style = 0; style <= FZERO_VISUAL_HUD_DIAGNOSTIC; ++style) {
    CHECK(SDL_SetTextureScaleMode(texture, filter ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST));
    FZeroPresentationSetWidescreen(video, false);
    settings.widescreen = 0;
    FZeroRuntimeUiReapplyLogicalPresentation(renderer, &settings);
    FZeroPresentationSetStyle(video, (FZeroVisualStyle)style);
    CHECK(FZeroPresentationDraw(video));
    CheckScreenshot(video);
    SDL_Surface *raw = FZeroPresentationReadComposite(video); CHECK(raw);
    SDL_Surface *pixels = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888); CHECK(pixels);
    for (int y = 0; y < 224; ++y)
      memcpy(ultra_native_composite[y], (Uint8 *)pixels->pixels + y * pixels->pitch, sizeof(ultra_native_composite[y]));
    SDL_DestroySurface(pixels); SDL_DestroySurface(raw);
    FZeroPresentationSetWidescreen(video, 2);
    settings.widescreen = 2;
    FZeroRuntimeUiReapplyLogicalPresentation(renderer, &settings);
    CHECK(FZeroPresentationDraw(video));
    CHECK(FZeroPresentationMatches(video, ultra_native_composite));
    CHECK(FZeroPresentationMatchesMasked(video, expected, hud));
    CHECK(FZeroPresentationMatchesWide(video, ultra_world, ultra_hud, style != 0));
    raw = FZeroPresentationReadComposite(video); CHECK(raw);
    pixels = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888); CHECK(pixels);
    CHECK(pixels->w == FZERO_ULTRA_WIDTH && pixels->h == 224);
    if (style == 0) for (int y = 0; y < 224; ++y) {
      Uint32 *row = (Uint32 *)((Uint8 *)pixels->pixels + y * pixels->pitch);
      for (int x = 0; x < FZERO_ULTRA_WIDTH; ++x)
        if (x < FZERO_ULTRA_MARGIN || x >= FZERO_ULTRA_MARGIN + 256)
          CHECK((row[x] & 0xffffff) == ultra_world[y][x]);
    }
    SDL_DestroySurface(pixels); SDL_DestroySurface(raw);
    /* Match the host order: capture the scaled game before any overlay. */
    CheckScreenshot(video);
    fzero_imgui_render_overlay(ig, rt, renderer, 1, 60.0);
    int w, h; SDL_RendererLogicalPresentation mode;
    CHECK(SDL_GetRenderLogicalPresentation(renderer, &w, &h, &mode));
    CHECK(w == FZERO_ULTRA_WIDTH && h == 224);
    CHECK(!SDL_GetRenderTarget(renderer) && !SDL_RenderViewportSet(renderer));
    CHECK(SDL_RenderPresent(renderer));
    FZeroPresentationSetWidescreen(video, false);
    settings.widescreen = 0;
    FZeroRuntimeUiReapplyLogicalPresentation(renderer, &settings);
    CHECK(FZeroPresentationDraw(video));
    CHECK(FZeroPresentationMatches(video, ultra_native_composite));
  }
  /* Relocated overlay pixels in both margins are included in readback checks. */
  wide_hud[10][20]=0xff123456; wide_hud[10][378]=0xffabcdef;
  CHECK(FZeroPresentationUploadWide(video,wide_world,wide_hud));
  FZeroPresentationSetWidescreen(video,true);
  for(int style=0;style<=FZERO_VISUAL_HUD_DIAGNOSTIC;++style) {
    FZeroPresentationSetStyle(video,(FZeroVisualStyle)style);
    CHECK(FZeroPresentationDraw(video));
    CHECK(FZeroPresentationMatchesWide(video,wide_world,wide_hud,style!=0));
    wide_hud[10][20]^=1;
    CHECK(!FZeroPresentationMatchesWide(video,wide_world,wide_hud,true));
    wide_hud[10][20]^=1;
  }
  /* Unclassified layouts retain Original colours across the wide image. A centre
   * comparison alone would miss Enhanced colour leaking into the margins. */
  static Uint32 fallback[224][FZERO_WIDE_WIDTH];
  for (int y = 0; y < 224; ++y) for (int x = 0; x < FZERO_WIDE_WIDTH; ++x)
    fallback[y][x] = (wide_hud[y][x] ? wide_hud[y][x] : wide_world[y][x]) | 0xff000000u;
  CHECK(FZeroPresentationUploadWide(video, wide_world, fallback));
  FZeroPresentationSetWidescreen(video, true);
  for (int style = 0; style <= FZERO_VISUAL_HUD_DIAGNOSTIC; ++style) {
    FZeroPresentationSetStyle(video, (FZeroVisualStyle)style);
    CHECK(FZeroPresentationDraw(video));
    SDL_Surface *raw = FZeroPresentationReadComposite(video); CHECK(raw);
    SDL_Surface *pixels = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_ARGB8888); CHECK(pixels);
    for (int y = 0; y < 224; ++y) {
      Uint32 *row = (Uint32 *)((Uint8 *)pixels->pixels + y * pixels->pitch);
      for (int x = 0; x < FZERO_WIDE_WIDTH; ++x)
        CHECK((row[x] & 0xffffff) == (fallback[y][x] & 0xffffff));
    }
    SDL_DestroySurface(pixels); SDL_DestroySurface(raw);
  }
  /* Unsupported screens use opaque black side masks. They must hide scene
   * pixels and bloom, then clear when supported capture resumes. */
  for (int y = 0; y < 224; ++y) for (int x = 0; x < FZERO_WIDE_WIDTH; ++x)
    if (x < FZERO_WIDE_MARGIN || x >= FZERO_WIDE_MARGIN + 256) wide_hud[y][x] = 0xff000000;
  CHECK(FZeroPresentationUploadWide(video, wide_world, wide_hud));
  FZeroPresentationSetWidescreen(video, true);
  FZeroPresentationSetStyle(video, FZERO_VISUAL_ENHANCED);
  CHECK(FZeroPresentationDraw(video));
  SDL_Surface *bars_raw = FZeroPresentationReadComposite(video); CHECK(bars_raw);
  SDL_Surface *bars = SDL_ConvertSurface(bars_raw, SDL_PIXELFORMAT_ARGB8888); CHECK(bars);
  for (int y = 0; y < 224; ++y) {
    Uint32 *row = (Uint32 *)((Uint8 *)bars->pixels + y * bars->pitch);
    for (int x = 0; x < FZERO_WIDE_WIDTH; ++x)
      if (x < FZERO_WIDE_MARGIN || x >= FZERO_WIDE_MARGIN + 256) CHECK(!(row[x] & 0xffffff));
  }
  SDL_DestroySurface(bars); SDL_DestroySurface(bars_raw);
  FZeroPresentationSetWidescreen(video, false);
  memset(world, 0, sizeof(world)); memset(hud, 0, sizeof(hud));
  hud[100][100] = 0xffffffff; hud[100][101] = 0xff000000;
  CHECK(FZeroPresentationUpload(video, world, hud));
  FZeroPresentationSetStyle(video, FZERO_VISUAL_ENHANCED);
  CHECK(FZeroPresentationDraw(video));
  /* A bright HUD pixel must not emit bloom into the black scene. */
  CHECK(FZeroPresentationMatches(video, hud));
  world[150][150] = 0xffffff;
  CHECK(FZeroPresentationUpload(video, world, hud));
  CHECK(FZeroPresentationDraw(video));
  CHECK(FZeroPresentationMatchesMasked(video, hud, hud));
  SDL_Surface *glow_raw = FZeroPresentationReadComposite(video); CHECK(glow_raw);
  SDL_Surface *glow = SDL_ConvertSurface(glow_raw, SDL_PIXELFORMAT_ARGB8888); CHECK(glow);
  Uint32 *glow_row = (Uint32 *)((Uint8 *)glow->pixels + 150 * glow->pitch);
  /* A bright scene pixel does emit a local glow onto its black neighbour. */
  CHECK(FZeroPresentationHasShader(video) ? (glow_row[151] & 0xffffff) != 0 :
                                           (glow_row[151] & 0xffffff) == 0);
  CHECK((glow_row[154] & 0xffffff) == 0);
  SDL_DestroySurface(glow); SDL_DestroySurface(glow_raw);
  /* Vivid increases colour separation without tinting greys or spreading
   * bright pixels into neighbours. Black, white and protected HUD stay exact. */
  memset(world,0,sizeof(world));
  world[150][150]=0x806050; world[150][151]=0x808080; world[150][152]=0xffffff;
  CHECK(FZeroPresentationUpload(video,world,hud));
  FZeroPresentationSetStyle(video,FZERO_VISUAL_VIVID);
  CHECK(FZeroPresentationDraw(video));
  CHECK(FZeroPresentationMatchesMasked(video,hud,hud));
  SDL_Surface *vivid_raw=FZeroPresentationReadComposite(video); CHECK(vivid_raw);
  SDL_Surface *vivid=SDL_ConvertSurface(vivid_raw,SDL_PIXELFORMAT_ARGB8888); CHECK(vivid);
  Uint32 *vivid_row=(Uint32*)((Uint8*)vivid->pixels+150*vivid->pitch);
  int red=(vivid_row[150]>>16)&255, blue=vivid_row[150]&255;
  CHECK(FZeroPresentationHasShader(video)?red-blue>0x30:red-blue==0x30);
  CHECK(((vivid_row[151]>>16)&255)==((vivid_row[151]>>8)&255));
  CHECK(((vivid_row[151]>>8)&255)==(vivid_row[151]&255));
  CHECK((vivid_row[152]&0xffffff)==0xffffff && !(vivid_row[153]&0xffffff));
  SDL_DestroySurface(vivid); SDL_DestroySurface(vivid_raw);
  fzero_imgui_destroy(ig); FZeroRuntimeUiDestroy(rt);
  SDL_DestroyTexture(reference);
  FZeroPresentationDestroy(video);
  SDL_DestroyWindow(window);
}
int main(void) {
#ifdef _WIN32
  /* Let automation observe a failing exit code without a modal OS dialog. */
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
#endif
  CHECK(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD));
  TestSettings(); TestLauncherSettings(); TestBindings(); TestSaveMigration(); TestFps(); TestMenu(); TestPresentation();
  SDL_Quit(); puts("host UI tests: passed"); return 0;
}
