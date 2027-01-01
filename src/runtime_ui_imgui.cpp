// runtime_ui_imgui.cpp - Dear ImGui presentation glue for the in-game
// runtime settings overlay. C ABI surface declared in runtime_ui_imgui.h.
//
// The overlay model (RecompRuntimeUi) is C; this file owns everything ImGui:
// the context, the SDL3 platform backend (shared with the launcher helper),
// the locally ported SDL3 renderer backend (imgui_impl_sdlrenderer3.cpp),
// font loading, and the per-frame NewFrame/Render/RenderDrawData cycle.
//
// The game renders at 256x224 with an SDL logical presentation; ImGui draws
// in window coordinates at the true output size. Per recomp-ui's
// docs/RUNTIME_UI.md, a host using a logical presentation size must render
// the ImGui frame with the logical size temporarily disabled, then restore it
// before the next game frame. The host does exactly that around
// fzero_imgui_render_overlay() (see the main loop in src/main.c).

#include "runtime_ui_imgui.h"

#include <stdlib.h>
#include <stdio.h>
#include <string>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"
#include "recomp_runtime_ui.h"   // recomp_runtime_ui_render_imgui()
#include "recomp_runtime_ui_internal.h"

struct FZeroImGui {
  ImGuiContext *ctx;
  ImFont *large_menu_font;
  bool screenshot_saved;
  Uint64 notification_until;
};

extern "C" FZeroImGui *fzero_imgui_create(SDL_Window *window,
                                             SDL_Renderer *renderer) {
  IMGUI_CHECKVERSION();
  ImGuiContext *ctx = ImGui::CreateContext();
  if (!ctx) return nullptr;
  ImGui::SetCurrentContext(ctx);

  ImGuiIO &io = ImGui::GetIO();
  io.IniFilename = nullptr; /* never write imgui.ini next to the exe */

  /* Same staged Lato asset and glyph ranges the pre-boot launcher uses, so
   * the in-game menu matches its look. Falls back to the built-in font when
   * the asset is missing (e.g. running from a source checkout). */
  ImFontConfig cfg;
  cfg.OversampleH = 2;
  cfg.OversampleV = 2;
  cfg.PixelSnapH = true;
  static const ImWchar kRanges[] = {
      0x0020, 0x00FF, /* Basic Latin + Latin-1 Supplement */
      0x2010, 0x2027, /* dashes, curly quotes, ellipsis */
      0,
  };
  const char *base = SDL_GetBasePath();
  std::string font = std::string(base ? base : "") +
                     "assets/fonts/LatoLatin-Regular.ttf";
  FILE *probe = fopen(font.c_str(), "rb");
  bool font_loaded = false;
  ImFont *large_menu_font = nullptr;
  if (probe) {
    fclose(probe);
    font_loaded = io.Fonts->AddFontFromFileTTF(font.c_str(), 18.0f, &cfg,
                                             kRanges) != nullptr;
    if (font_loaded) {
      /* Keep the same 18-unit metrics, with enough detail for the menu's
       * maximum 3x scale. Build the atlas once, even during live resizing. */
      cfg.RasterizerDensity = 3.0f;
      cfg.OversampleH = cfg.OversampleV = 1;
      large_menu_font = io.Fonts->AddFontFromFileTTF(font.c_str(), 18.0f, &cfg,
                                                     kRanges);
    }
  }
  if (!font_loaded) {
    cfg.SizePixels = 18.0f;
    io.Fonts->AddFontDefault(&cfg);
  }

  bool ok = ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
  if (ok) ok = ImGui_ImplSDLRenderer3_Init(renderer);
  if (!ok) {
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext(ctx);
    return nullptr;
  }

  FZeroImGui *ig = (FZeroImGui *)calloc(1, sizeof(*ig));
  if (!ig) {
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext(ctx);
    return nullptr;
  }
  ig->ctx = ctx;
  ig->large_menu_font = large_menu_font;
  return ig;
}

extern "C" void fzero_imgui_destroy(FZeroImGui *ig) {
  if (!ig) return;
  ImGui::SetCurrentContext(ig->ctx);
  ImGui_ImplSDLRenderer3_Shutdown();
  ImGui_ImplSDL3_Shutdown();
  ImGui::DestroyContext(ig->ctx);
  free(ig);
}

extern "C" void fzero_imgui_notify_screenshot(FZeroImGui *ig, int saved) {
  if (!ig) return;
  ig->screenshot_saved = saved != 0;
  ig->notification_until = SDL_GetTicks() + 3000;
}

extern "C" int fzero_imgui_has_notification(FZeroImGui *ig) {
  return ig && SDL_GetTicks() < ig->notification_until;
}

extern "C" void fzero_imgui_process_event(FZeroImGui *ig,
                                       const SDL_Event *event) {
  ImGui::SetCurrentContext(ig->ctx);
  ImGui_ImplSDL3_ProcessEvent(event);
}

extern "C" void fzero_imgui_render_overlay(FZeroImGui *ig,
                                        FZeroRuntimeUi *rt,
                                        SDL_Renderer *renderer,
                                        int show_fps, double fps) {
  ImGui::SetCurrentContext(ig->ctx);

  /* The game draws through a 256x224 logical presentation; ImGui draws in
   * window coordinates at the true output size. Temporarily disable the
   * logical presentation (the SDL_Renderer backend's documented requirement),
   * then hand the renderer back to the game BEFORE the host presents:
   * draw commands keep the scale they were queued with, so the game texture
   * (queued under the logical presentation) and the overlay geometry (queued
   * raw) both render correctly, and no stale viewport/logical state survives
   * into the next game frame. */
  SDL_SetRenderLogicalPresentation(renderer, 0, 0,
                                   SDL_LOGICAL_PRESENTATION_DISABLED);
  SDL_SetRenderViewport(renderer, nullptr);

  ImGui_ImplSDL3_NewFrame();
  ImGui_ImplSDLRenderer3_NewFrame();
  ImGui::NewFrame();
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  const bool menu_open = FZeroRuntimeUiIsOpen(rt);
  const bool notice = fzero_imgui_has_notification(ig);
  /* Keep corner overlays clear of the header, last row and Resume. */
  const bool compact_menu = menu_open && display.x < 1024 && display.y < 768;
  const char *short_notice = ig->screenshot_saved ? "Capture saved" : "Capture failed";
  if (menu_open) {
    RecompRuntimeUi *ui = FZeroRuntimeUiCore(rt);
    if (compact_menu && notice) {
      SDL_strlcpy(ui->status, short_notice, sizeof(ui->status));
      ui->status_frames = 1;  /* The notification timer owns the duration. */
    }
    /* Use the denser glyphs from 1.5x up. Leave FPS and notices at 1x. */
    const bool large = ig->large_menu_font && display.x >= 1080 && display.y >= 1080;
    if (large) ImGui::PushFont(ig->large_menu_font);
    recomp_runtime_ui_render_imgui(ui);
    if (large) ImGui::PopFont();
  }
  if (show_fps && !compact_menu) {
    char label[48];
    if (fps < 0.0) snprintf(label, sizeof(label), "FPS: ...");
    else snprintf(label, sizeof(label), "FPS: %.1f", fps);
    ImVec2 size = ImGui::CalcTextSize(label);
    ImDrawList *draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(ImVec2(8, 8), ImVec2(size.x + 24, size.y + 20),
                        IM_COL32(0, 0, 0, 200), 4.0f);
    draw->AddText(ImVec2(16, 14), IM_COL32(255, 255, 255, 255), label);
  }
  if (notice && !compact_menu) {
    const char *message = ig->screenshot_saved ? "Screenshot saved to screenshots folder"
                                              : "Screenshot could not be saved";
    if (ImGui::CalcTextSize(message).x + 32 > display.x) message = short_notice;
    ImVec2 size = ImGui::CalcTextSize(message);
    float y = display.y - size.y - 24;
    ImDrawList *draw = ImGui::GetForegroundDrawList();
    draw->AddRectFilled(ImVec2(8, y - 6), ImVec2(size.x + 24, y + size.y + 6),
                        IM_COL32(0, 0, 0, 220), 4.0f);
    draw->AddText(ImVec2(16, y), IM_COL32(255, 255, 255, 255), message);
  }
  ImGui::Render();
  ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);

  /* Full-target viewport + re-enabled logical presentation (see
   * runtime_ui.c). The host presents afterwards. */
  FZeroRuntimeUiRestoreRendererState(rt, renderer);
}
