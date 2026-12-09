#pragma once

#include <algorithm>
#include <cmath>
#include <numbers>

// F7 だけで使う被弾反応。遊泳や本編のボス状態から独立させる。
class KrakenChaseTrialReaction {
public:
    static constexpr int kMaxHp = 80;
    static constexpr int kStaggerDamage = 3;
    static constexpr int kRoarDamage = 8;
    static constexpr int kMinRoarHits = 2;
    static constexpr float kHitGap = 0.47f;
    static constexpr float kStaggerDuration = 0.24f;
    static constexpr float kStaggerCooldown = 0.65f;
    static constexpr float kWindupDuration = 0.65f;
    static constexpr float kPeakDuration = 1.30f;
    static constexpr float kRecoveryDuration = 0.95f;

    enum class RoarPhase { kIdle, kWindup, kPeak, kRecovery };

    bool CanAcceptDamage(bool exposed) const { return exposed && hp_ > 0; }

    // ピークへ進んだフレームの被弾を解決してから、風の発生を確定する。
    bool Advance(float dt, bool exposed) {
        if (!CanAcceptDamage(exposed)) {
            ClearTransient();
            return false;
        }

        hitGap_ -= dt;
        if (hitGap_ <= 0.0f) {
            staggerDamage_ = 0;
            roarDamage_ = 0;
            roarHitCount_ = 0;
        }
        staggerTime_ = (std::max)(0.0f, staggerTime_ - dt);
        staggerCooldown_ = (std::max)(0.0f, staggerCooldown_ - dt);

        if (phase_ == RoarPhase::kIdle) return false;
        roarTime_ += dt;
        switch (phase_) {
        case RoarPhase::kWindup:
            if (roarTime_ >= kWindupDuration) {
                roarTime_ -= kWindupDuration;
                phase_ = RoarPhase::kPeak;
                return true;
            }
            break;
        case RoarPhase::kPeak:
            if (roarTime_ >= kPeakDuration) {
                roarTime_ -= kPeakDuration;
                phase_ = RoarPhase::kRecovery;
            }
            break;
        case RoarPhase::kRecovery:
            if (roarTime_ >= kRecoveryDuration) {
                roarTime_ = 0.0f;
                phase_ = RoarPhase::kIdle;
            }
            break;
        case RoarPhase::kIdle:
            break;
        }
        return false;
    }

    void Hit(int damage, bool exposed) {
        if (!CanAcceptDamage(exposed) || damage <= 0) return;
        const int lost = (std::min)(hp_, damage);
        hp_ -= lost;
        if (hp_ == 0) {
            ClearTransient();
            return;
        }

        if (phase_ != RoarPhase::kIdle) return;
        hitGap_ = kHitGap;
        if (!roared_) {
            roarDamage_ += lost;
            ++roarHitCount_;
            if (roarDamage_ >= kRoarDamage && roarHitCount_ >= kMinRoarHits) {
                roarDamage_ = 0;
                roarHitCount_ = 0;
                staggerDamage_ = 0;
                staggerTime_ = 0.0f;
                phase_ = RoarPhase::kWindup;
                roarTime_ = 0.0f;
                return;
            }
        }
        if (staggerCooldown_ == 0.0f) {
            staggerDamage_ += lost;
            if (staggerDamage_ >= kStaggerDamage) {
                staggerDamage_ = 0;
                staggerTime_ = kStaggerDuration;
                staggerCooldown_ = kStaggerCooldown;
                ++staggerCount_;
            }
        }
    }

    bool ConfirmRoar() {
        if (phase_ != RoarPhase::kPeak || roared_) return false;
        roared_ = true;
        return true;
    }

    float GetStaggerWeight() const {
        const float progress = 1.0f - staggerTime_ / kStaggerDuration;
        return staggerTime_ > 0.0f ? std::sin(std::numbers::pi_v<float> * progress) : 0.0f;
    }

    float GetWindupProgress() const {
        return phase_ == RoarPhase::kWindup ? roarTime_ / kWindupDuration : 0.0f;
    }

    float GetPeakProgress() const {
        return phase_ == RoarPhase::kPeak ? roarTime_ / kPeakDuration : 0.0f;
    }

    float GetRoarSpread() const {
        switch (phase_) {
        case RoarPhase::kWindup: return GetWindupProgress();
        case RoarPhase::kPeak: return 1.0f;
        case RoarPhase::kRecovery: {
            const float t = roarTime_ / kRecoveryDuration;
            return 1.0f - t * t * (3.0f - 2.0f * t);
        }
        case RoarPhase::kIdle: return 0.0f;
        }
        return 0.0f;
    }

    int GetHp() const { return hp_; }
    int GetTotalDamage() const { return kMaxHp - hp_; }
    int GetStaggerDamage() const { return staggerDamage_; }
    int GetStaggerCount() const { return staggerCount_; }
    int GetRoarDamage() const { return roarDamage_; }
    int GetRoarCount() const { return roared_ ? 1 : 0; }
    float GetStaggerTime() const { return staggerTime_; }
    float GetCooldown() const { return staggerCooldown_; }
    RoarPhase GetPhase() const { return phase_; }

private:
    void ClearTransient() {
        staggerDamage_ = roarDamage_ = roarHitCount_ = 0;
        hitGap_ = staggerTime_ = staggerCooldown_ = roarTime_ = 0.0f;
        phase_ = RoarPhase::kIdle;
    }

    int hp_ = kMaxHp;
    int staggerDamage_ = 0;
    int roarDamage_ = 0;
    int roarHitCount_ = 0;
    int staggerCount_ = 0;
    float hitGap_ = 0.0f;
    float staggerTime_ = 0.0f;
    float staggerCooldown_ = 0.0f;
    float roarTime_ = 0.0f;
    RoarPhase phase_ = RoarPhase::kIdle;
    bool roared_ = false;
};
