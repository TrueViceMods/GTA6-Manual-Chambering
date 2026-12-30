#pragma once
#include "rack_profiles.hpp"
#include <cstddef>
#include <algorithm>
#include <array>
#include <string_view>
#include <cstdio>

namespace chambering::live {
// Game's 1.0.2.1 native parameter layout (VISE documentation, also used
// by Chamber Check on Demand). No animation resources are redistributed.
struct alignas(16) AnimParams {
    uint64_t header{};
    uint32_t dictionary{}, clip{};
    float phase{}, speed{1}, weight{1};
    uint32_t filter{};
    float blend_in{0.22f}, blend_out{0.28f};
    int32_t duration{-1};
    uint32_t sync[3]{};
    uint64_t flags{}, secondary{0x80011}, ik{0x8000};
    float blend_override{-1};
    uint32_t aux{};
    float position[4]{}, rotation[4]{};
    uint32_t face{}, aux_hash[3]{};
    uint8_t clip_set{}, padding[7]{};
};
static_assert(sizeof(AnimParams) == 0x90 && alignof(AnimParams) == 16);
static_assert(offsetof(AnimParams, dictionary) == 8 && offsetof(AnimParams, secondary) == 0x40
              && offsetof(AnimParams, clip_set) == 0x88);

enum class AnimResult { Pending, Finished, Unavailable, VisualLost };
class RackAnimation {
    enum class Phase { Idle, Loading, Starting, Playing, Fallback };
    Phase phase_{Phase::Idle};
    uint32_t dict_{}, clip_{}, object_clip_{}, weapon_hash_{};
    std::size_t attempt_{}, count_{};
    double time_{}, idle_time_{};
    // Actual observed stock draw clips and verified manual clips, indexed
    // by weapon model rather than assuming all models share the same motion.
    struct Choice { uint32_t model{}; RackClip drawn{}, manual{}; };
    std::array<Choice, 64> choices_{};
    std::size_t replacement_{};
    std::array<RackClip, 8> order_{};
    bool saw_progress_{}, object_requested_{}, object_seen_{}, audio_sent_{}, audio_cue_{};
    bool retry_used_{}, fallback_lost_{};
    float progress_{};
    Ped ped_{}, held_{};
    AnimParams params_{}, object_params_{};

    Choice& choice(uint32_t model) noexcept {
        for (auto& c:choices_) if (c.model==model) return c;
        for (auto& c:choices_) if (!c.model) { c.model=model; return c; }
        auto& c=choices_[replacement_++%choices_.size()];
        c={model,{},{}}; return c;
    }
    void stop_object(const Inv& inv) noexcept {
        if (object_requested_ && object_clip_ && held_.valid())
            (void)inv.invoke_void(n::ENTITY::STOP_ENTITY_ANIM, held_, dict_, object_clip_, -4.0f);
        object_requested_=false;
    }
    void stop_clip(const Inv& inv) noexcept {
        stop_object(inv);
        if (!clip_ || !ped_.valid()) return;
        (void)inv.invoke_void(n::TASK::STOP_ANIM_TASK,ped_,dict_,clip_,-4.0f);
        (void)inv.invoke_void(n::ENTITY::STOP_ENTITY_ANIM,ped_,dict_,clip_,-4.0f);
    }
    void idle() noexcept {
        phase_=Phase::Idle; clip_=object_clip_=0; ped_={}; held_={};
        idle_time_=0; object_requested_=false;
    }
    void release_dict(const Inv& inv) noexcept {
        if (dict_) (void)inv.invoke_void(n::STREAMING::REMOVE_ANIM_DICT,dict_);
        dict_=0;
    }
    void cue() noexcept {
        if (!audio_sent_) { audio_sent_=true; audio_cue_=true; }
    }
    void fallback(const Inv& inv,bool previously_playing) noexcept {
        stop_clip(inv);
        clip_=object_clip_=0;
        phase_=Phase::Fallback; time_=0; fallback_lost_=previously_playing;
        cue();
    }
    void add(RackClip c) noexcept {
        if (!c.valid() || count_==order_.size()) return;
        for (std::size_t i=0;i<count_;++i)
            if (order_[i].dict==c.dict && order_[i].body==c.body) return;
        order_[count_++]=c;
    }
    bool submit_body(const Inv& inv) noexcept {
        params_={}; params_.dictionary=dict_; params_.clip=clip_;
        // Secondary slot + KEEP_LOCO (bits 4 and 19) + upper body IK.
        // These flags are retained even at a run/sprint.
        if (!inv.invoke_void(n::TASK::PLAY_ENTITY_SCRIPTED_ANIM,ped_,&params_)) return false;
        phase_=Phase::Starting; time_=0; progress_=0; saw_progress_=false;
        object_requested_=object_seen_=false;
        return true;
    }
    bool select_next(const Inv& inv) noexcept {
        while (attempt_<count_) {
            const auto c=order_[attempt_++];
            if (dict_!=c.dict) {
                release_dict(inv);
                if (!flag(inv,n::STREAMING::DOES_ANIM_DICT_EXIST,c.dict).value_or(false) ||
                    !inv.invoke_void(n::STREAMING::REQUEST_ANIM_DICT,c.dict)) continue;
                dict_=c.dict;
            } else if (!flag(inv,n::STREAMING::HAS_ANIM_DICT_LOADED,dict_).value_or(false) &&
                       !inv.invoke_void(n::STREAMING::REQUEST_ANIM_DICT,dict_)) continue;
            clip_=c.body; object_clip_=c.object;
            phase_=Phase::Loading; time_=0;
            return true;
        }
        return false;
    }
    void start_object(const Inv& inv) noexcept {
        if (!held_.valid() || !object_clip_ ||
            !flag(inv,n::ENTITY::DOES_ENTITY_EXIST,held_).value_or(false)) return;
        // Match the body clip's current phase, if available, and animate
        // the actual held object rather than only the character's arm.
        object_params_={};
        object_params_.dictionary=dict_; object_params_.clip=object_clip_;
        object_params_.phase=std::clamp(progress_,0.0f,1.0f);
        object_params_.secondary=0; object_params_.ik=0;
        object_requested_=inv.invoke_void(n::TASK::PLAY_ENTITY_SCRIPTED_ANIM,held_,&object_params_);
    }
    void read_progress(const Inv& inv) noexcept {
        auto t=inv.try_call<float>(n::ENTITY::GET_ENTITY_ANIM_CURRENT_TIME,ped_,dict_,clip_);
        if (t && *t>=0.0f && *t<=1.5f && *t>progress_) {
            saw_progress_=true; progress_=*t;
        }
    }
    bool observe_object(const Inv& inv) noexcept {
        if (!object_requested_ || object_seen_) return object_seen_;
        if (flag(inv,n::ENTITY::IS_ENTITY_PLAYING_ANIM,held_,dict_,object_clip_,int32_t{1}).value_or(false)) {
            object_seen_=true;
            inv.host().log(VISE_LOG_INFO,"Manual Chambering: matching held-object clip playback confirmed.");
        }
        return object_seen_;
    }
public:
    bool busy() const noexcept { return phase_!=Phase::Idle; }
    bool take_audio_cue() noexcept { const bool requested=audio_cue_; audio_cue_=false; return requested; }
    void learn(uint32_t model,RackClip clip) noexcept {
        if (model && clip.valid()) choice(model).drawn=clip;
    }
    bool begin(const Inv& inv,Ped ped,Ped held,WeaponClass cls,uint32_t model) noexcept {
        if (busy()) return false;
        const auto family=rack_family(cls,model);
        if (!family) return false;
        const auto dict=rack_dict(family);
        weapon_hash_=model; ped_=ped; held_=held;
        count_=attempt_=0; time_=idle_time_=0;
        audio_sent_=audio_cue_=retry_used_=false;
        // A confirmed draw clip has priority over a successful generic
        // family fallback. Never cache an unobserved clip as an exact match.
        const auto& c=choice(model);
        add(c.drawn); add(c.manual);
        for (auto name:rack_names)
            add({dict,vise::game::joaat32(name),object_clip(name)});
        if (!select_next(inv)) {
            // Preserve cycle timing and audio even if no matching stock
            // dictionary is exposed. The log explicitly reports fallback.
            fallback(inv,false);
        }
        return true;
    }
    bool begin(const Inv& inv,Ped ped,WeaponClass cls,uint32_t model) noexcept {
        return begin(inv,ped,{},cls,model);
    }
    void maintenance(const Inv& inv,double dt) noexcept {
        if (!dict_ || busy()) return;
        idle_time_+=std::clamp(dt,0.0,0.5);
        if (idle_time_>=15.0) release_dict(inv);
    }
    void cancel(const Inv& inv) noexcept {
        if (busy()) stop_clip(inv);
        release_dict(inv); idle();
        audio_cue_=false;
    }
    AnimResult tick(const Inv& inv,double dt) noexcept {
        if (!busy()) return AnimResult::Unavailable;
        time_+=std::clamp(dt,0.0,0.5);
        if (phase_==Phase::Fallback) {
            if (time_<.45) return AnimResult::Pending;
            idle(); return fallback_lost_ ? AnimResult::VisualLost : AnimResult::Unavailable;
        }
        if (phase_==Phase::Loading) {
            if (flag(inv,n::STREAMING::HAS_ANIM_DICT_LOADED,dict_).value_or(false)) {
                if (!submit_body(inv) && !select_next(inv)) fallback(inv,false);
            } else if (time_>=1.0) {
                fallback(inv,false);
            }
            return AnimResult::Pending;
        }
        const bool playing=flag(inv,n::ENTITY::IS_ENTITY_PLAYING_ANIM,ped_,dict_,clip_,int32_t{1}).value_or(false);
        if (phase_==Phase::Starting) {
            if (playing) {
                phase_=Phase::Playing; time_=0;
                read_progress(inv); start_object(inv); cue();
            } else if (time_>=.35) {
                stop_clip(inv);
                if (retry_used_) fallback(inv,audio_sent_);
                else if (!select_next(inv)) fallback(inv,false);
            }
            return AnimResult::Pending;
        }
        if (playing) {
            read_progress(inv); observe_object(inv);
            if (time_<4.0) return AnimResult::Pending;
            fallback(inv,true); return AnimResult::Pending;
        }
        const bool completed=saw_progress_ && progress_>=.75f;
        stop_object(inv);
        if (completed) {
            choice(weapon_hash_).manual={dict_,clip_,object_clip_};
            char msg[144]{};
            std::snprintf(msg,sizeof msg,"Manual Chambering: verified animation model=0x%08X dictionary=0x%08X clip=0x%08X",static_cast<unsigned>(weapon_hash_),static_cast<unsigned>(dict_),static_cast<unsigned>(clip_));
            inv.host().log(VISE_LOG_INFO,msg);
            idle(); return AnimResult::Finished;
        }
        // Engine animation blend-outs can occur under movement/aiming
        // without a gameplay interruption. Try the same animation once.
        // Do not play a second audio cue or write ammo during a retry.
        if (!retry_used_) {
            retry_used_=true;
            if (submit_body(inv)) {
                inv.host().log(VISE_LOG_INFO,"Manual Chambering: visual displaced; retrying without canceling cycle.");
                return AnimResult::Pending;
            }
        }
        fallback(inv,true);
        return AnimResult::Pending;
    }
};
}
