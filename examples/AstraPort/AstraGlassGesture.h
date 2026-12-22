#pragma once
#include <stdint.h>

/* 纯输入策略：识别帧只能续租一次，普通移动需两帧确认；心跳不能续租识别。 */
class AstraGlassGesture {
public:
    static constexpr uint32_t kLeaseMs=700;
    constexpr void reset() { *this=AstraGlassGesture(); }
    constexpr void observe(uint8_t digit,uint32_t at,uint32_t now) {
        if(now-at>=kLeaseMs || (seen_ && int32_t(at-lastAt_)<=0)) return;
        if(seen_ && at-lastAt_>=kLeaseMs) active_=candidate_=count_=0;
        seen_=true; lastAt_=at;
        if(digit!=5) spinLatched_=false;
        if(digit==0) { active_=candidate_=count_=0; return; }
        if(digit>5) return;
        if(digit!=candidate_) { candidate_=digit; count_=1; active_=0; }
        else if(count_<2) ++count_;
        if(count_>=2) active_=digit;
    }
    constexpr uint8_t movement(uint32_t now) const { return seen_ && now-lastAt_<kLeaseMs && active_<=4 ? active_ : 0; }
    constexpr bool takeSpin(uint32_t now) {
        if(!seen_ || now-lastAt_>=kLeaseMs || active_!=5 || spinLatched_) return false;
        spinLatched_=true; return true;
    }
    constexpr void cancel() { active_=candidate_=count_=0; spinLatched_=true; }
    constexpr uint8_t candidate() const { return candidate_; }
    constexpr uint8_t confirmations() const { return count_; }
    constexpr uint32_t observationAge(uint32_t now) const { return seen_ ? now-lastAt_ : UINT32_MAX; }
private:
    uint32_t lastAt_=0;
    uint8_t active_=0,candidate_=0,count_=0;
    bool seen_=false,spinLatched_=false;
};
