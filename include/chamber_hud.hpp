#pragma once
#include <vise.hpp>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

namespace chambering {
// A render-only, non-interactive status. No game natives or UI menu APIs
// are called by the HUD callback. One atomic value makes script/render
// communication independent of callback timing.
enum class Toast : uint8_t {
    None, NeedChamber, Chambered, Ejected, Empty, Reload, Interrupted,
    Busy, Changed, Enabled, Disabled, Unavailable, EjectionUnavailable
};
class ChamberHud {
    std::atomic<uint64_t> event_{0};
    static uint64_t now_ms() noexcept {
        using namespace std::chrono;
        return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
    }
    static std::string_view label(Toast t) noexcept {
        switch (t) {
            case Toast::NeedChamber: return "G  |  Chamber round";
            case Toast::Chambered: return "Chambered";
            case Toast::Ejected: return "Round ejected";
            case Toast::Empty: return "Empty  |  Reload";
            case Toast::Reload: return "Reload, then press G";
            case Toast::Interrupted: return "Cycle interrupted";
            case Toast::Busy: return "Cannot cycle right now";
            case Toast::Changed: return "Cycle canceled";
            case Toast::Enabled: return "Manual chambering on";
            case Toast::Disabled: return "Manual chambering off";
            case Toast::Unavailable: return "Manual chambering unavailable";
            case Toast::EjectionUnavailable: return "Ejection unavailable";
            default: return {};
        }
    }
    static uint64_t duration(Toast t) noexcept {
        return t == Toast::NeedChamber || t == Toast::Empty || t == Toast::Reload ? 2600u : 1800u;
    }
public:
    void push(Toast t) noexcept {
        if (t == Toast::None) { clear(); return; }
        event_.store((now_ms() << 8) | static_cast<uint8_t>(t), std::memory_order_release);
    }
    void clear() noexcept { event_.store(0, std::memory_order_release); }
    void draw(const vise_draw_api_v1* d) const noexcept {
        // Only use ABI slots that are present. If HUD is unavailable, do
        // nothing rather than falling back to a modal native hint.
        if (!d || d->size < offsetof(vise_draw_api_v1, draw_rect) + sizeof(d->draw_rect)
            || !d->draw_rect || !std::isfinite(d->viewport_width)
            || !std::isfinite(d->viewport_height) || d->viewport_width < 320 || d->viewport_height < 200)
            return;
        const uint64_t packed = event_.load(std::memory_order_acquire);
        const auto t = static_cast<Toast>(packed & 0xffu);
        const auto text = label(t);
        if (text.empty()) return;
        const auto current = now_ms(), start = packed >> 8;
        const auto age = current >= start ? current - start : 0u;
        const auto life = duration(t);
        if (age >= life) return;
        // Compact lower-right toast, scale with viewport height. Soft fade;
        // no interaction, no cursor, no fullscreen backdrop.
        const float scale = std::clamp(d->viewport_height / 1080.0f, 0.65f, 2.0f);
        const float font = 18.0f * scale;
        const float alpha = std::min(std::clamp(static_cast<float>(age) / 110.0f, 0.04f, 1.0f),
                                     std::clamp(static_cast<float>(life - age) / 400.0f, 0.0f, 1.0f));
        const bool pixel_text = d->size >= offsetof(vise_draw_api_v1, measure_text_px) + sizeof(d->measure_text_px)
                                && d->draw_text_px && d->measure_text_px;
        const bool old_text = d->size >= offsetof(vise_draw_api_v1, measure_text) + sizeof(d->measure_text)
                              && d->draw_text && d->measure_text;
        if (!pixel_text && !old_text) return;
        float tw = 0, th = 0;
        if (pixel_text) d->measure_text_px(d->ctx, vise::view(text), font, VISE_TEXT_WEIGHT_REGULAR, &tw, &th);
        else d->measure_text(d->ctx, vise::view(text), 1.0f * scale, &tw, &th);
        if (!std::isfinite(tw) || !std::isfinite(th) || tw <= 0 || th <= 0 ||
            tw > d->viewport_width * .4f || th > d->viewport_height * .08f) return;
        const float w = tw + 32.0f * scale, h = th + 16.0f * scale;
        const float x = d->viewport_width - w - 34.0f * scale;
        const float y = d->viewport_height - h - 68.0f * scale;
        d->draw_rect(d->ctx, x, y, w, h, .045f, .045f, .05f, .68f * alpha, 3.0f * scale);
        const bool attention = t == Toast::NeedChamber || t == Toast::Empty || t == Toast::Reload;
        d->draw_rect(d->ctx, x, y+4*scale, 2.0f*scale, h-8*scale,
                     attention ? .91f : .70f, attention ? .73f : .76f,
                     attention ? .44f : .74f, .90f*alpha, 1.0f*scale);
        if (pixel_text)
            d->draw_text_px(d->ctx, x+15*scale, y+8*scale, vise::view(text), font,
                            VISE_TEXT_WEIGHT_REGULAR, .95f, .95f, .95f, alpha, VISE_TEXT_ALIGN_LEFT);
        else
            d->draw_text(d->ctx, x+15*scale, y+8*scale, vise::view(text), scale,
                         .95f, .95f, .95f, alpha, VISE_TEXT_ALIGN_LEFT);
    }
};
}
